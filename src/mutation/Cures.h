#pragma once

#include "mutation/Ids.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Which item cures which trait on an R&R trip: the "cures" list in mutations.json. Nothing in the code knows a
// cure by itself.
namespace nffa::mutation {
    // One food, drink or potion that cures traits on an R&R trip: a row of "cures" in mutations.json.
    struct CureDef {
        std::string name;    // for the log and when the item's own name can't be read
        std::string plugin;  // Skyrim.esm when the row names none
        std::uint32_t localId = 0;
        std::vector<MutId> removes;
        int recipeSlot = -1;  // >= 0: one of our own items, taught by a note
    };

    // Records PluginGen makes for each recipe slot. Saves store slots, so neither these nor a row's slot may
    // change. Keep in step with Tools/PluginGen/PluginGen/Program.cs.
    inline constexpr const char* kCurePlugin = "NFFAdventures.esp";
    inline constexpr std::uint32_t kCureBaseId = 0x8D0;
    inline constexpr int kMaxCureSlots = 16;
    inline constexpr std::uint32_t CureItemId(int slot) { return kCureBaseId + 5u * slot + 1; }
    inline constexpr std::uint32_t CureNoteId(int slot) { return kCureBaseId + 5u * slot + 3; }
    inline constexpr std::uint32_t CureGlobalId(int slot) { return kCureBaseId + 5u * slot + 4; }

    // Reads the text of a whole mutations.json. nullopt when it has no "cures" list. Rows that make no sense are
    // left out, with a line in warnings.
    std::optional<std::vector<CureDef>> ParseCures(std::string_view json, std::vector<std::string>& warnings);

    // Takes over the file's list; without one, the built-in copy of mutations.json supplies it.
    void LoadCures(std::string_view json);
    const std::vector<CureDef>& CureCatalog();
    const std::vector<std::string>& CureWarnings();
    // nullptr when this item isn't a cure, or doesn't remove that trait.
    const CureDef* FindCure(std::string_view plugin, std::uint32_t localId, MutId id);
}
