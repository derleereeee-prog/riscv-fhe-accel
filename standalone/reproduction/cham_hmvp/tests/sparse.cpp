// Sparse legal-input oracle coverage; link only to the frozen rebuilt objects.
#include <public_cham.h>
#include <algorithm>
#include <iostream>
using namespace coefficient_hmvp;
int main(int argc, char **argv) {
    if (argc != 2) return 2;
    try {
        auto fixture = ReadPublicChamFixture(argv[1]);
        auto prepared = PreparePublicCham(fixture, true, true, 7);
        publicChamAllOptVerifyNodes = true;
        for (unsigned component = 0; component < 2; ++component)
            for (const auto &key : prepared.nttKeys) {
                auto input = fixture.reference;
                std::fill(input.coefficients.begin(), input.coefficients.end(), 0);
                unsigned position = component ? input.ringDimension - 1 : input.ringDimension / 2 + 3;
                for (unsigned tower = 0; tower < 2; ++tower)
                    input.At(component, tower, position) = input.moduli[tower] - 1;
                EvalPublicChamGalois(input, key, fixture.parameters, prepared.nttPlans, nullptr, true);
            }
        const auto expected = 2 * prepared.nttKeys.size();
        if (publicChamAllOptVerifiedNodes != expected) return 1;
        std::cout << "SPARSE_KEY_COUNT=" << prepared.nttKeys.size()
                  << "\nSPARSE_ORACLE_CALLS=" << publicChamAllOptVerifiedNodes
                  << "\nALLOPT_SPARSE_ORACLE=PASS\n";
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
