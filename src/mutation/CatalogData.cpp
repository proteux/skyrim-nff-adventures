#include "mutation/CatalogData.h"

#include "mutation/Catalog.h"
#include "mutation/Cures.h"

#include "EmbeddedMutations.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <fstream>
#include <sstream>

namespace nffa::mutation {
    namespace {
        std::vector<MutDef> g_catalog;
        std::unordered_map<MutId, std::size_t> g_index;

        mission::Family FamilyFromString(std::string_view s) {
            if (s == "Stealth") {
                return mission::Family::Stealth;
            }
            if (s == "Arcane") {
                return mission::Family::Arcane;
            }
            if (s == "Dig" || s == "Excavation") {
                return mission::Family::Dig;
            }
            if (s == "Social") {
                return mission::Family::Social;
            }
            return mission::Family::Combat;
        }

        std::int32_t ParseTint(const nlohmann::json& v) {
            if (v.is_number_integer()) {
                return v.get<std::int32_t>();
            }
            if (v.is_string()) {
                const auto s = v.get<std::string>();
                if (s.empty()) {
                    return -1;
                }
                try {
                    return static_cast<std::int32_t>(std::stoul(s, nullptr, 0));
                } catch (...) {
                    return -1;
                }
            }
            return -1;
        }

        void ParseCandidates(const nlohmann::json& arr, std::vector<OverlayCandidate>& out) {
            if (!arr.is_array()) {
                return;
            }
            for (const auto& c : arr) {
                if (!c.is_object()) {
                    continue;
                }
                OverlayCandidate oc;
                oc.kind = c.value("kind", "");
                oc.name = c.value("name", "");
                if (c.contains("tint")) {
                    oc.tint = ParseTint(c["tint"]);
                }
                if (c.contains("alpha") && c["alpha"].is_number()) {
                    oc.alpha = std::clamp(c["alpha"].get<float>(), 0.0f, 1.0f);
                }
                if (c.contains("glow")) {
                    oc.glow = ParseTint(c["glow"]);
                }
                oc.backup = c.value("backup", false);
                if (c.contains("glowStrength") && c["glowStrength"].is_number()) {
                    oc.glowStrength = std::max(0.0f, c["glowStrength"].get<float>());
                }
                if (!oc.kind.empty() && !oc.name.empty()) {
                    out.push_back(std::move(oc));
                }
            }
        }

        bool ParseCatalogObject(const nlohmann::json& root, std::string* err) {
            if (!root.is_object() || !root.contains("mutations") || !root["mutations"].is_array()) {
                if (err) {
                    *err = "mutations.json: missing mutations array";
                }
                return false;
            }

            std::vector<MutDef> next;
            next.reserve(root["mutations"].size());
            for (const auto& row : root["mutations"]) {
                if (!row.is_object()) {
                    continue;
                }
                const auto idName = row.value("id", "");
                const auto id = MutIdFromName(idName);
                if (id == MutId::None) {
                    continue;  // unknown / future id without C++ apply hook
                }
                MutDef def;
                def.id = id;
                def.weight = row.value("weight", 1.0f);
                def.minTier = row.value("minTier", 1);
                def.onSuccess = row.value("onSuccess", true);
                def.onFail = row.value("onFail", true);
                def.biasTag = TagFromString(row.value("tag", ""));
                def.biasMult = row.value("tagBias", 2.0f);
                def.failWeightMult = row.value("failWeightMult", 1.0f);
                def.showInConfig = row.value("config", true);
                def.label = row.value("label", idName);
                def.group = row.value("group", "");
                def.cryptic = row.value("cryptic", "Something's different.");
                if (row.contains("reveal") && row["reveal"].is_array()) {
                    const auto& rev = row["reveal"];
                    if (!rev.empty() && rev[0].is_string()) {
                        def.reveal[0] = rev[0].get<std::string>();
                    }
                    if (rev.size() > 1 && rev[1].is_string()) {
                        def.reveal[1] = rev[1].get<std::string>();
                    }
                }
                if (def.reveal[0].empty()) {
                    def.reveal[0] = "I came back different. Hard to name. Sit with it a moment - you'll see.";
                }
                if (def.reveal[1].empty()) {
                    def.reveal[1] = "Something changed on the road. I'm still sorting it. Thanks for asking instead of staring.";
                }
                if (row.contains("familyBias") && row["familyBias"].is_object()) {
                    for (auto it = row["familyBias"].begin(); it != row["familyBias"].end(); ++it) {
                        if (it.value().is_number()) {
                            def.familyBias[FamilyFromString(it.key())] = it.value().get<float>();
                        }
                    }
                }
                if (row.contains("skillFamily") && row["skillFamily"].is_string()) {
                    def.hasSkillFamily = true;
                    def.skillFamily = FamilyFromString(row["skillFamily"].get<std::string>());
                }
                if (row.contains("overlays") && row["overlays"].is_object()) {
                    const auto& ov = row["overlays"];
                    def.overlayPriority = ov.value("priority", 99);
                    if (ov.contains("tint")) {
                        def.overlayTint = ParseTint(ov["tint"]);
                    }
                    if (ov.contains("alpha") && ov["alpha"].is_number()) {
                        def.overlayAlpha = ov["alpha"].get<float>();
                        if (def.overlayAlpha < 0.0f) {
                            def.overlayAlpha = 0.0f;
                        } else if (def.overlayAlpha > 1.0f) {
                            def.overlayAlpha = 1.0f;
                        }
                    }
                    ParseCandidates(ov.value("face", nlohmann::json::array()), def.faceCandidates);
                    ParseCandidates(ov.value("body", nlohmann::json::array()), def.bodyCandidates);
                    ParseCandidates(ov.value("hands", nlohmann::json::array()), def.handsCandidates);
                    ParseCandidates(ov.value("feet", nlohmann::json::array()), def.feetCandidates);
                }
                if (row.contains("hairTint")) {
                    def.hairTint = ParseTint(row["hairTint"]);
                }
                if (row.contains("eyes") && row["eyes"].is_string()) {
                    def.eyesKeyword = row["eyes"].get<std::string>();
                }
                if (row.contains("hairPlugins") && row["hairPlugins"].is_array()) {
                    for (const auto& p : row["hairPlugins"]) {
                        if (p.is_string() && !p.get<std::string>().empty()) {
                            def.hairPlugins.push_back(p.get<std::string>());
                        }
                    }
                }
                def.hairVanillaFallback = row.value("hairFallback", std::string("vanilla")) != "none";
                next.push_back(std::move(def));
            }

            if (next.empty()) {
                if (err) {
                    *err = "mutations.json: no recognized mutation ids";
                }
                return false;
            }

            ReplaceMutationCatalog(std::move(next));
            return true;
        }
    }

    void ReplaceMutationCatalog(std::vector<MutDef> defs) {
        g_catalog = std::move(defs);
        g_index.clear();
        for (std::size_t i = 0; i < g_catalog.size(); ++i) {
            g_index[g_catalog[i].id] = i;
        }
    }

    bool LoadMutationCatalogJson(std::string_view json, std::string* err) {
        try {
            const auto root = nlohmann::json::parse(json);
            if (!ParseCatalogObject(root, err)) {
                return false;
            }
            LoadCures(json);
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

    void LoadEmbeddedMutationCatalog() {
        std::string err;
        if (!LoadMutationCatalogJson(kEmbeddedMutationsJson, &err)) {
            g_catalog.clear();
            g_index.clear();
        }
    }

    void EnsureMutationCatalog() {
        if (g_catalog.empty()) {
            LoadEmbeddedMutationCatalog();
        }
    }

    const std::vector<MutDef>& MutationCatalog() {
        EnsureMutationCatalog();
        return g_catalog;
    }

    const MutDef* FindMutDef(MutId id) {
        EnsureMutationCatalog();
        auto it = g_index.find(id);
        if (it == g_index.end()) {
            return nullptr;
        }
        return &g_catalog[it->second];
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
