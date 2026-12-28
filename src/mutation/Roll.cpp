#include "mutation/Roll.h"

#include "mutation/CatalogData.h"

#include <algorithm>
#include <array>
#include <random>

namespace nffa::mutation {
    namespace {
        // Vanilla Skyrim.esm swords, weakest first.
        std::uint32_t PickTrophy(int tier, std::mt19937& rng) {
            static constexpr std::array<std::uint32_t, 7> kPool{
                0x12EB7,  // Iron Sword
                0x13989,  // Steel Sword
                0x13991,  // Orcish Sword
                0x13999,  // Dwarven Sword
                0x139A1,  // Elven Sword
                0x139A9,  // Glass Sword
                0x139B1,  // Ebony Sword
            };
            const int idx = tier + static_cast<int>(rng() % 3u) - 1;
            return kPool[static_cast<std::size_t>(std::clamp(idx, 0, static_cast<int>(kPool.size()) - 1))];
        }
    }

    std::vector<std::uint32_t> CursedTaken(const Ledger& ledger) {
        std::vector<std::uint32_t> out;
        for (const auto& [_, s] : ledger.followers) {
            for (const auto& g : s.gear) {
                if (g.cursed && g.plugin == kCursedPlugin) {
                    out.push_back(g.localId);
                }
            }
        }
        return out;
    }

    std::uint32_t PickCursedWeapon(int tier, std::uint32_t seed, const std::vector<std::uint32_t>& taken) {
        std::vector<std::uint32_t> fitting;
        std::vector<std::uint32_t> free;
        for (const auto& w : kCursedWeapons) {
            if (std::ranges::contains(taken, w.localId)) {
                continue;
            }
            free.push_back(w.localId);
            if (w.tier <= tier) {
                fitting.push_back(w.localId);
            }
        }
        const auto& pool = fitting.empty() ? free : fitting;
        std::mt19937 rng(seed);
        return pool.empty() ? 0 : pool[rng() % pool.size()];
    }

    void AttachGearForMut(FollowerState& state, MutId id, int tier, std::uint32_t seed,
        const std::vector<std::uint32_t>& cursedTaken) {
        std::mt19937 rng(seed ^ static_cast<std::uint32_t>(id) * 2654435761u);
        if (id == MutId::TrophyWeapon || id == MutId::CursedTrophy || id == MutId::DwemerScrap) {
            GearDelta g;
            g.mutId = id;
            g.plugin = "Skyrim.esm";
            if (id == MutId::DwemerScrap) {
                g.localId = kDwemerScrapId;
            } else if (id == MutId::CursedTrophy) {
                g.plugin = kCursedPlugin;
                g.localId = PickCursedWeapon(tier, rng(), cursedTaken);
            } else {
                g.localId = PickTrophy(tier, rng);
            }
            g.count = 1;
            g.cursed = (id == MutId::CursedTrophy);
            state.gear.push_back(g);
        } else if (id == MutId::DamagedKit) {
            // Marker — Apply layer removes a random weapon/armor from NFF chest.
            GearDelta g;
            g.mutId = id;
            g.removeInstead = true;
            g.count = 1;
            state.gear.push_back(g);
        }
    }

    namespace {
        // Catalog weights with Config's on top.
        std::vector<WeightEntry> Weights(const RollContext& ctx) {
            auto weights = BuildWeights(ctx);
            const auto dropCurse = [&] {
                if (PickCursedWeapon(ctx.tier, 0, ctx.cursedTaken) == 0) {
                    std::erase_if(weights, [](const WeightEntry& e) { return e.id == MutId::CursedTrophy; });
                }
            };
            dropCurse();
            // Config absolute weights: override catalog, or inject muts filtered out by tier/success.
            if (ctx.weightOverrides.empty()) {
                return weights;
            }
            for (const auto& [id, w] : ctx.weightOverrides) {
                const auto* def = FindMutDef(id);
                if (id == MutId::None || (def && def->userOff)) {
                    continue;
                }
                auto it = std::find_if(weights.begin(), weights.end(),
                    [id](const WeightEntry& e) { return e.id == id; });
                if (it != weights.end()) {
                    it->weight = w;
                } else if (w > 0.0f) {
                    weights.push_back({ id, w, 1, true, true, Tag::None, 1.f });
                }
            }
            std::erase_if(weights, [](const WeightEntry& e) { return e.weight <= 0.0f; });
            dropCurse();
            return weights;
        }
    }

    RollResult RollForFollower(FollowerState& state, const RollContext& ctx) {
        RollResult out;
        if (ctx.maxMuts <= 0) {
            return out;
        }
        const float tiredChance = ctx.anyChanceOverride >= 0.0f ? 0.0f : ctx.tiredChance;
        auto weights = Weights(ctx);
        if (weights.empty() && tiredChance <= 0.0f) {
            return out;
        }

        std::mt19937 rng(ctx.rngSeed);
        std::uniform_real_distribution<float> uni(0.0f, 1.0f);

        // Chance to get any mutation at all — uncommon story beat, not every outing.
        // Config tab can override with an absolute 0..1 (100% = every return).
        float anyChance = ctx.success ? (0.06f + 0.03f * static_cast<float>(ctx.tier))
                                      : (0.12f + 0.04f * static_cast<float>(ctx.tier));
        if (ctx.anyChanceOverride >= 0.0f) {
            anyChance = std::clamp(ctx.anyChanceOverride, 0.0f, 1.0f);
        }
        int maxMuts = ctx.maxMuts;
        if (weights.empty() || uni(rng) > anyChance) {
            if (tiredChance <= 0.0f || uni(rng) >= tiredChance) {
                return out;
            }
            // Limps and phobias normally come from failures only.
            auto worse = ctx;
            worse.success = false;
            weights = Weights(worse);
            std::erase_if(weights, [](const WeightEntry& e) { return !IsUnwelcomeMut(e.id); });
            maxMuts = 1;
        }

        const float secondChance = ctx.secondChanceOverride >= 0.0f
                                       ? std::clamp(ctx.secondChanceOverride, 0.0f, 1.0f)
                                       : 0.12f;

        for (int n = 0; n < maxMuts; ++n) {
            float total = 0.0f;
            std::vector<WeightEntry> pool;
            for (const auto& e : weights) {
                if (e.weight <= 0.0f || ConflictsWithState(state, e.id)) {
                    continue;
                }
                bool already = false;
                for (auto a : out.applied) {
                    if (a == e.id || Conflicts(a, e.id)) {
                        already = true;
                        break;
                    }
                }
                if (already) {
                    continue;
                }
                pool.push_back(e);
                total += e.weight;
            }
            if (pool.empty() || total <= 0.0f) {
                break;
            }
            float pick = uni(rng) * total;
            MutId chosen = MutId::None;
            for (const auto& e : pool) {
                pick -= e.weight;
                if (pick <= 0.0f) {
                    chosen = e.id;
                    break;
                }
            }
            if (chosen == MutId::None) {
                chosen = pool.back().id;
            }
            if (IsBodyMorphMut(chosen)) {
                // Additive chunk under SKEE key "NFFA" (stacks across returns until intensity cap).
                std::uniform_real_distribution<float> bodyDelta(0.35f, 0.75f);
                if (!state.StackBodyMorph(chosen, bodyDelta(rng))) {
                    break;
                }
            } else if (state.Has(chosen) && IsOverlayMut(chosen)) {
                // Same scar/mark again → queue another unused overlay texture.
                state.StackOverlay(chosen);
            } else if (!state.Add(chosen)) {
                break;
            } else {
                AttachGearForMut(state, chosen, ctx.tier, ctx.rngSeed + static_cast<std::uint32_t>(n) * 17u,
                    ctx.cursedTaken);
            }
            out.applied.push_back(chosen);
            const std::uint8_t variant = static_cast<std::uint8_t>(rng() & 1u);
            state.pendingTalks.push_back(PendingTalk{ TalkKind::Mutation, chosen, variant });

            // Second mut is rare even when the first lands (unless Config overrides).
            if (n + 1 < maxMuts && uni(rng) > secondChance) {
                break;
            }
        }

        out.reportFragment = CrypticReportFragment(out.applied);
        return out;
    }
}
