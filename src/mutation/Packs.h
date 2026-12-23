#pragma once

// Mutation packs: JSON files other mods drop in SKSE/Plugins/NFFAdventures/mutations. Authors read
// doc/MUTATION-PACKS.md; keep it and mutation-pack.schema.json in step with this.

#include "mutation/CatalogData.h"

#include <filesystem>
#include <functional>
#include <span>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace nffa::mutation {
    // What the loader asks the game. A question left unset is taken as yes, so packs load in tests.
    struct PackEnv {
        std::function<bool(const std::string&)> pluginLoaded;
        std::function<bool(const std::string&)> dllLoaded;
        std::function<bool(const std::string&)> textureExists;  // path under Data/Textures
        std::function<bool(const model::FormRef&)> formExists;
        std::function<std::int32_t(const model::FormRef&)> hairColor;  // 0x00RRGGBB; -1 = not a color form
    };

    struct PackFile {
        std::string name;  // file name, for messages
        std::string text;
    };

    // One thing a pack looks for: a row of the board's Add-ons table.
    struct PackDependency {
        enum class Kind { Plugin, Dll, Texture };
        Kind kind = Kind::Plugin;
        std::string name;
        std::string label;
        std::string note;
        bool required = false;
        bool ok = false;
        std::vector<std::string> neededBy;  // labels of the mutations that are off without it
    };

    struct PackInfo {
        std::string file;
        std::string id;
        std::string name;
        std::string author;
        std::string version;
        std::string error;  // why it did not load; empty = loaded
        std::vector<std::string> warnings;
        std::vector<PackDependency> dependencies;
        std::vector<std::string> offMutations;  // left out for a missing requirement
        int mutations = 0;                      // in use
    };

    // Puts packs on top of the built-ins and makes that the catalog. Every pack first, in the order given, then
    // every "extend". Call it again to reload: packs no longer there are gone.
    void LoadPacks(const std::vector<PackFile>& files, const PackEnv& env);
    // The *.json files of the folder, by name. A folder that doesn't exist has none.
    std::vector<PackFile> ReadPackFolder(const std::filesystem::path& folder);
    std::vector<PackInfo> LoadedPacks();
    // For the board's Config tab.
    nlohmann::json AddonsJson();

    std::span<const std::string_view> PackFields();
}
