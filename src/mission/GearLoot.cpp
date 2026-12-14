#include "mission/GearLoot.h"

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

        constexpr std::uint32_t Slot(int ckIndex) { return 1u << (ckIndex - 30); }

        // Typical part of a kit's points for a loose piece in these slots.
        float SlotShare(std::uint32_t mask) {
            float share = 0.0f;
            const auto add = [&](std::uint32_t slots, float part) {
                if ((mask & slots) != 0) {
                    share += part;
                }
            };
            add(Slot(32), 0.32f);                                   // body
            add(Slot(39), 0.22f);                                   // shield
            add(Slot(30) | Slot(31) | Slot(41) | Slot(42), 0.16f);  // head
            add(Slot(33), 0.09f);                                   // hands
            add(Slot(37), 0.09f);                                   // feet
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

    GearTables BuildGearTables(std::vector<LootPiece> armor, std::vector<LootWeapon> weapons) {
        GearTables out;
        out.weapons = std::move(weapons);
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
            } else {
                out.sets.push_back({ key, std::move(pieces), total / static_cast<float>(kOutfitSamples) });
            }
        }
        return out;
    }

    float KitTarget(int tier, int rarity, const LootScoring& cfg) {
        const int t = std::clamp(tier, 1, 5);
        const int steps = std::clamp(std::clamp(rarity, 1, 5) - t, -2, 2);
        return cfg.kits[static_cast<std::size_t>(t - 1)] * (1.0f + 0.05f * static_cast<float>(steps));
    }

    std::vector<std::size_t> SetsForKit(const GearTables& tables, float kitPoints, const LootScoring& cfg) {
        const float target = kitPoints * (1.0f - kWeaponShare);
        return Fitting(tables.sets, [&](const GearSet& set) { return set.value / target; }, cfg.spread, kMinChoices);
    }

    GearRoll RollGearHaul(const GearTables& tables, const std::vector<OwnedKit>& team, int tier, int rarity,
        float performance, const LootScoring& cfg, std::mt19937& rng) {
        GearRoll out;
        const float kit = KitTarget(tier, rarity, cfg);

        // Whoever is furthest behind is the most likely to be helped.
        std::vector<float> gaps;
        bool anyBehind = false;
        for (const auto& member : team) {
            float have = member.weapon;
            for (const auto& piece : member.armor) {
                have += piece.points;
            }
            const bool behind = have < kit * 0.95f;
            gaps.push_back(behind ? kit - have : 0.0f);
            anyBehind = anyBehind || behind;
        }
        const OwnedKit* member = nullptr;
        std::unordered_set<std::uint32_t> owned;
        if (anyBehind) {
            const auto index = PickWeighted(gaps, rng);
            out.member = static_cast<int>(index);
            member = &team[index];
            for (const auto& piece : member->armor) {
                owned.insert(piece.id);
            }
        }

        // Choose from the tier's sets, plus one group made of fitting loose pieces.
        const auto sets = SetsForKit(tables, kit, cfg);
        std::vector<LootPiece> loose;
        const auto looseRatio = [&](const LootPiece& piece) { return piece.points / (kit * SlotShare(piece.mask)); };
        for (const auto i : Fitting(tables.loose, looseRatio, cfg.spread, sets.empty() ? kMinChoices : 0)) {
            loose.push_back(tables.loose[i]);
        }
        std::vector<const std::vector<LootPiece>*> groups;
        for (const auto i : sets) {
            groups.push_back(&tables.sets[i].pieces);
        }
        if (!loose.empty()) {
            groups.push_back(&loose);
        }

        // Performance 0.2-1.0 gives half to a full haul. Stop a little short rather than overshoot.
        const float scale = 0.5f + 0.5f * (std::clamp(performance, 0.2f, 1.0f) - 0.2f) / 0.8f;
        const float budget = kit * cfg.haulShare * scale * 0.9f;
        const auto maxPieces = static_cast<std::size_t>(std::max(1.0f, cfg.maxPieces));

        const float weaponPoints = kit * kWeaponShare;
        const bool needsWeapon = member && member->weapon < weaponPoints * 0.85f;
        const bool rollWeapon = std::uniform_real_distribution<float>(0.0f, 1.0f)(rng) < (needsWeapon ? 0.5f : 0.12f);
        if (!tables.weapons.empty() && (rollWeapon || groups.empty())) {
            const auto fit = Fitting(tables.weapons,
                [&](const LootWeapon& weapon) { return weapon.points / weaponPoints; }, cfg.spread, kMinChoices);
            const auto& weapon =
                tables.weapons[fit[std::uniform_int_distribution<std::size_t>(0, fit.size() - 1)(rng)]];
            out.ids.push_back(weapon.id);
            out.points += weapon.points;
        }
        if (groups.empty()) {
            return out;
        }

        // Strongly favor finishing an outfit they already started.
        std::vector<float> weights;
        for (const auto* group : groups) {
            const auto have =
                std::count_if(group->begin(), group->end(), [&](const LootPiece& p) { return owned.contains(p.id); });
            weights.push_back(1.0f + 3.0f * static_cast<float>(have));
        }
        const auto chosen = PickWeighted(weights, rng);
        if (chosen < sets.size()) {
            out.set = tables.sets[sets[chosen]].key;
        }

        std::uint32_t taken = 0;
        while (out.points < budget && out.ids.size() < maxPieces) {
            std::vector<const LootPiece*> candidates;
            std::vector<float> gains;
            for (const auto& piece : *groups[chosen]) {
                if ((piece.mask & taken) != 0) {
                    continue;
                }
                float gain = piece.points;
                if (member) {
                    for (const auto& worn : member->armor) {
                        if ((worn.mask & piece.mask) != 0) {
                            gain -= worn.points;
                        }
                    }
                }
                candidates.push_back(&piece);
                gains.push_back(std::max(0.5f, gain));
            }
            if (candidates.empty()) {
                break;
            }
            const auto& piece = *candidates[PickWeighted(gains, rng)];
            out.ids.push_back(piece.id);
            out.points += piece.points;
            taken |= piece.mask;
        }
        return out;
    }
}
