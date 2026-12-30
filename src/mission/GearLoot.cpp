#include "mission/GearLoot.h"

#include "mission/Chance.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iterator>
#include <map>
#include <numeric>
#include <unordered_set>

namespace nffa::mission {
    namespace {
        constexpr float kWeaponShare = 0.12f;  // of a kit; armor is the rest
        constexpr std::size_t kMinSetPieces = 4;
        constexpr std::size_t kMinChoices = 3;
        constexpr int kOutfitSamples = 25;

        std::string Lower(std::string_view text) {
            std::string out(text);
            for (auto& c : out) {
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }
            return out;
        }

        // First word, ignoring [tags] and (notes). Non-ASCII bytes count as letters.
        std::string_view FirstWord(std::string_view name) {
            std::size_t start = std::string_view::npos;
            int depth = 0;
            for (std::size_t i = 0; i < name.size(); ++i) {
                const auto c = static_cast<unsigned char>(name[i]);
                const bool letter = std::isalnum(c) || c == '\'' || c >= 0x80;
                if (start != std::string_view::npos) {
                    if (!letter) {
                        return name.substr(start, i - start);
                    }
                } else if (c == '[' || c == '(') {
                    ++depth;
                } else if (c == ']' || c == ')') {
                    depth = std::max(0, depth - 1);
                } else if (depth == 0 && letter) {
                    start = i;
                }
            }
            return start == std::string_view::npos ? std::string_view{} : name.substr(start);
        }

        // Typical part of a kit's points for a loose piece in these slots.
        float SlotShare(std::uint32_t mask) {
            float share = 0.0f;
            const auto add = [&](std::uint32_t slots, float part) {
                if ((mask & slots) != 0) {
                    share += part;
                }
            };
            add(SlotBit(32), 0.32f);  // body
            add(SlotBit(39), 0.22f);  // shield
            add(kHeadSlots, 0.16f);   // head
            add(SlotBit(33), 0.09f);  // hands
            add(SlotBit(37), 0.09f);  // feet
            return share > 0.0f ? share : 0.09f;
        }

        // Indices of items whose ratio(item) is within spread of 1, closest first. Widens in 5%
        // steps until `want` fit.
        template <class T, class Ratio>
        std::vector<std::size_t> Fitting(const std::vector<T>& items, Ratio ratio, float spread, std::size_t want) {
            std::vector<float> off;
            off.reserve(items.size());
            for (const auto& item : items) {
                off.push_back(std::fabs(ratio(item) - 1.0f));
            }
            std::vector<std::size_t> order(items.size());
            std::iota(order.begin(), order.end(), std::size_t{ 0 });
            std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return off[a] < off[b]; });
            want = std::min(want, items.size());
            if (want > 0 && off[order[want - 1]] > spread) {
                const float needed = off[order[want - 1]];
                spread = std::max(needed, spread + std::ceil((needed - spread) / 0.05f) * 0.05f);
            }
            std::erase_if(order, [&](std::size_t i) { return off[i] > spread; });
            return order;
        }

        // Every tier gets a fifth of the items, sorted from weakest to strongest.
        template <class T>
        std::vector<const T*> TierSlice(std::vector<const T*> sorted, int tier) {
            const auto n = sorted.size();
            const auto t = static_cast<std::size_t>(std::clamp(tier, 1, 5));
            const auto first = (t - 1) * n / 5;
            const auto last = std::min(n, (t * n + 4) / 5);
            return { sorted.begin() + static_cast<std::ptrdiff_t>(first),
                sorted.begin() + static_cast<std::ptrdiff_t>(last) };
        }

        std::size_t PickWeighted(const std::vector<float>& weights, std::mt19937& rng) {
            return static_cast<std::size_t>(std::discrete_distribution<int>(weights.begin(), weights.end())(rng));
        }
    }

    std::string GearSetKey(std::string_view plugin, const std::vector<std::string>& keywords, std::string_view name) {
        constexpr std::string_view kMaterial = "armormaterial";
        std::string part;
        for (const auto& keyword : keywords) {
            const auto low = Lower(keyword);
            const auto at = low.find(kMaterial);
            if (at == std::string::npos) {
                continue;
            }
            const auto material = low.substr(at + kMaterial.size());
            // Clothing says nothing about which outfit it is. With several materials, take the first
            // by name so keyword order doesn't matter.
            if (material != "clothing" && (part.empty() || material < part)) {
                part = material;
            }
        }
        if (part.empty()) {
            part = Lower(FirstWord(name));
        }
        return part.empty() ? std::string{} : Lower(plugin) + ":" + part;
    }

    GearTables BuildGearTables(std::vector<LootPiece> armor, std::vector<LootWeapon> weapons,
        std::vector<LootPiece> robes) {
        GearTables out;
        out.weapons = std::move(weapons);
        out.robes = std::move(robes);
        std::stable_sort(out.robes.begin(), out.robes.end(),
            [](const LootPiece& a, const LootPiece& b) { return a.strength < b.strength; });
        std::map<std::string, std::vector<LootPiece>> groups;
        for (auto& piece : armor) {
            auto& group = groups[piece.key];
            group.push_back(std::move(piece));
        }
        for (auto& [key, pieces] : groups) {
            // Average several random outfits, so one strong variant doesn't skew the set.
            std::mt19937 rng(1);
            std::vector<std::size_t> order(pieces.size());
            std::iota(order.begin(), order.end(), std::size_t{ 0 });
            std::size_t most = 0;
            float total = 0.0f;
            for (int i = 0; i < kOutfitSamples; ++i) {
                std::shuffle(order.begin(), order.end(), rng);
                std::uint32_t taken = 0;
                std::size_t count = 0;
                for (const auto index : order) {
                    const auto& piece = pieces[index];
                    if ((taken & piece.mask) == 0) {
                        taken |= piece.mask;
                        total += piece.points;
                        ++count;
                    }
                }
                most = std::max(most, count);
            }
            if (key.empty() || most < kMinSetPieces) {
                std::move(pieces.begin(), pieces.end(), std::back_inserter(out.loose));
                continue;
            }
            // Shields go with any style; the rest of the set decides.
            std::map<GearClass, float> share;
            for (const auto& piece : pieces) {
                if (piece.cls != GearClass::Shield) {
                    share[piece.cls] += piece.points;
                }
            }
            const auto style = share.empty() ? GearClass::Shield
                                             : std::max_element(share.begin(), share.end(), [](const auto& a, const auto& b) {
                                                   return a.second < b.second;
                                               })->first;
            out.sets.push_back({ key, std::move(pieces), total / static_cast<float>(kOutfitSamples), style });
        }
        return out;
    }

    float KitTarget(int tier, int rarity, const LootScoring& cfg) {
        const int t = std::clamp(tier, 1, 5);
        return cfg.kits[static_cast<std::size_t>(t - 1)] * ByRarity(cfg.rarityKit, rarity);
    }

    GearClass ArmorStyle(const Wearer& who) {
        if (who.magic > std::max(who.heavyArmor, who.lightArmor)) {
            return GearClass::Cloth;
        }
        return who.lightArmor > who.heavyArmor ? GearClass::LightArmor : GearClass::HeavyArmor;
    }

    std::vector<std::size_t> SetsForKit(const GearTables& tables, float kitPoints, const LootScoring& cfg,
        std::optional<GearClass> style) {
        std::vector<std::size_t> pool;
        for (std::size_t i = 0; i < tables.sets.size(); ++i) {
            if (!style || tables.sets[i].style == *style) {
                pool.push_back(i);
            }
        }
        const float target = kitPoints * (1.0f - kWeaponShare);
        auto fit = Fitting(pool, [&](std::size_t i) { return tables.sets[i].value / target; }, cfg.spread, kMinChoices);
        for (auto& i : fit) {
            i = pool[i];
        }
        return fit;
    }

    namespace {
        constexpr std::uint32_t kHandSlots = SlotBit(33) | SlotBit(34);
        constexpr std::uint32_t kFootSlots = SlotBit(37) | SlotBit(38);

        // One haul being filled, one member at a time.
        class HaulRoller {
        public:
            HaulRoller(const GearTables& tables, int tier, int rarity, float performance, const Scoring& scoring,
                std::mt19937& rng) :
                tables_(tables),
                cfg_(scoring), rng_(rng), tier_(tier), kit_(KitTarget(tier, rarity, scoring.loot)),
                minPieces_(static_cast<std::size_t>(std::max(0.0f, std::round(scoring.loot.minPieces)))),
                maxPieces_(static_cast<std::size_t>(std::max(1.0f, std::round(scoring.loot.maxPieces)))) {
                // Performance 0.2-1.0 gives half to a full haul. Stop a little short rather than overshoot.
                const float scale = 0.5f + 0.5f * (std::clamp(performance, 0.2f, 1.0f) - 0.2f) / 0.8f;
                budget_ = kit_ * scoring.loot.haulShare * ByRarity(scoring.loot.rarityAmount, rarity) * scale * 0.9f;
            }

            bool Full() const {
                return out.ids.size() >= maxPieces_ || (out.ids.size() >= minPieces_ && out.points >= budget_);
            }

            // upgradesOnly skips pieces that are no better than what they have.
            // topUp adds armor only, to someone already filled, around what they were given.
            void Fill(const OwnedKit& member, int index, bool upgradesOnly, bool topUp = false) {
                if (index != index_ || !topUp) {
                    taken_ = member.lockedSlots;
                }
                index_ = index;
                upgradesOnly_ = upgradesOnly;
                auto style = ArmorStyle(member.wearer);
                if (style == GearClass::Cloth && !HasCloth()) {
                    style = member.wearer.lightArmor > member.wearer.heavyArmor ? GearClass::LightArmor
                                                                                : GearClass::HeavyArmor;
                }
                if (!topUp && !member.weaponLocked) {
                    AddWeapon(member, style == GearClass::Cloth);
                }
                if (style == GearClass::Cloth) {
                    AddRobes(member);
                } else {
                    AddSet(member, style);
                }
            }

            GearRoll out;

        private:
            void Take(std::uint32_t id, float points) {
                out.ids.push_back(id);
                out.owners.push_back(index_);
                out.points += points;
            }

            bool HasCloth() const {
                return !tables_.robes.empty() ||
                       std::any_of(tables_.sets.begin(), tables_.sets.end(),
                           [](const GearSet& set) { return set.style == GearClass::Cloth; });
            }

            float ValueFor(const LootPiece& piece, const Wearer& who) const {
                if (piece.cls != GearClass::Cloth) {
                    return piece.points * Suitability(piece.cls, who, cfg_.gear);
                }
                const float base = std::max(piece.armorRating, cfg_.gear.clothingFloor);
                return piece.points - base +
                       std::max(base, who.magic * cfg_.gear.clothPerMagicSkill * ClothShare(piece.mask));
            }

            float GainFor(const LootPiece& piece, const OwnedKit& member) const {
                float gain = ValueFor(piece, member.wearer);
                for (const auto& worn : member.armor) {
                    gain -= (worn.mask & piece.mask) != 0 ? worn.points : 0.0f;
                }
                return gain;
            }

            void AddWeapon(const OwnedKit& member, bool caster) {
                const auto& who = member.wearer;
                const float best = std::max({ who.oneHanded, who.twoHanded, who.archery });
                const auto suits = [&](GearClass cls) {
                    switch (cls) {
                    case GearClass::Staff:
                        return caster;
                    case GearClass::OneHanded:
                        return !caster && who.oneHanded >= best;
                    case GearClass::TwoHanded:
                        return !caster && who.twoHanded >= best;
                    default:
                        return !caster && who.archery >= best;
                    }
                };
                std::vector<const LootWeapon*> pool;
                for (const auto& weapon : tables_.weapons) {
                    if (suits(weapon.cls)) {
                        pool.push_back(&weapon);
                    }
                }
                if (pool.empty()) {
                    return;
                }
                float target = kit_ * kWeaponShare;
                if (caster) {
                    // Staves are worth about the same at every tier, so rank them instead.
                    std::stable_sort(pool.begin(), pool.end(),
                        [](const auto* a, const auto* b) { return a->points < b->points; });
                    pool = TierSlice(std::move(pool), tier_);
                    target = pool[pool.size() / 2]->points;
                } else {
                    const auto fit = Fitting(pool, [&](const LootWeapon* weapon) { return weapon->points / target; },
                        cfg_.loot.spread, kMinChoices);
                    std::vector<const LootWeapon*> chosen;
                    for (const auto i : fit) {
                        chosen.push_back(pool[i]);
                    }
                    pool = std::move(chosen);
                }
                const bool needed = member.weapon < target * WeaponBoost(pool.front()->cls, cfg_.gear) * 0.85f;
                if (std::uniform_real_distribution<float>(0.0f, 1.0f)(rng_) >= (needed ? 0.5f : 0.12f)) {
                    return;
                }
                const auto* weapon = pool[std::uniform_int_distribution<std::size_t>(0, pool.size() - 1)(rng_)];
                Take(weapon->id, weapon->points);
            }

            void AddSet(const OwnedKit& member, GearClass style) {
                const auto& who = member.wearer;
                const bool shields = who.block * 2.0f >= std::max({ who.heavyArmor, who.lightArmor, who.magic });
                auto sets = SetsForKit(tables_, kit_, cfg_.loot, style);
                const auto looseRatio = [&](const LootPiece& p) { return p.points / (kit_ * SlotShare(p.mask)); };
                std::vector<LootPiece> loose;
                for (const auto i :
                    Fitting(tables_.loose, looseRatio, cfg_.loot.spread, sets.empty() ? kMinChoices : 0)) {
                    const auto& piece = tables_.loose[i];
                    if (piece.cls == style || piece.cls == GearClass::Shield || sets.empty()) {
                        loose.push_back(piece);
                    }
                }
                if (sets.empty()) {
                    sets = SetsForKit(tables_, kit_, cfg_.loot);  // better the wrong style than nothing
                }
                std::vector<const std::vector<LootPiece>*> groups;
                for (const auto i : sets) {
                    groups.push_back(&tables_.sets[i].pieces);
                }
                if (!loose.empty()) {
                    groups.push_back(&loose);
                }
                if (groups.empty()) {
                    return;
                }

                // Strongly favor finishing an outfit they already started.
                std::unordered_set<std::uint32_t> owned;
                for (const auto& piece : member.armor) {
                    owned.insert(piece.id);
                }
                std::vector<float> weights;
                for (const auto* group : groups) {
                    const auto have = std::count_if(
                        group->begin(), group->end(), [&](const LootPiece& p) { return owned.contains(p.id); });
                    weights.push_back(1.0f + 3.0f * static_cast<float>(have));
                }
                const auto chosen = PickWeighted(weights, rng_);
                if (chosen < sets.size() && out.set.empty()) {
                    out.set = tables_.sets[sets[chosen]].key;
                }

                while (!Full()) {
                    std::vector<const LootPiece*> candidates;
                    std::vector<float> gains;
                    for (const auto& piece : *groups[chosen]) {
                        if ((piece.mask & taken_) == 0 && (shields || piece.cls != GearClass::Shield)) {
                            candidates.push_back(&piece);
                            gains.push_back(std::max(0.5f, GainFor(piece, member)));
                        }
                    }
                    if (candidates.empty()) {
                        return;
                    }
                    const auto& piece = *candidates[PickWeighted(gains, rng_)];
                    Take(piece.id, piece.points);
                    taken_ |= piece.mask;
                }
            }

            // Enchanted robes and hoods of this tier, plus plain cloth gloves and shoes.
            void AddRobes(const OwnedKit& member) {
                std::vector<const LootPiece*> bodies;
                std::vector<const LootPiece*> others;
                for (const auto& piece : tables_.robes) {
                    ((piece.mask & SlotBit(32)) != 0 ? bodies : others).push_back(&piece);
                }
                std::vector<std::vector<const LootPiece*>> groups{ TierSlice(std::move(bodies), tier_),
                    TierSlice(std::move(others), tier_), {}, {} };
                const auto addPlain = [&](const LootPiece& piece) {
                    if (piece.cls != GearClass::Cloth) {
                        return;
                    }
                    if ((piece.mask & SlotBit(33)) != 0 && (piece.mask & ~kHandSlots) == 0) {
                        groups[2].push_back(&piece);
                    } else if ((piece.mask & SlotBit(37)) != 0 && (piece.mask & ~kFootSlots) == 0) {
                        groups[3].push_back(&piece);
                    }
                };
                for (const auto& set : tables_.sets) {
                    std::for_each(set.pieces.begin(), set.pieces.end(), addPlain);
                }
                std::for_each(tables_.loose.begin(), tables_.loose.end(), addPlain);

                while (!Full()) {
                    // Pick the kind of piece first; there are far more plain shoes than robes.
                    std::vector<std::vector<float>> gains(groups.size());
                    std::vector<float> best(groups.size(), 0.0f);
                    for (std::size_t g = 0; g < groups.size(); ++g) {
                        for (const auto* piece : groups[g]) {
                            float gain = (piece->mask & taken_) != 0 ? 0.0f : GainFor(*piece, member);
                            if ((piece->mask & taken_) == 0 && !upgradesOnly_) {
                                gain = std::max(0.5f, gain);
                            }
                            gains[g].push_back(gain > 0.1f ? gain : 0.0f);
                            best[g] = std::max(best[g], gains[g].back());
                        }
                    }
                    if (*std::max_element(best.begin(), best.end()) <= 0.0f) {
                        return;
                    }
                    const auto g = PickWeighted(best, rng_);
                    const auto& piece = *groups[g][PickWeighted(gains[g], rng_)];
                    Take(piece.id, ValueFor(piece, member.wearer));
                    taken_ |= piece.mask;
                }
            }

            const GearTables& tables_;
            const Scoring& cfg_;
            std::mt19937& rng_;
            int tier_;
            float kit_;
            float budget_ = 0.0f;
            std::size_t minPieces_;
            std::size_t maxPieces_;
            int index_ = -1;
            std::uint32_t taken_ = 0;  // slots already given to index_
            bool upgradesOnly_ = false;
        };
    }

    GearRoll RollGearHaul(const GearTables& tables, const std::vector<OwnedKit>& team, int tier, int rarity,
        float performance, const Scoring& scoring, std::mt19937& rng) {
        HaulRoller roller(tables, tier, rarity, performance, scoring, rng);
        const float kit = KitTarget(tier, rarity, scoring.loot);

        // Whoever is furthest behind is the most likely to be helped first.
        std::vector<float> gaps;
        for (const auto& member : team) {
            float have = member.weapon + (ArmorStyle(member.wearer) == GearClass::Cloth ? member.spells : 0.0f);
            for (const auto& piece : member.armor) {
                have += piece.points;
            }
            gaps.push_back(have < kit * 0.95f ? kit - have : 0.0f);
        }
        while (!roller.Full() && std::any_of(gaps.begin(), gaps.end(), [](float gap) { return gap > 0.0f; })) {
            const auto index = PickWeighted(gaps, rng);
            gaps[index] = 0.0f;
            if (roller.out.member < 0) {
                roller.out.member = static_cast<int>(index);
            }
            roller.Fill(team[index], static_cast<int>(index), true);
        }
        if (roller.out.ids.empty()) {
            // Nobody needs anything: still pay out something in a style the team can use.
            const OwnedKit nobody;
            const int index = team.empty()
                                  ? -1
                                  : static_cast<int>(std::uniform_int_distribution<std::size_t>(0, team.size() - 1)(rng));
            const auto& member = index < 0 ? nobody : team[static_cast<std::size_t>(index)];
            for (int tries = 0; tries < 50 && roller.out.ids.empty(); ++tries) {
                roller.Fill(member, index, false);
            }
            if (roller.out.ids.empty() && member.lockedSlots != 0) {
                roller.Fill(nobody, -1, false);  // they have pinned everything it could replace
            }
        }
        // A small set or a lone loose piece can leave the haul short of minPieces: top up from
        // another group, for the last member filled.
        const auto wanted = static_cast<std::size_t>(std::max(0.0f, std::round(scoring.loot.minPieces)));
        const int last = roller.out.owners.empty() ? -1 : roller.out.owners.back();
        const OwnedKit nobody;
        const auto& lastMember = last < 0 ? nobody : team[static_cast<std::size_t>(last)];
        for (int tries = 0; tries < 10 && !roller.out.ids.empty() && roller.out.ids.size() < wanted; ++tries) {
            roller.Fill(lastMember, last, false, true);
        }
        return std::move(roller.out);
    }

    int RandomGearCount(int rarity, const LootScoring& cfg) {
        return std::max(0, static_cast<int>(std::round(ByRarity(cfg.randomPieces, rarity) * cfg.valueScale)));
    }

    GearRoll RollRandomGear(const GearTables& tables, int tier, int rarity, const Scoring& scoring, std::mt19937& rng) {
        GearRoll out;
        const int count = RandomGearCount(rarity, scoring.loot);
        const float kit = KitTarget(tier, rarity, scoring.loot);
        const float lo = std::clamp(scoring.loot.randomFloor, 0.0f, 1.0f);
        const float hi = 1.0f + std::max(0.0f, scoring.loot.spread);
        const auto inRange = [&](float ratio) { return ratio >= lo && ratio <= hi; };

        std::vector<const LootPiece*> armor;
        const auto consider = [&](const LootPiece& piece) {
            if (inRange(piece.points / (kit * SlotShare(piece.mask)))) {
                armor.push_back(&piece);
            }
        };
        for (const auto& set : tables.sets) {
            std::for_each(set.pieces.begin(), set.pieces.end(), consider);
        }
        std::for_each(tables.loose.begin(), tables.loose.end(), consider);
        std::vector<const LootWeapon*> weapons;
        for (const auto& weapon : tables.weapons) {
            if (inRange(weapon.points / (kit * kWeaponShare))) {
                weapons.push_back(&weapon);
            }
        }
        // Robes are ranked rather than valued, so take this tier's.
        std::vector<const LootPiece*> robes;
        for (const auto& robe : tables.robes) {
            robes.push_back(&robe);
        }
        robes = TierSlice(std::move(robes), tier);

        // Mostly armor; weapons and robes now and then, when there are any.
        const std::vector<float> kinds{ armor.empty() ? 0.0f : 0.7f, weapons.empty() ? 0.0f : 0.22f,
            robes.empty() ? 0.0f : 0.08f };
        if (kinds[0] + kinds[1] + kinds[2] <= 0.0f) {
            return out;
        }
        const auto pick = [&](const auto& pool) {
            return pool[std::uniform_int_distribution<std::size_t>(0, pool.size() - 1)(rng)];
        };
        for (int i = 0; i < count; ++i) {
            switch (PickWeighted(kinds, rng)) {
            case 0: {
                const auto* piece = pick(armor);
                out.ids.push_back(piece->id);
                out.points += piece->points;
                break;
            }
            case 1: {
                const auto* weapon = pick(weapons);
                out.ids.push_back(weapon->id);
                out.points += weapon->points;
                break;
            }
            default: {
                const auto* robe = pick(robes);
                out.ids.push_back(robe->id);
                out.points += robe->points;
                break;
            }
            }
            out.owners.push_back(-1);
        }
        return out;
    }
}
