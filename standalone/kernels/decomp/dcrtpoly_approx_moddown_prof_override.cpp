/*
 * Strong, profile-only specialization of OpenFHE's ApproxModDown for the
 * BigVector DCRTPoly used by the CKKS MatVec benchmark.
 *
 * The stock implementation is a weak template instantiation in
 * libOPENFHEcore_static.a.  Keeping this specialization outside the installed
 * library lets the benchmark expose the two otherwise-hidden hardware phases
 * of a QP -> Q basis drop without changing OpenFHE semantics:
 *
 *   1. extract P towers and convert them EVALUATION -> COEFFICIENT (INTT),
 *   2. basis-switch P -> Q (profiled by the injected RVV CRT kernel),
 *   3. combine Q towers and convert COEFFICIENT -> EVALUATION (NTT).
 */
#include "openfhe.h"
#include "lattice/hal/default/dcrtpoly-impl.h"

#ifdef PROFILE_CYCLES
#include "profile_counters.h"
#endif

namespace lbcrypto {

/* Do not instantiate a private, unprofiled copy while compiling this
 * specialization.  The explicit strong RVV override is linked separately and
 * remains the single implementation of this basis-switch leaf. */
extern template DCRTPolyImpl<BigVector>
DCRTPolyImpl<BigVector>::ApproxSwitchCRTBasis(
    const std::shared_ptr<ILDCRTParams<BigInteger>>& paramsQ,
    const std::shared_ptr<ILDCRTParams<BigInteger>>& paramsP,
    const std::vector<NativeInteger>&                QHatInvModq,
    const std::vector<NativeInteger>&                QHatInvModqPrecon,
    const std::vector<std::vector<NativeInteger>>&   QHatModp,
    const std::vector<DoubleNativeInt>&              modpBarrettMu) const;

template <>
DCRTPolyImpl<BigVector> DCRTPolyImpl<BigVector>::ApproxModDown(
    const std::shared_ptr<Params>& paramsQ, const std::shared_ptr<Params>& paramsP,
    const std::vector<NativeInteger>& PInvModq, const std::vector<NativeInteger>& PInvModqPrecon,
    const std::vector<NativeInteger>& PHatInvModp, const std::vector<NativeInteger>& PHatInvModpPrecon,
    const std::vector<std::vector<NativeInteger>>& PHatModq, const std::vector<DoubleNativeInt>& modqBarrettMu,
    const std::vector<NativeInteger>& tInvModp, const std::vector<NativeInteger>& tInvModpPrecon,
    const NativeInteger& t, const std::vector<NativeInteger>& tModqPrecon) const {
    DCRTPolyImpl<BigVector> partP(paramsP, m_format, true);
    uint32_t sizeP = paramsP->GetParams().size();
    uint32_t sizeQ = m_vectors.size() - sizeP;

#ifdef PROFILE_CYCLES
    uint64_t prep_t0 = _prof_rdcycle();
    prof_leaf_snapshot_t prep_snapshot = prof_leaf_snapshot();
#endif
#pragma omp parallel for num_threads(OpenFHEParallelControls.GetThreadLimit(sizeP))
    for (uint32_t j = 0; j < sizeP; ++j) {
        partP.m_vectors[j] = m_vectors[sizeQ + j];
        partP.m_vectors[j].SetFormat(Format::COEFFICIENT);
        // Multiply by -t^(-1) mod P in BGVrns only; CKKS has t == 0.
        if (t > 0)
            partP.m_vectors[j] *= tInvModp[j];
    }
    partP.OverrideFormat(Format::COEFFICIENT);
#ifdef PROFILE_CYCLES
    prof_record_parent(PROF_PARENT_MODDOWN_P_PREP, _prof_rdcycle() - prep_t0,
                       prep_snapshot);
#endif

    auto partPSwitchedToQ =
        partP.ApproxSwitchCRTBasis(paramsP, paramsQ, PHatInvModp, PHatInvModpPrecon, PHatModq, modqBarrettMu);

    DCRTPolyImpl<BigVector> ans(paramsQ, Format::EVALUATION, true);
    uint32_t diffQ = paramsQ->GetParams().size() - sizeQ;
    if (diffQ > 0)
        ans.DropLastElements(diffQ);

#ifdef PROFILE_CYCLES
    uint64_t combine_t0 = _prof_rdcycle();
    prof_leaf_snapshot_t combine_snapshot = prof_leaf_snapshot();
#endif
#pragma omp parallel for num_threads(OpenFHEParallelControls.GetThreadLimit(sizeQ))
    for (uint32_t i = 0; i < sizeQ; ++i) {
        // Multiply by t mod Q in BGVrns only; CKKS has t == 0.
        if (t > 0)
            partPSwitchedToQ.m_vectors[i] *= t;
        partPSwitchedToQ.m_vectors[i].SetFormat(Format::EVALUATION);
        ans.m_vectors[i] = (m_vectors[i] - partPSwitchedToQ.m_vectors[i]) * PInvModq[i];
    }
#ifdef PROFILE_CYCLES
    prof_record_parent(PROF_PARENT_MODDOWN_Q_COMBINE, _prof_rdcycle() - combine_t0,
                       combine_snapshot);
#endif
    return ans;
}

}  // namespace lbcrypto
