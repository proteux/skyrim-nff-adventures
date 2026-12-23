#pragma once

#include <array>
#include <filesystem>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

// Which poses the photo booth offers. Saved in booth-poses.json, which belongs to the player: the board's
// Config tab writes it, and builds never ship or overwrite it.
namespace nffa::portrait {
    struct BuiltinPose {
        const char* id;     // key in booth-poses.json: never rename
        const char* label;
        const char* idle;   // TESIdleForm editor ID; empty = play nothing and just stand
    };

    inline constexpr std::array<BuiltinPose, 7> kBuiltinPoses{ {
        { "IdleStand", "Stand", "" },
        { "IdleWarmHands", "Warm Hands", "IdleWarmHands" },
        { "IdleStudy", "Study", "IdleStudy" },
        { "IdleExamine", "Examine", "IdleExamine" },
        { "IdleGetAttention", "Get Attention", "IdleGetAttention" },
        { "IdleNervous", "Nervous", "IdleNervous" },
        { "IdleNoteRead", "Read Note", "IdleNoteRead" },
    } };

    struct ImportedPose {
        std::string id;      // PoseId(source, event)
        std::string label;
        std::string event;   // animation event, or an idle's editor ID when added by name
        std::string source;  // mod folder; empty = added by name
        bool once = false;
        bool object = false;
        bool moves = false;
        bool enabled = true;
        nlohmann::json extra = nlohmann::json::object();  // fields this build doesn't know
    };

    struct PoseConfig {
        std::array<bool, kBuiltinPoses.size()> builtins{};
        std::vector<ImportedPose> poses;  // booth order
        nlohmann::json extra = nlohmann::json::object();

        PoseConfig() { builtins.fill(true); }
    };

    // What the booth cycles through.
    struct BoothPose {
        std::string label;
        std::string ref;  // idle editor ID or animation event; empty = just stand
        bool isEvent = false;   // from an FNIS list: always an event, never an idle form
        bool imported = false;
        bool once = false;
    };

    std::string PoseId(const std::string& source, const std::string& event);

    // Never throws: malformed and duplicate entries are skipped, missing fields get defaults.
    PoseConfig PoseConfigFromJson(const nlohmann::json& j);
    nlohmann::json PoseConfigToJson(const PoseConfig& config);

    // The board sends back only what it knows; take over the unknown fields from the saved config.
    void KeepUnknownFields(PoseConfig& config, const PoseConfig& saved);

    // Built-ins first, then imported poses. Never empty: with everything off it is just Stand.
    std::vector<BoothPose> BoothPoseList(const PoseConfig& config);

    // A missing file is the default config. An unreadable one also gives the default, and sets error.
    PoseConfig LoadPoseConfig(const std::filesystem::path& file, std::string* error = nullptr);
    // Temp file, then rename. An unreadable old file is kept as <name>.bak.
    bool SavePoseConfig(const std::filesystem::path& file, PoseConfig config);
}
