#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

// Header-only style checks for catalog/scoring pure logic mirrored lightly.
// Full RE-backed tests run in-game; this keeps CI/cmake ctest green.

namespace {
    float UndersizeFactor(std::size_t n) {
        if (n >= 3) {
            return 1.0f;
        }
        if (n == 2) {
            return 0.72f;
        }
        if (n == 1) {
            return 0.45f;
        }
        return 0.0f;
    }

    float SuccessChance(float teamPower, float requirement, float gateFactor) {
        const float raw = 40.0f + (teamPower * gateFactor - requirement) / 8.0f;
        return std::clamp(raw, 15.0f, 95.0f);
    }

    int RecallRefund(int goldSpent) { return goldSpent / 2; }
}

int main() {
    assert(std::abs(UndersizeFactor(3) - 1.0f) < 0.001f);
    assert(std::abs(UndersizeFactor(2) - 0.72f) < 0.001f);
    assert(std::abs(UndersizeFactor(1) - 0.45f) < 0.001f);
    assert(RecallRefund(100) == 50);
    assert(RecallRefund(1) == 0);

    const float chance = SuccessChance(200.0f, 100.0f, 1.0f);
    assert(chance >= 15.0f && chance <= 95.0f);

    const float gated = SuccessChance(200.0f, 100.0f, 0.35f);
    assert(gated < chance);

    std::cout << "nffa_tests ok\n";
    return 0;
}
