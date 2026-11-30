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

    FormRef RefOf(RE::TESForm* form);
    FormRef RefOfRuntimeId(std::uint32_t runtimeId);
    RE::TESForm* Resolve(const FormRef& ref);
    std::uint32_t ResolveRuntimeId(const FormRef& ref);
}
