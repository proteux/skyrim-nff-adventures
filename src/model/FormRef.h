#pragma once

#include <cctype>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace RE {
    class TESForm;
}

namespace nffa::model {
    inline std::string SanitizePlugin(std::string_view plugin) {
        std::string out;
        out.reserve(plugin.size());
        for (unsigned char c : plugin) {
            if (std::isalnum(c)) {
                out.push_back(static_cast<char>(std::tolower(c)));
            } else {
                out.push_back('_');
            }
        }
        while (!out.empty() && out.back() == '_') {
            out.pop_back();
        }
        return out.empty() ? "unknown" : out;
    }

    struct FormRef {
        std::string plugin;
        std::uint32_t localId = 0;

        bool empty() const { return plugin.empty() || localId == 0; }
        std::string key() const { return std::format("{}:{:06X}", plugin, localId & 0xFFFFFFu); }
        std::string stem() const {
            if (empty()) {
                return {};
            }
            return std::format("{}_{:06x}", SanitizePlugin(plugin), localId & 0xFFFFFFu);
        }
    };

    // Where a runtime form id says the form was defined: its plugin's slot and its id within that plugin.
    struct FormIdParts {
        bool created = false;  // made during play, belongs to no plugin
        bool light = false;
        std::uint32_t index = 0;
        std::uint32_t localId = 0;
    };

    constexpr FormIdParts SplitFormId(std::uint32_t formId) {
        const std::uint32_t top = formId >> 24;
        if (top == 0xFF) {
            return { true, false, 0, 0 };
        }
        if (top == 0xFE) {
            return { false, true, (formId >> 12) & 0xFFFu, formId & 0xFFFu };
        }
        return { false, false, top, formId & 0xFFFFFFu };
    }

    inline void to_json(nlohmann::json& j, const FormRef& r) {
        j = nlohmann::json{ { "plugin", r.plugin }, { "formId", std::format("0x{:06X}", r.localId & 0xFFFFFFu) } };
    }

    inline void from_json(const nlohmann::json& j, FormRef& r) {
        r.plugin = j.value("plugin", "");
        if (j.contains("formId")) {
            if (j["formId"].is_string()) {
                auto s = j["formId"].get<std::string>();
                r.localId = static_cast<std::uint32_t>(std::stoul(s, nullptr, 0)) & 0xFFFFFFu;
            } else {
                r.localId = j["formId"].get<std::uint32_t>() & 0xFFFFFFu;
            }
        }
    }

    // The tint texture exported with an NPC's FaceGen, under Data/Textures.
    inline std::string FaceTintPath(const FormRef& npc) {
        return npc.empty() ? std::string{}
                           : std::format("Actors\\Character\\FaceGenData\\FaceTint\\{}\\{:08X}.dds", npc.plugin,
                                 npc.localId & 0xFFFFFFu);
    }

    FormRef RefOf(RE::TESForm* form);
    FormRef RefOfRuntimeId(std::uint32_t runtimeId);
    RE::TESForm* Resolve(const FormRef& ref);
    std::uint32_t ResolveRuntimeId(const FormRef& ref);
}
