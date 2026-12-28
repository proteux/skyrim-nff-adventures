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

    // Friends close enough to become lovers do so on this share of their outings together.
    inline constexpr float kRomanceChance = 0.25f;

    // Update one pair. romance: both are willing and the caller's kRomanceChance roll came up, so they become
    // lovers if they are close enough. Anyone can have any number of partners.
    BondBumpResult BumpBond(Ledger& L, const std::string& keyA, const std::string& keyB, float points, bool romance,
        bool preferRival);

    // Time off together: like BumpBond, but rivals make up instead of digging in.
    BondBumpResult WarmBond(Ledger& L, const std::string& keyA, const std::string& keyB, float points, bool romance);

    // They fall in love, whatever they were before. The caller checks that both are willing.
    BondBumpResult SparkRomance(Ledger& L, const std::string& keyA, const std::string& keyB);

    bool InRomance(const BondEdge* e);

    // Three on a mission and only two of them together: the one left out strains the couple. Nobody is left out
    // when everyone has a partner there.
    bool HasThirdWheel(const Ledger& L, const std::vector<std::string>& memberKeys);

    // How much two followers want to spend their leave at the same inn: 0 unless friends or lovers. A partner
    // counts for more than a whole inn of friends.
    int LeaveCompany(const BondEdge* e);

    // One pair's share of the multiplier, e.g. 0.035 for level 1 lovers. Rivals are negative.
    float BondPairBonus(const BondEdge& e);

    // 1 + summed pair bonuses, kept within the allowed range.
    float BondMultiplier(float pairBonuses);

    // Team power multiplier from bonds among members (keys). Silent chemistry.
    float BondTeamMultiplier(const Ledger& L, const std::vector<std::string>& memberKeys);
}
