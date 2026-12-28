#include "mutation/Bonds.h"

#include <cmath>

namespace nffa::mutation {
    float BondPointsForMission(bool success, bool mentorPair) {
        float p = success ? 6.0f : 3.0f;
        if (mentorPair) {
            p += 2.0f;
        }
        return p;
    }

    bool InRomance(const BondEdge* e) { return e && (e->kind == RelKind::Lover || e->kind == RelKind::Married); }

    bool HasThirdWheel(const Ledger& L, const std::vector<std::string>& memberKeys) {
        if (memberKeys.size() != 3) {
            return false;
        }
        int couples = 0;
        for (std::size_t i = 0; i < 3; ++i) {
            for (std::size_t j = i + 1; j < 3; ++j) {
                couples += InRomance(L.FindBond(memberKeys[i], memberKeys[j])) ? 1 : 0;
            }
        }
        return couples == 1;
    }

    namespace {
        void Promote(BondEdge& e, bool romance, bool preferRival) {
            if (e.locked && e.kind == RelKind::Married) {
                return;
            }
            if (e.kind == RelKind::None) {
                if (preferRival) {
                    e.kind = RelKind::Rival;
                } else if (romance && e.affinity >= AffinityForLevel(2)) {
                    e.kind = RelKind::Lover;
                } else {
                    e.kind = RelKind::Friend;
                }
                e.level = 1;
                return;
            }
            if (e.kind == RelKind::Friend && romance && e.affinity >= AffinityForLevel(3) && e.level >= 3) {
                e.kind = RelKind::Lover;
                e.level = 1;
                return;
            }
            if (e.kind == RelKind::Lover && e.level >= 4 && e.affinity >= AffinityForLevel(5)) {
                e.kind = RelKind::Married;
                e.level = 5;
                e.locked = true;
                return;
            }
            // Jealousy / rivalry deepening stays Rival.
            if (e.kind == RelKind::Rival && e.affinity < 0 && preferRival) {
                // stay rival
            }
        }

        void SyncLevel(BondEdge& e) {
            if (e.kind == RelKind::None || e.kind == RelKind::Married) {
                return;
            }
            int lvl = e.level;
            for (int i = 5; i >= 1; --i) {
                if (e.affinity >= AffinityForLevel(i)) {
                    lvl = i;
                    break;
                }
            }
            if (lvl < 1) {
                lvl = 1;
            }
            e.level = lvl;
        }
    }

    BondBumpResult BumpBond(Ledger& L, const std::string& keyA, const std::string& keyB, float points, bool romance,
        bool preferRival) {
        BondBumpResult out;
        if (keyA.empty() || keyB.empty() || keyA == keyB) {
            return out;
        }
        auto& e = L.EnsureBond(keyA, keyB);
        out.edgeKey = e.edgeKey();
        const auto prevKind = e.kind;
        const int prevLevel = e.level;

        if (preferRival && e.kind == RelKind::None) {
            e.affinity -= points * 0.5f;
        } else if (e.kind == RelKind::Rival) {
            e.affinity -= points * 0.35f;  // deepen rivalry (more negative)
        } else {
            e.affinity += points;
        }

        // Breakup: third-wheel pressure handled by caller reducing affinity on lovers.
        Promote(e, romance, preferRival);
        SyncLevel(e);

        // Lover breakup if affinity collapses.
        if ((e.kind == RelKind::Lover || e.kind == RelKind::Married) && !e.locked && e.affinity < AffinityForLevel(1)) {
            e.kind = RelKind::Friend;
            e.level = 1;
        }

        out.kind = e.kind;
        out.level = e.level;
        out.kindChanged = e.kind != prevKind;
        out.levelChanged = e.level != prevLevel;
        return out;
    }

    BondBumpResult WarmBond(Ledger& L, const std::string& keyA, const std::string& keyB, float points, bool romance) {
        if (keyA.empty() || keyB.empty() || keyA == keyB) {
            return {};
        }
        auto& e = L.EnsureBond(keyA, keyB);
        if (e.kind != RelKind::Rival) {
            return BumpBond(L, keyA, keyB, points, romance, false);
        }
        BondBumpResult out;
        out.edgeKey = e.edgeKey();
        e.affinity += points;
        if (e.affinity >= 0.0f) {
            e.kind = RelKind::None;
            e.level = 0;
            Promote(e, romance, false);
            SyncLevel(e);
            out.kindChanged = true;
        }
        out.kind = e.kind;
        out.level = e.level;
        return out;
    }

    BondBumpResult SparkRomance(Ledger& L, const std::string& keyA, const std::string& keyB) {
        if (keyA.empty() || keyB.empty() || keyA == keyB) {
            return {};
        }
        auto& e = L.EnsureBond(keyA, keyB);
        BondBumpResult out;
        out.edgeKey = e.edgeKey();
        if (e.kind != RelKind::Lover && e.kind != RelKind::Married) {
            e.kind = RelKind::Lover;
            e.affinity = std::max(e.affinity, AffinityForLevel(2));
            SyncLevel(e);
            out.kindChanged = true;
        }
        out.kind = e.kind;
        out.level = e.level;
        return out;
    }

    int LeaveCompany(const BondEdge* e) {
        if (!e) {
            return 0;
        }
        switch (e->kind) {
        case RelKind::Married:
        case RelKind::Lover:
            return 10;
        case RelKind::Friend:
            return 1;
        default:
            return 0;
        }
    }

    float BondPairBonus(const BondEdge& e) {
        const float lvl = static_cast<float>(std::max(1, e.level));
        switch (e.kind) {
        case RelKind::Friend:
            return 0.02f * lvl;
        case RelKind::Lover:
        case RelKind::Married:
            return 0.035f * lvl;
        case RelKind::Rival:
            return -0.015f * lvl;  // friction when forced together
        case RelKind::Mentor:
            return 0.025f * lvl;
        default:
            return 0.0f;
        }
    }

    float BondMultiplier(float pairBonuses) {
        return std::clamp(1.0f + pairBonuses, 0.7f, 1.35f);
    }

    float BondTeamMultiplier(const Ledger& L, const std::vector<std::string>& memberKeys) {
        float bonuses = 0.0f;
        for (std::size_t i = 0; i < memberKeys.size(); ++i) {
            for (std::size_t j = i + 1; j < memberKeys.size(); ++j) {
                if (const auto* e = L.FindBond(memberKeys[i], memberKeys[j])) {
                    bonuses += BondPairBonus(*e);
                }
            }
        }
        return BondMultiplier(bonuses);
    }
}
