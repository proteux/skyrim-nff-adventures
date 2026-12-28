#pragma once

#include "mutation/State.h"

#include <cstdint>
#include <string>
#include <vector>

namespace nffa::mutation {
    struct BondBumpResult {
        std::string edgeKey;
        RelKind kind = RelKind::None;
        int level = 0;
        bool kindChanged = false;
        bool levelChanged = false;
    };

    // Affinity thresholds for level 1..5 within a kind.
    inline float AffinityForLevel(int level) {
        static constexpr float k[] = { 0.f, 8.f, 20.f, 40.f, 65.f, 95.f };
        if (level < 1) return 0.f;
        if (level > 5) return k[5];
        return k[level];
    }

    // success: +6 base; fail: +3. Mentor bonus if level gap large (caller passes).
    float BondPointsForMission(bool success, bool mentorPair);

    // Update one pair. romanceOk if mutual attraction flags allow lovers.
    // alreadyInRomance: either party already has Lover/Married with someone else.
    BondBumpResult BumpBond(Ledger& L, const std::string& keyA, const std::string& keyB, float points, bool romanceOk,
        bool alreadyInRomanceA, bool alreadyInRomanceB, bool preferRival);

    // Time off together: like BumpBond, but rivals make up instead of digging in.
    BondBumpResult WarmBond(Ledger& L, const std::string& keyA, const std::string& keyB, float points, bool romanceOk,
        bool alreadyInRomanceA, bool alreadyInRomanceB);

    // They fall in love, whatever they were before. The caller checks that both are free and willing.
    BondBumpResult SparkRomance(Ledger& L, const std::string& keyA, const std::string& keyB);

    bool HasRomance(const Ledger& L, const std::string& key);

    // One pair's share of the multiplier, e.g. 0.035 for level 1 lovers. Rivals are negative.
    float BondPairBonus(const BondEdge& e);

    // 1 + summed pair bonuses, kept within the allowed range.
    float BondMultiplier(float pairBonuses);

    // Team power multiplier from bonds among members (keys). Silent chemistry.
    float BondTeamMultiplier(const Ledger& L, const std::vector<std::string>& memberKeys);
}
