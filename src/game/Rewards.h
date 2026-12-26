#pragma once

#include "mission/Types.h"

#include <cstdint>
#include <map>
#include <string>

namespace nffa::game {
    // Scan load-order WEAP/ARMO (+ ENCH) once after data load.
    void RebuildGearLootPool();

    // Regroup droppable gear into sets if scoring.json changed since the last scan.
    void RefreshGearSets();

    // Performance 0.2–1.0 scales every reward. Gear is picked for out.memberFormIds.
    // seed diversifies rolls; 0 falls back to a time-based seed.
    void BuildHaul(int tier, int rarity, const std::vector<mission::RewardType>& types, float performance,
        mission::Family family, mission::ActiveMission& out, std::uint32_t seed = 0);

    // Legacy wrapper — uses Gold+Collectables+Smithing defaults; prefer BuildHaul.
    void BuildLootForSuccess(int tier, mission::Family family, mission::ActiveMission& out);

    // Applies permanent AV bumps for the mission family. Returns non-zero skill gains.
    // Optional focusAv adds a full primary bump on that skill (merged if already in the family mix).
    // Pass ActorValue::kNone (default) for no star focus. scale multiplies the primary bump
    // (1.0 Training / mutation quirks; SkillXpScale(false) for baseline mission XP).
    std::vector<mission::SkillGain> ApplySkillXp(RE::Actor* actor, mission::Family family, int tier,
        float performance = 1.0f, RE::ActorValue focusAv = RE::ActorValue::kNone, float scale = 1.0f);

    // Up to `levels` character levels when below the player: clear PCLevelMult if needed, write
    // base level, AddChange, and permanent Health/Magicka/Stamina by SkillPillar each step.
    // Returns how many levels were actually applied.
    int ApplyCharacterLevel(RE::Actor* actor, int levels = 1);

    // Scan load-order SPEL once after data load (teachable magic-school spells).
    void RebuildSpellLearnPool();
    // ~30% chance: teach one unknown rank-gated spell. preferSchoolAv biases the school.
    // Returns spell display name, or empty if none taught.
    std::string TryTeachMissionSpell(RE::Actor* actor, RE::ActorValue preferSchoolAv, std::uint32_t seed);

    void SetHaulChest(RE::TESObjectREFR* chest);
    RE::TESObjectREFR* HaulChest();
    // nffa_HaulReady global: 1 while a haul waits to be settled. Shows Sera's Settle / Sell lines.
    void SetHaulReady(bool ready);
    // A cure recipe's global: 1 shows it at the cooking pot.
    void SetRecipeKnown(RE::FormID globalId, bool known);
    // True after OpenHaul opens the Order Haul chest until ContainerMenu closes.
    bool ConsumeHaulMenuSession();

    bool GiveStagedToPlayer(const mission::ActiveMission& m);
    bool GiveStagedToContainer(RE::TESObjectREFR* container, const mission::ActiveMission& m, bool includeGold);
    // Legacy — deposits onto an actor; prefer GiveStagedToContainer(HaulChest()).
    bool GiveStagedToActor(RE::Actor* actor, const mission::ActiveMission& m, bool includeGold);

    // Move staged haul items still on from into to (older builds deposited onto Sera).
    void MigrateHaulFromActor(RE::Actor* from, RE::TESObjectREFR* to, const mission::ActiveMission& m);

    // Remove remaining staged haul items from container; returns gold value of what was removed.
    std::int32_t LiquidateRemainingHaul(RE::TESObjectREFR* container, const mission::ActiveMission& m);

    // Gold value per loot category at the prices LiquidateRemainingHaul pays; the coin is under "Gold".
    std::map<std::string, int> HaulValueByCategory(const mission::ActiveMission& m);

    // How many staged haul item units are still in the container (for empty-check after looting).
    std::int32_t CountRemainingHaul(RE::TESObjectREFR* container, const mission::ActiveMission& m);

    void OpenContainer(RE::TESObjectREFR* container);
}
