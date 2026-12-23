#include "mutation/CatalogData.h"

#include "mutation/CatalogRow.h"

#include "EmbeddedMutations.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <atomic>
#include <fstream>
#include <memory>
#include <mutex>
#include <sstream>

namespace nffa::mutation {
    namespace {
        struct Catalog {
            std::vector<MutDef> defs;
            std::unordered_map<MutId, std::size_t> index;
        };

        std::recursive_mutex g_mx;  // loading; reading only takes the pointer
        std::vector<std::unique_ptr<const Catalog>> g_loaded;
        std::atomic<const Catalog*> g_current{ nullptr };
        std::shared_ptr<const std::vector<MutDef>> g_builtins;

        std::vector<MutDef> ParseBuiltins(std::string_view text, const std::vector<MutDef>* embedded) {
            const auto root = nlohmann::json::parse(text, nullptr, true, true);
            if (!root.is_object() || !root.contains("mutations") || !root["mutations"].is_array()) {
                throw std::runtime_error("mutations.json: missing mutations array");
            }
            const auto fallback = [&](MutId id) -> const MutDef* {
                if (!embedded) {
                    return nullptr;
                }
                const auto it = std::ranges::find(*embedded, id, &MutDef::id);
                return it == embedded->end() ? nullptr : &*it;
            };

            std::vector<MutDef> defs;
            defs.reserve(root["mutations"].size());
            for (const auto& row : root["mutations"]) {
                if (!row.is_object() || !row.contains("id") || !row["id"].is_string()) {
                    continue;
                }
                const auto name = row["id"].get<std::string>();
                const auto id = MutIdFromName(name);
                // Unknown, or a pack mutation, which doesn't belong in this file.
                if (id == MutId::None || IsPackMut(id) || std::ranges::contains(defs, id, &MutDef::id)) {
                    continue;
                }
                defs.push_back(ParseMutRow(row, id, name,
                    RowContext{ .resolve = [](std::string_view s) { return MutIdFromName(s); },
                        .fallback = fallback(id),
                        .warn = [](const std::string&) {} }));
            }
            if (defs.empty()) {
                throw std::runtime_error("mutations.json: no recognized mutation ids");
            }
            if (embedded) {
                for (const auto& def : *embedded) {
                    if (!std::ranges::contains(defs, def.id, &MutDef::id)) {
                        auto& kept = defs.emplace_back(def);
                        kept.rollable = false;
                        kept.showInConfig = false;
                    }
                }
            }
            return defs;
        }

        const std::vector<MutDef>& Embedded() {
            static const auto defs = ParseBuiltins(kEmbeddedMutationsJson, nullptr);
            return defs;
        }

        void PublishBuiltins(std::vector<MutDef> defs) {
            std::lock_guard lock(g_mx);
            g_builtins = std::make_shared<const std::vector<MutDef>>(defs);
            PublishMutationCatalog(std::move(defs));
        }

        const Catalog& Current() {
            EnsureMutationCatalog();
            return *g_current.load();
        }
    }

    void PublishMutationCatalog(std::vector<MutDef> defs) {
        auto next = std::make_unique<Catalog>();
        next->defs = std::move(defs);
        for (std::size_t i = 0; i < next->defs.size(); ++i) {
            next->index[next->defs[i].id] = i;
        }
        std::lock_guard lock(g_mx);
        g_loaded.push_back(std::move(next));
        g_current.store(g_loaded.back().get());
    }

    bool LoadMutationCatalogJson(std::string_view json, std::string* err) {
        try {
            PublishBuiltins(ParseBuiltins(json, &Embedded()));
            return true;
        } catch (const std::exception& e) {
            if (err) {
                *err = e.what();
            }
            return false;
        }
    }

    bool LoadMutationCatalogFile(const std::filesystem::path& path, std::string* err) {
        std::ifstream in(path, std::ios::binary);
        if (!in) {
            if (err) {
                *err = "could not open " + path.string();
            }
            return false;
        }
        std::ostringstream ss;
        ss << in.rdbuf();
        return LoadMutationCatalogJson(ss.str(), err);
    }

    void LoadEmbeddedMutationCatalog() { PublishBuiltins(Embedded()); }

    void EnsureMutationCatalog() {
        if (!g_current.load()) {
            std::lock_guard lock(g_mx);
            if (!g_current.load()) {
                LoadEmbeddedMutationCatalog();
            }
        }
    }

    const std::vector<MutDef>& MutationCatalog() { return Current().defs; }

    const std::vector<MutDef>& BuiltinMutations() {
        EnsureMutationCatalog();
        std::lock_guard lock(g_mx);
        return *g_builtins;
    }

    const MutDef* FindMutDef(MutId id) {
        const auto& catalog = Current();
        const auto it = catalog.index.find(id);
        return it == catalog.index.end() ? nullptr : &catalog.defs[it->second];
    }

    std::string MutLabel(MutId id) {
        const auto* def = FindMutDef(CanonicalMut(id));
        return def && !def->label.empty() ? def->label : MutIdName(id);
    }

    std::int32_t HairTintFor(MutId id) {
        if (const auto* def = FindMutDef(id)) {
            return def->hairTint;
        }
        return -1;
    }

    std::string EyesKeywordFor(MutId id) {
        if (const auto* def = FindMutDef(id); def && !def->eyesKeyword.empty()) {
            return def->eyesKeyword;
        }
        // Legacy / missing catalog field — VampireReal still soft-swaps vamp eyes.
        if (IsVampMut(id)) {
            return "vampire";
        }
        return {};
    }
}
