#include "mutation/Cures.h"

#include "mutation/State.h"

#include "EmbeddedMutations.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <format>

namespace nffa::mutation {
    namespace {
        std::vector<CureDef> g_cures;
        std::vector<std::string> g_warnings;
        bool g_loaded = false;

        std::string Text(const nlohmann::json& row, const char* key) {
            const auto it = row.find(key);
            return it != row.end() && it->is_string() ? it->get<std::string>() : std::string{};
        }

        // "0x57A7A" or a plain number. 0 = no use.
        std::uint32_t FormId(const nlohmann::json& row) {
            const auto it = row.find("form");
            if (it == row.end()) {
                return 0;
            }
            if (it->is_number_unsigned()) {
                return static_cast<std::uint32_t>(it->get<std::uint64_t>() & 0xFFFFFFu);
            }
            if (!it->is_string()) {
                return 0;
            }
            try {
                const auto s = it->get<std::string>();
                std::size_t used = 0;
                const auto id = std::stoul(s, &used, 16);
                return used == s.size() ? static_cast<std::uint32_t>(id & 0xFFFFFFu) : 0;
            } catch (...) {
                return 0;
            }
        }

        bool SamePlugin(std::string_view a, std::string_view b) {
            return std::ranges::equal(a, b, [](unsigned char x, unsigned char y) {
                return std::tolower(x) == std::tolower(y);
            });
        }
    }

    std::optional<std::vector<CureDef>> ParseCures(std::string_view json, std::vector<std::string>& warnings) {
        const auto root = nlohmann::json::parse(json, nullptr, false, true);
        const auto rows = root.is_object() ? root.find("cures") : root.end();
        if (!root.is_object() || rows == root.end()) {
            return std::nullopt;
        }
        if (!rows->is_array()) {
            warnings.emplace_back("\"cures\" must be a list; using the built-in one");
            return std::nullopt;
        }
        std::vector<CureDef> out;
        int number = 0;
        for (const auto& row : *rows) {
            ++number;
            const auto skip = [&](const std::string& why) {
                const auto name = row.is_object() ? Text(row, "name") : std::string{};
                warnings.push_back(std::format("cure {}{}: {}", number, name.empty() ? "" : " (" + name + ")", why));
            };
            if (!row.is_object()) {
                skip("not an object");
                continue;
            }
            CureDef c;
            c.name = Text(row, "name");
            if (const auto recipe = row.find("recipe"); recipe != row.end()) {
                const auto slot = recipe->is_object() ? recipe->find("slot") : recipe->end();
                if (!recipe->is_object() || slot == recipe->end() || !slot->is_number_integer() ||
                    slot->get<int>() < 0 || slot->get<int>() >= kMaxCureSlots) {
                    skip(std::format("its recipe needs a slot from 0 to {}", kMaxCureSlots - 1));
                    continue;
                }
                c.recipeSlot = slot->get<int>();
                c.plugin = kCurePlugin;
                c.localId = CureItemId(c.recipeSlot);
            } else {
                c.plugin = Text(row, "plugin");
                if (c.plugin.empty()) {
                    c.plugin = "Skyrim.esm";
                }
                c.localId = FormId(row);
                if (c.localId == 0) {
                    skip("needs a form, like \"0x57A7A\"");
                    continue;
                }
            }
            if (std::ranges::any_of(out, [&](const CureDef& o) {
                    return o.localId == c.localId && SamePlugin(o.plugin, c.plugin);
                })) {
                skip("the same item is listed twice; only the first counts");
                continue;
            }
            const auto removes = row.find("removes");
            if (removes != row.end() && removes->is_array()) {
                for (const auto& r : *removes) {
                    const auto idName = r.is_string() ? r.get<std::string>() : std::string{};
                    const auto id = MutIdFromName(idName);
                    if (id == MutId::None) {
                        skip(std::format("\"{}\" is not a mutation", idName));
                    } else if (IsPermanentMut(id)) {
                        skip(std::format("{} can't be cured", idName));
                    } else if (!std::ranges::contains(c.removes, id)) {
                        c.removes.push_back(id);
                    }
                }
            }
            if (c.removes.empty()) {
                skip("removes nothing");
                continue;
            }
            out.push_back(std::move(c));
        }
        return out;
    }

    void LoadCures(std::string_view json) {
        g_warnings.clear();
        auto cures = ParseCures(json, g_warnings);
        if (!cures) {
            std::vector<std::string> ignored;
            cures = ParseCures(kEmbeddedMutationsJson, ignored);
        }
        g_cures = std::move(cures).value_or(std::vector<CureDef>{});
        g_loaded = true;
    }

    const std::vector<CureDef>& CureCatalog() {
        if (!g_loaded) {
            LoadCures(kEmbeddedMutationsJson);
        }
        return g_cures;
    }

    const std::vector<std::string>& CureWarnings() { return g_warnings; }

    const CureDef* FindCure(std::string_view plugin, std::uint32_t localId, MutId id) {
        for (const auto& c : CureCatalog()) {
            if (c.localId == localId && SamePlugin(c.plugin, plugin) && std::ranges::contains(c.removes, id)) {
                return &c;
            }
        }
        return nullptr;
    }
}
