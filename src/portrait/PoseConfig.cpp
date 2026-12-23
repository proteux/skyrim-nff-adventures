#include "portrait/PoseConfig.h"

#include <algorithm>
#include <fstream>
#include <string_view>
#include <system_error>
#include <unordered_set>
#include <utility>

namespace nffa::portrait {
    namespace {
        constexpr int kVersion = 1;

        std::string Trim(std::string_view s) {
            constexpr std::string_view kSpace = " \t\r\n";
            const auto first = s.find_first_not_of(kSpace);
            if (first == std::string_view::npos) {
                return {};
            }
            return std::string(s.substr(first, s.find_last_not_of(kSpace) - first + 1));
        }

        std::string Text(const nlohmann::json& j, const char* key) {
            const auto it = j.find(key);
            return it != j.end() && it->is_string() ? Trim(it->get<std::string>()) : std::string{};
        }

        bool Flag(const nlohmann::json& j, const char* key, bool fallback) {
            const auto it = j.find(key);
            return it != j.end() && it->is_boolean() ? it->get<bool>() : fallback;
        }

        nlohmann::json Without(nlohmann::json j, std::initializer_list<const char*> known) {
            for (const char* key : known) {
                j.erase(key);
            }
            return j;
        }
    }

    std::string PoseId(const std::string& source, const std::string& event) {
        return source.empty() ? "custom:" + event : "fnis:" + source + ":" + event;
    }

    std::string TidyPoseLabel(std::string_view event) {
        const auto upper = [](char c) { return c >= 'A' && c <= 'Z'; };
        const auto lower = [](char c) { return c >= 'a' && c <= 'z'; };
        auto name = event;
        // OpenAnim author tag.
        if (name.size() > 4 && name[0] == '_' && upper(name[1]) && lower(name[2]) && name[3] == '-') {
            name.remove_prefix(4);
        }
        // The first (or only) actor. Later ones keep their number, so partners stay apart.
        if (name.size() > 2 && name.ends_with("_0")) {
            name.remove_suffix(2);
        }
        std::string out;
        const auto space = [&out] {
            if (!out.empty() && out.back() != ' ') {
                out += ' ';
            }
        };
        for (std::size_t i = 0; i < name.size(); ++i) {
            const char c = name[i];
            if (c == '_' || c == '-' || c == ' ') {
                space();
                continue;
            }
            // Before a capital that starts a word, and before +, which marks a variant.
            const bool afterLower = i > 0 && lower(name[i - 1]);
            const bool beforeLower = i + 1 < name.size() && lower(name[i + 1]);
            if (c == '+' || (upper(c) && (afterLower || (beforeLower && i > 0 && upper(name[i - 1]))))) {
                space();
            }
            out += c;
        }
        out = Trim(out);
        if (out.empty()) {
            return std::string(event);
        }
        if (lower(out[0])) {
            out[0] = static_cast<char>(out[0] - 'a' + 'A');
        }
        return out;
    }

    PoseConfig PoseConfigFromJson(const nlohmann::json& j) {
        PoseConfig config;
        if (!j.is_object()) {
            return config;
        }
        if (const auto it = j.find("builtins"); it != j.end() && it->is_object()) {
            for (std::size_t i = 0; i < kBuiltinPoses.size(); ++i) {
                config.builtins[i] = Flag(*it, kBuiltinPoses[i].id, true);
            }
        }
        if (const auto it = j.find("poses"); it != j.end() && it->is_array()) {
            std::unordered_set<std::string> seen;
            for (const auto& row : *it) {
                if (!row.is_object()) {
                    continue;
                }
                ImportedPose pose;
                pose.event = Text(row, "event");
                pose.source = Text(row, "source");
                pose.id = PoseId(pose.source, pose.event);
                if (pose.event.empty() || !seen.insert(pose.id).second) {
                    continue;
                }
                pose.label = Text(row, "label");
                if (pose.label.empty() || pose.label == pose.event) {  // never renamed
                    pose.label = TidyPoseLabel(pose.event);
                }
                pose.once = Flag(row, "once", false);
                pose.object = Flag(row, "object", false);
                pose.moves = Flag(row, "moves", false);
                pose.enabled = Flag(row, "enabled", true);
                pose.extra = Without(row, { "id", "label", "event", "source", "once", "object", "moves", "enabled" });
                config.poses.push_back(std::move(pose));
            }
        }
        config.hideShield = Flag(j, "hideShield", false);
        config.extra = Without(j, { "version", "builtins", "poses", "hideShield" });
        return config;
    }

    nlohmann::json PoseConfigToJson(const PoseConfig& config) {
        nlohmann::json j = config.extra;
        j["version"] = kVersion;
        j["hideShield"] = config.hideShield;
        j["builtins"] = nlohmann::json::object();
        for (std::size_t i = 0; i < kBuiltinPoses.size(); ++i) {
            j["builtins"][kBuiltinPoses[i].id] = config.builtins[i];
        }
        j["poses"] = nlohmann::json::array();
        for (const auto& pose : config.poses) {
            nlohmann::json row = pose.extra;
            row["id"] = pose.id;
            row["label"] = pose.label;
            row["event"] = pose.event;
            row["source"] = pose.source;
            row["once"] = pose.once;
            row["object"] = pose.object;
            row["moves"] = pose.moves;
            row["enabled"] = pose.enabled;
            j["poses"].push_back(std::move(row));
        }
        return j;
    }

    void KeepUnknownFields(PoseConfig& config, const PoseConfig& saved) {
        config.extra = saved.extra;
        for (auto& pose : config.poses) {
            const auto it = std::ranges::find(saved.poses, pose.id, &ImportedPose::id);
            pose.extra = it != saved.poses.end() ? it->extra : nlohmann::json::object();
        }
    }

    std::vector<BoothPose> BoothPoseList(const PoseConfig& config) {
        std::vector<BoothPose> out;
        for (std::size_t i = 0; i < kBuiltinPoses.size(); ++i) {
            if (config.builtins[i]) {
                out.push_back({ .label = kBuiltinPoses[i].label,
                    .ref = kBuiltinPoses[i].idle,
                    .holds = kBuiltinPoses[i].holds,
                    .stop = kBuiltinPoses[i].stop });
            }
        }
        for (const auto& pose : config.poses) {
            if (pose.enabled) {
                out.push_back({ .label = pose.label,
                    .ref = pose.event,
                    .isEvent = !pose.source.empty(),
                    .imported = true,
                    .once = pose.once });
            }
        }
        if (out.empty()) {
            out.push_back({ .label = kBuiltinPoses[0].label, .ref = kBuiltinPoses[0].idle });
        }
        return out;
    }

    PoseConfig LoadPoseConfig(const std::filesystem::path& file, std::string* error) {
        std::error_code ec;
        if (!std::filesystem::exists(file, ec)) {
            return {};
        }
        try {
            std::ifstream in(file, std::ios::binary);
            const auto j = nlohmann::json::parse(in);
            if (j.is_object()) {
                return PoseConfigFromJson(j);
            }
            if (error) {
                *error = "not a JSON object";
            }
        } catch (const std::exception& e) {
            if (error) {
                *error = e.what();
            }
        }
        return {};
    }

    bool SavePoseConfig(const std::filesystem::path& file, PoseConfig config) {
        std::string error;
        KeepUnknownFields(config, LoadPoseConfig(file, &error));

        std::error_code ec;
        std::filesystem::create_directories(file.parent_path(), ec);
        auto temp = file;
        temp += L".tmp";
        {
            std::ofstream out(temp, std::ios::binary | std::ios::trunc);
            out << PoseConfigToJson(config).dump(2, ' ', false, nlohmann::json::error_handler_t::replace) << '\n';
            out.close();
            if (!out) {
                std::filesystem::remove(temp, ec);
                return false;
            }
        }
        if (!error.empty()) {
            auto backup = file;
            backup += L".bak";
            std::filesystem::rename(file, backup, ec);
        }
        std::filesystem::rename(temp, file, ec);
        if (ec) {
            std::error_code ignored;
            std::filesystem::remove(temp, ignored);
            return false;
        }
        return true;
    }
}
