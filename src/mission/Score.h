#pragma once

#include "mission/Types.h"

namespace nffa::mission {
    struct MemberPower {
        std::uint32_t formId = 0;
        float level = 0;
        float skills = 0;
        float gear = 0;    // best wearable kit + spells
        float spells = 0;  // spellbook share of gear
        float consumable = 0;  // quality × appropriateness from packed supply
        float total = 0;
        int pillar = 0;  // rough specialty bucket for diversity
    };

    struct TeamScore {
        float teamPower = 0;
        float successChance = 0.0f;
        std::vector<bool> demandsMet;
        float undersizeFactor = 1.0f;
        float gateFactor = 1.0f;
    };

    // One wearable copy of an item and what it is worth.
    template <class T>
    struct GearCopy {
        T* form = nullptr;
        float value = 0.0f;
    };
    struct Kit {
        std::vector<GearCopy<RE::TESObjectARMO>> armor;
        std::vector<GearCopy<RE::TESObjectWEAP>> weapons;
    };

    // Values of the copies that can be used at once, best first. Custom enchantments are read
    // from entry; pass nullptr to score the base form only.
    std::vector<float> GearCopyValues(RE::TESForm* form, std::int32_t count, const RE::InventoryEntryData* entry);
    // Armor from normalChest (base forms: NFF dresses them from a leveled list, so custom
    // enchantments never reach the worn copy), else inventory. Weapons always from inventory.
    Kit CollectKit(RE::Actor* actor, RE::TESObjectREFR* normalChest);
    // Best non-overlapping armor (2 rings ok) and the two best weapons.
    Kit PickBestKit(const Kit& kit);
    float SpellbookScore(RE::Actor* actor);
    float SkillScore(RE::Actor* actor, Family family);
    int SkillPillar(RE::Actor* actor);
    // Armor from normalChest when present, else inventory; weapons always from inventory.
    MemberPower ScoreMember(RE::Actor* actor, Family family, RE::TESObjectREFR* normalChest);
    TeamScore ScoreTeam(const std::vector<MemberPower>& members, const MissionOffer& offer);
    bool DemandMet(const std::vector<RE::Actor*>& actors, const SkillDemand& demand);
}
