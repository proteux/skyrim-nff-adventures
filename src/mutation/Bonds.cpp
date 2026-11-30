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

    bool HasRomance(const Ledger& L, const std::string& key) {
        for (const auto& [_, e] : L.bonds) {
            if (e.a != key && e.b != key) {
                continue;
            }
            if (e.kind == RelKind::Lover || e.kind == RelKind::Married) {
                return true;
            }
        }
        return false;
    }

    namespace {
        void Promote(BondEdge& e, bool romanceOk, bool blockedRomance, bool preferRival) {
            if (e.locked && e.kind == RelKind::Married) {
                return;
            }
            if (e.kind == RelKind::None) {
                if (preferRival) {
                    e.kind = RelKind::Rival;
                } else if (romanceOk && !blockedRomance && e.affinity >= AffinityForLevel(2)) {
                    e.kind = RelKind::Lover;
                } else {
                    e.kind = RelKind::Friend;
                }
                e.level = 1;
                return;
            }
            if (e.kind == RelKind::Friend && romanceOk && !blockedRomance && e.affinity >= AffinityForLevel(3) &&
                e.level >= 3) {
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

    BondBumpResult BumpBond(Ledger& L, const std::string& keyA, const std::string& keyB, float points, bool romanceOk,
        bool alreadyInRomanceA, bool alreadyInRomanceB, bool preferRival) {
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
        const bool blocked = alreadyInRomanceA || alreadyInRomanceB;
        Promote(e, romanceOk, blocked, preferRival);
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

    float BondTeamMultiplier(const Ledger& L, const std::vector<std::string>& memberKeys) {
        if (memberKeys.size() < 2) {
            return 1.0f;
        }
        float mult = 1.0f;
        for (std::size_t i = 0; i < memberKeys.size(); ++i) {
            for (std::size_t j = i + 1; j < memberKeys.size(); ++j) {
                const auto* e = L.FindBond(memberKeys[i], memberKeys[j]);
                if (!e || e->kind == RelKind::None) {
                    continue;
                }
                const float lvl = static_cast<float>(std::max(1, e->level));
                switch (e->kind) {
                case RelKind::Friend:
                    mult += 0.02f * lvl;
                    break;
                case RelKind::Lover:
                case RelKind::Married:
                    mult += 0.035f * lvl;
                    break;
                case RelKind::Rival:
                    mult -= 0.015f * lvl;  // friction when forced together
                    break;
                case RelKind::Mentor:
                    mult += 0.025f * lvl;
                    break;
                default:
                    break;
                }
            }
        }
        if (mult < 0.7f) {
            mult = 0.7f;
        }
        if (mult > 1.35f) {
            mult = 1.35f;
        }
        return mult;
    }
}
