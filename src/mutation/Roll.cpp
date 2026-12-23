#include "mutation/Roll.h"

#include "mutation/CatalogData.h"
#include "mutation/Lifecycle.h"

#include <algorithm>
#include <iterator>
#include <random>

namespace nffa::mutation {
    namespace {
        // Vanilla Skyrim.esm weapon locals by rough tier.
        struct Weap {
            std::uint32_t id;
        };
        Weap PickWeapon(int tier, std::mt19937& rng, bool cursed) {
            // Iron / Steel / Dwarven / Ebony / Daedric-ish stand-ins.
            static constexpr std::uint32_t kPool[] = {
                0x12EB7,   // Iron Sword
                0x13989,   // Steel Sword
                0x139B9,   // Orcish Sword
                0x139A0,   // Dwarven Sword
                0x139B1,   // Elven Sword
                0x139AD,   // Glass Sword
                0x139B2,   // Ebony Sword
                0x139B6,   // Daedric Sword
                0x2C66F,   // Ancient Nord Sword
                0x1397E,   // Hunting Bow
            };
            const int n = static_cast<int>(sizeof(kPool) / sizeof(kPool[0]));
            int idx = std::clamp(tier + static_cast<int>(rng() % 3u) - 1, 0, n - 1);
            if (cursed) {
                idx = std::min(n - 1, idx + 2);
            }
            return { kPool[idx] };
        }
    }

    void AttachGearForMut(FollowerState& state, MutId id, int tier, std::uint32_t seed) {
        std::mt19937 rng(seed ^ static_cast<std::uint32_t>(id) * 2654435761u);
        if (id == MutId::TrophyWeapon || id == MutId::CursedTrophy || id == MutId::DwemerScrap) {
            GearDelta g;
            g.plugin = "Skyrim.esm";
            if (id == MutId::DwemerScrap) {
                g.localId = 0x139A0;  // Dwarven Sword as scrap-arm stand-in
            } else {
                g.localId = PickWeapon(tier, rng, id == MutId::CursedTrophy).id;
            }
            g.count = 1;
            g.cursed = (id == MutId::CursedTrophy);
            state.gear.push_back(g);
        } else if (id == MutId::DamagedKit) {
            // Marker — Apply layer removes a random weapon/armor from NFF chest.
            GearDelta g;
            g.removeInstead = true;
            g.count = 1;
            state.gear.push_back(g);
        }
    }

    namespace {
        // Who isn't tied to the odds, so neither Solo nor an override gets around it.
        bool Eligible(const FollowerState& state, const MutDef& def, const RollContext& ctx) {
            return WhoMatches(def.who, ctx.facts, state) && !ConflictsWithState(state, def.id);
        }

        void Land(FollowerState& state, MutId id, const RollContext& ctx, std::uint32_t seed, std::mt19937& rng,
            RollResult& out) {
            const auto gain = Gain(state, id, rng,
                GainContext{ .facts = ctx.facts, .nowGameDays = ctx.nowGameDays, .tier = ctx.tier, .seed = seed });
            if (gain.changed()) {
                out.applied.push_back(gain.id);
            }
        }

        // The common pool: rare, lasting changes that compete with each other.
        void RollPool(FollowerState& state, const RollContext& ctx, RollResult& out) {
            auto weights = BuildWeights(ctx);

            // Config absolute weights: override catalog, or inject muts filtered out by tier/success.
            if (!ctx.weightOverrides.empty()) {
                for (const auto& [id, w] : ctx.weightOverrides) {
                    const auto* def = FindMutDef(id);
                    if (!def || def->ownRoll || !def->rollable) {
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
            }
            if (weights.empty()) {
                return;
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
            if (uni(rng) > anyChance) {
                return;
            }

            const float secondChance = ctx.secondChanceOverride >= 0.0f
                                           ? std::clamp(ctx.secondChanceOverride, 0.0f, 1.0f)
                                           : 0.12f;

            for (int n = 0; n < ctx.maxMuts; ++n) {
                float total = 0.0f;
                std::vector<WeightEntry> pool;
                for (const auto& e : weights) {
                    const auto* def = FindMutDef(e.id);
                    if (!def || e.weight <= 0.0f || !Eligible(state, *def, ctx) ||
                        std::ranges::any_of(out.applied, [&](MutId a) { return Conflicts(a, e.id); })) {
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
                Land(state, chosen, ctx, ctx.rngSeed + static_cast<std::uint32_t>(n) * 17u, rng, out);

                // Second mut is rare even when the first lands (unless Config overrides).
                if (n + 1 < ctx.maxMuts && uni(rng) > secondChance) {
                    break;
                }
            }
        }

        // Mutations with a chance of their own: in random order, and the first to land is the only one.
        void RollOwnChances(FollowerState& state, const RollContext& ctx, RollResult& out) {
            constexpr float kMaxChance = 0.9f;
            // Its own numbers, so packs don't shift what the pool gives for the same seed.
            std::mt19937 rng(ctx.rngSeed ^ 0x5BD1E995u);
            std::uniform_real_distribution<float> uni(0.0f, 1.0f);

            std::vector<std::pair<MutId, float>> chances;
            for (const auto& def : MutationCatalog()) {
                if (!def.ownRoll) {
                    continue;
                }
                float chance = 0.0f;
                if (const auto it = ctx.weightOverrides.find(def.id); it != ctx.weightOverrides.end()) {
                    chance = std::min(1.0f, it->second / 100.0f);
                } else if (CanLand(def, ctx)) {
                    chance = std::min(kMaxChance,
                        (ctx.success ? def.chanceSuccess : def.chanceFail) * OddsMultiplier(def, ctx));
                }
                if (chance > 0.0f) {
                    chances.emplace_back(def.id, chance);
                }
            }
            std::ranges::shuffle(chances, rng);
            for (const auto& [id, chance] : chances) {
                const auto* def = FindMutDef(id);
                if (def && uni(rng) <= chance && Eligible(state, *def, ctx) &&
                    // Not on top of what the pool just gave: that would take it away again untold.
                    std::ranges::none_of(out.applied, [&](MutId a) { return Conflicts(a, id); })) {
                    Land(state, id, ctx, ctx.rngSeed + 101u, rng, out);
                    break;
                }
            }
        }
    }

    RollResult RollForFollower(FollowerState& state, const RollContext& ctx) {
        RollResult out;
        if (ctx.maxMuts <= 0) {
            return out;
        }
        RollPool(state, ctx, out);
        if (ctx.anyChanceOverride != 0.0f) {
            RollOwnChances(state, ctx, out);
        }
        std::vector<MutId> told;
        std::ranges::copy_if(out.applied, std::back_inserter(told), [](MutId id) {
            const auto* def = FindMutDef(id);
            return !def || def->talk;
        });
        out.reportFragment = CrypticReportFragment(told);
        return out;
    }
}
