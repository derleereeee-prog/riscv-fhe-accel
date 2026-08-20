/* Override KeySwitchHYBRID::EvalKeySwitchPrecomputeCore,
 *         KeySwitchHYBRID::EvalFastKeySwitchCoreExt,
 *         KeySwitchHYBRID::EvalFastKeySwitchCore
 * with PROFILE_CYCLES instrumentation.
 *
 * Compiled with -DPROFILE_CYCLES and linked before the .a so these
 * strong symbols override the originals.
 */
#include "keyswitch/keyswitch-hybrid.h"
#include "key/privatekey.h"
#include "key/publickey.h"
#include "key/evalkeyrelin.h"
#include "scheme/ckksrns/ckksrns-cryptoparameters.h"
#include "ciphertext.h"

#ifdef FASTKS_LAYOUT_PROBE
#include <cstdio>
#endif

#ifdef PROFILE_CYCLES
#include "profile_counters.h"
extern uint64_t g_prof_precompute_core;
extern uint64_t g_prof_ks_core_ext;
extern uint64_t g_prof_ks_moddown;
#endif

namespace lbcrypto {

std::shared_ptr<std::vector<DCRTPoly>> KeySwitchHYBRID::EvalKeySwitchPrecomputeCore(
    const DCRTPoly& c, std::shared_ptr<CryptoParametersBase<DCRTPoly>> cryptoParamsBase) const {
#ifdef PROFILE_CYCLES
    uint64_t _t0 = _prof_rdcycle();
    prof_leaf_snapshot_t _leaf_snapshot = prof_leaf_snapshot();
#endif
    const auto cryptoParams = std::dynamic_pointer_cast<CryptoParametersRNS>(cryptoParamsBase);

    const std::shared_ptr<ParmType> paramsQl  = c.GetParams();
    const std::shared_ptr<ParmType> paramsP   = cryptoParams->GetParamsP();
    const std::shared_ptr<ParmType> paramsQlP = c.GetExtendedCRTBasis(paramsP);

    size_t sizeQl  = paramsQl->GetParams().size();
    size_t sizeP   = paramsP->GetParams().size();
    size_t sizeQlP = sizeQl + sizeP;

    uint32_t alpha     = cryptoParams->GetNumPerPartQ();
    uint32_t numPartQl = ceil((static_cast<double>(sizeQl)) / alpha);
    if (numPartQl > cryptoParams->GetNumberOfQPartitions())
        numPartQl = cryptoParams->GetNumberOfQPartitions();

    std::vector<DCRTPoly> partsCt(numPartQl);

    for (uint32_t part = 0; part < numPartQl; part++) {
        if (part == numPartQl - 1) {
            auto paramsPartQ    = cryptoParams->GetParamsPartQ(part);
            uint32_t sizePartQl = sizeQl - alpha * part;
            std::vector<NativeInteger> moduli(sizePartQl);
            std::vector<NativeInteger> roots(sizePartQl);
            for (uint32_t i = 0; i < sizePartQl; i++) {
                moduli[i] = paramsPartQ->GetParams()[i]->GetModulus();
                roots[i]  = paramsPartQ->GetParams()[i]->GetRootOfUnity();
            }
            auto params = DCRTPoly::Params(paramsPartQ->GetCyclotomicOrder(), moduli, roots);
            partsCt[part] = DCRTPoly(std::make_shared<ParmType>(params), Format::EVALUATION, true);
        } else {
            partsCt[part] = DCRTPoly(cryptoParams->GetParamsPartQ(part), Format::EVALUATION, true);
        }
        usint sizePartQl   = partsCt[part].GetNumOfElements();
        usint startPartIdx = alpha * part;
        for (uint32_t i = 0, idx = startPartIdx; i < sizePartQl; i++, idx++)
            partsCt[part].SetElementAtIndex(i, c.GetElementAtIndex(idx));
    }

    std::vector<DCRTPoly> partsCtCompl(numPartQl);
    std::vector<DCRTPoly> partsCtExt(numPartQl);

    for (uint32_t part = 0; part < numPartQl; part++) {
        auto partCtClone = partsCt[part].Clone();
        partCtClone.SetFormat(Format::COEFFICIENT);
        uint32_t sizePartQl = partsCt[part].GetNumOfElements();
        partsCtCompl[part]  = partCtClone.ApproxSwitchCRTBasis(
            cryptoParams->GetParamsPartQ(part), cryptoParams->GetParamsComplPartQ(sizeQl - 1, part),
            cryptoParams->GetPartQlHatInvModq(part, sizePartQl - 1),
            cryptoParams->GetPartQlHatInvModqPrecon(part, sizePartQl - 1),
            cryptoParams->GetPartQlHatModp(sizeQl - 1, part),
            cryptoParams->GetmodComplPartqBarrettMu(sizeQl - 1, part));
        partsCtCompl[part].SetFormat(Format::EVALUATION);
        partsCtExt[part] = DCRTPoly(paramsQlP, Format::EVALUATION, true);
        usint startPartIdx = alpha * part;
        usint endPartIdx   = startPartIdx + sizePartQl;
        for (usint i = 0; i < startPartIdx; i++)
            partsCtExt[part].SetElementAtIndex(i, partsCtCompl[part].GetElementAtIndex(i));
        for (usint i = startPartIdx, idx = 0; i < endPartIdx; i++, idx++)
            partsCtExt[part].SetElementAtIndex(i, partsCt[part].GetElementAtIndex(idx));
        for (usint i = endPartIdx; i < sizeQlP; ++i)
            partsCtExt[part].SetElementAtIndex(i, partsCtCompl[part].GetElementAtIndex(i - sizePartQl));
    }

#ifdef PROFILE_CYCLES
    const uint64_t elapsed = _prof_rdcycle() - _t0;
    g_prof_precompute_core += elapsed;
    prof_record_parent(PROF_PARENT_PRECOMPUTE_CORE, elapsed, _leaf_snapshot);
#endif
    return std::make_shared<std::vector<DCRTPoly>>(std::move(partsCtExt));
}

std::shared_ptr<std::vector<DCRTPoly>> KeySwitchHYBRID::EvalFastKeySwitchCoreExt(
    const std::shared_ptr<std::vector<DCRTPoly>> digits, const EvalKey<DCRTPoly> evalKey,
    const std::shared_ptr<ParmType> paramsQl) const {
#ifdef PROFILE_CYCLES
    uint64_t _t0 = _prof_rdcycle();
    prof_leaf_snapshot_t _leaf_snapshot = prof_leaf_snapshot();
#endif
    const auto cryptoParams         = std::dynamic_pointer_cast<CryptoParametersRNS>(evalKey->GetCryptoParameters());
    const std::vector<DCRTPoly>& bv = evalKey->GetBVector();
    const std::vector<DCRTPoly>& av = evalKey->GetAVector();

    const std::shared_ptr<ParmType> paramsP   = cryptoParams->GetParamsP();
    const std::shared_ptr<ParmType> paramsQlP = (*digits)[0].GetParams();

    size_t sizeQl  = paramsQl->GetParams().size();
    size_t sizeQlP = paramsQlP->GetParams().size();
    size_t sizeQ   = cryptoParams->GetElementParams()->GetParams().size();

    DCRTPoly cTilda0(paramsQlP, Format::EVALUATION, true);
    DCRTPoly cTilda1(paramsQlP, Format::EVALUATION, true);

#ifdef PROFILE_CYCLES
    uint64_t _mac_t0 = _prof_rdcycle();
    prof_leaf_snapshot_t _mac_leaf_snapshot = prof_leaf_snapshot();
#endif
    for (uint32_t j = 0; j < digits->size(); j++) {
        const DCRTPoly& cj = (*digits)[j];
        const DCRTPoly& bj = bv[j];
        const DCRTPoly& aj = av[j];
        for (usint i = 0; i < sizeQl; i++) {
            const auto& cji = cj.GetElementAtIndex(i);
            const auto& aji = aj.GetElementAtIndex(i);
            const auto& bji = bj.GetElementAtIndex(i);
            cTilda0.SetElementAtIndex(i, cTilda0.GetElementAtIndex(i) + cji * bji);
            cTilda1.SetElementAtIndex(i, cTilda1.GetElementAtIndex(i) + cji * aji);
        }
        for (usint i = sizeQl, idx = sizeQ; i < sizeQlP; i++, idx++) {
            const auto& cji = cj.GetElementAtIndex(i);
            const auto& aji = aj.GetElementAtIndex(idx);
            const auto& bji = bj.GetElementAtIndex(idx);
            cTilda0.SetElementAtIndex(i, cTilda0.GetElementAtIndex(i) + cji * bji);
            cTilda1.SetElementAtIndex(i, cTilda1.GetElementAtIndex(i) + cji * aji);
        }
    }
#ifdef PROFILE_CYCLES
    const uint64_t mac_elapsed = _prof_rdcycle() - _mac_t0;
    prof_record_parent(PROF_PARENT_FASTKS_MAC, mac_elapsed, _mac_leaf_snapshot);
#endif

#ifdef FASTKS_LAYOUT_PROBE
    /* One-shot raw-pointer/layout audit against the real OpenFHE objects. */
    static bool layout_probe_done = false;
    if (!layout_probe_done) {
        bool ok = true;
        for (usint i = 0; i < sizeQlP; ++i) {
            const size_t key_idx = (i < sizeQl) ? i : sizeQ + i - sizeQl;
            const auto& cji0 = (*digits)[0].GetElementAtIndex(i);
            const auto& aji0 = av[0].GetElementAtIndex(key_idx);
            const auto& bji0 = bv[0].GetElementAtIndex(key_idx);
            if (sizeof(NativeInteger) != sizeof(uint64_t) ||
                cji0.GetValues().GetLength() == 0 ||
                aji0.GetValues().GetLength() == 0 ||
                bji0.GetValues().GetLength() == 0) {
                ok = false;
                break;
            }

            const uint64_t* cptr = reinterpret_cast<const uint64_t*>(&cji0.GetValues()[0]);
            const uint64_t* aptr = reinterpret_cast<const uint64_t*>(&aji0.GetValues()[0]);
            const uint64_t* bptr = reinterpret_cast<const uint64_t*>(&bji0.GetValues()[0]);
            const auto& out0 = cTilda0.GetElementAtIndex(i);
            const auto& out1 = cTilda1.GetElementAtIndex(i);
            const uint64_t* out0ptr = reinterpret_cast<const uint64_t*>(&out0.GetValues()[0]);
            const uint64_t* out1ptr = reinterpret_cast<const uint64_t*>(&out1.GetValues()[0]);
            const uint64_t q = cji0.GetModulus().ConvertToInt();

            for (usint k = 0; k < cji0.GetValues().GetLength(); ++k) {
                uint64_t expected0 = 0;
                uint64_t expected1 = 0;
                for (size_t j = 0; j < digits->size(); ++j) {
                    const auto& cjv = (*digits)[j].GetElementAtIndex(i);
                    const auto& ajv = av[j].GetElementAtIndex(key_idx);
                    const auto& bjv = bv[j].GetElementAtIndex(key_idx);
                    const uint64_t* cjptr = reinterpret_cast<const uint64_t*>(&cjv.GetValues()[0]);
                    const uint64_t* ajptr = reinterpret_cast<const uint64_t*>(&ajv.GetValues()[0]);
                    const uint64_t* bjptr = reinterpret_cast<const uint64_t*>(&bjv.GetValues()[0]);
                    expected0 = (expected0 + (uint64_t)(((__uint128_t)cjptr[k] * bjptr[k]) % q)) % q;
                    expected1 = (expected1 + (uint64_t)(((__uint128_t)cjptr[k] * ajptr[k]) % q)) % q;
                }
                if (out0ptr[k] != expected0 || out1ptr[k] != expected1) {
                    std::fprintf(stderr,
                                 "FASTKS_LAYOUT_PROBE mismatch tower=%u coeff=%u key=%zu q=%llu raw_c=%llu conv_c=%llu raw_b=%llu conv_b=%llu raw_out=%llu conv_out=%llu expected=%llu\n",
                                 (unsigned)i, (unsigned)k, key_idx,
                                 (unsigned long long)q,
                                 (unsigned long long)cptr[k],
                                 (unsigned long long)cji0.GetValues()[k].ConvertToInt(),
                                 (unsigned long long)bptr[k],
                                 (unsigned long long)bji0.GetValues()[k].ConvertToInt(),
                                 (unsigned long long)out0ptr[k],
                                 (unsigned long long)out0.GetValues()[k].ConvertToInt(),
                                 (unsigned long long)expected0);
                    ok = false;
                    break;
                }
            }
            if (!ok)
                break;
        }
        std::fprintf(stderr, "FASTKS_LAYOUT_PROBE %s sizeQ=%zu sizeQl=%zu sizeQlP=%zu\n",
                     ok ? "SUCCESS" : "FAIL", sizeQ, sizeQl, sizeQlP);
        if (!ok)
            OPENFHE_THROW("FastKS raw-pointer/layout probe failed");
        layout_probe_done = true;
    }
#endif

#ifdef PROFILE_CYCLES
    const uint64_t elapsed = _prof_rdcycle() - _t0;
    g_prof_ks_core_ext += elapsed;
    prof_record_parent(PROF_PARENT_FASTKS_CORE_EXT, elapsed, _leaf_snapshot);
#endif
    return std::make_shared<std::vector<DCRTPoly>>(
        std::initializer_list<DCRTPoly>{std::move(cTilda0), std::move(cTilda1)});
}

std::shared_ptr<std::vector<DCRTPoly>> KeySwitchHYBRID::EvalFastKeySwitchCore(
    const std::shared_ptr<std::vector<DCRTPoly>> digits, const EvalKey<DCRTPoly> evalKey,
    const std::shared_ptr<ParmType> paramsQl) const {
#ifdef PROFILE_CYCLES
    uint64_t _core_t0 = _prof_rdcycle();
    prof_leaf_snapshot_t _core_leaf_snapshot = prof_leaf_snapshot();
#endif
    const auto cryptoParams = std::dynamic_pointer_cast<CryptoParametersRNS>(evalKey->GetCryptoParameters());

    std::shared_ptr<std::vector<DCRTPoly>> cTilda = EvalFastKeySwitchCoreExt(digits, evalKey, paramsQl);

    PlaintextModulus t = (cryptoParams->GetNoiseScale() == 1) ? 0 : cryptoParams->GetPlaintextModulus();

#ifdef PROFILE_CYCLES
    uint64_t _t0 = _prof_rdcycle();
    prof_leaf_snapshot_t _moddown0_leaf_snapshot = prof_leaf_snapshot();
#endif
    DCRTPoly ct0 = (*cTilda)[0].ApproxModDown(paramsQl, cryptoParams->GetParamsP(), cryptoParams->GetPInvModq(),
                                              cryptoParams->GetPInvModqPrecon(), cryptoParams->GetPHatInvModp(),
                                              cryptoParams->GetPHatInvModpPrecon(), cryptoParams->GetPHatModq(),
                                              cryptoParams->GetModqBarrettMu(), cryptoParams->GettInvModp(),
                                              cryptoParams->GettInvModpPrecon(), t, cryptoParams->GettModqPrecon());
#ifdef PROFILE_CYCLES
    const uint64_t moddown0_elapsed = _prof_rdcycle() - _t0;
    prof_record_parent(PROF_PARENT_APPROX_MODDOWN, moddown0_elapsed,
                       _moddown0_leaf_snapshot);
    _t0 = _prof_rdcycle();
    prof_leaf_snapshot_t _moddown1_leaf_snapshot = prof_leaf_snapshot();
#endif
    DCRTPoly ct1 = (*cTilda)[1].ApproxModDown(paramsQl, cryptoParams->GetParamsP(), cryptoParams->GetPInvModq(),
                                              cryptoParams->GetPInvModqPrecon(), cryptoParams->GetPHatInvModp(),
                                              cryptoParams->GetPHatInvModpPrecon(), cryptoParams->GetPHatModq(),
                                              cryptoParams->GetModqBarrettMu(), cryptoParams->GettInvModp(),
                                              cryptoParams->GettInvModpPrecon(), t, cryptoParams->GettModqPrecon());
#ifdef PROFILE_CYCLES
    const uint64_t moddown1_elapsed = _prof_rdcycle() - _t0;
    prof_record_parent(PROF_PARENT_APPROX_MODDOWN, moddown1_elapsed,
                       _moddown1_leaf_snapshot);
    g_prof_ks_moddown += moddown0_elapsed + moddown1_elapsed;
    const uint64_t core_elapsed = _prof_rdcycle() - _core_t0;
    prof_record_parent(PROF_PARENT_FASTKS_CORE, core_elapsed,
                       _core_leaf_snapshot);
#endif

    return std::make_shared<std::vector<DCRTPoly>>(std::initializer_list<DCRTPoly>{std::move(ct0), std::move(ct1)});
}

}  // namespace lbcrypto
