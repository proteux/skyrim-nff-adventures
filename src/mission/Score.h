#pragma once

#include "mission/GearFormulas.h"
#include "mission/Types.h"

namespace nffa::mission {
    struct MemberPower {
        std::uint32_t formId = 0;
        // Each part is already in Power; total is their sum.
        float level = 0;
        float skills = 0;
        float gear = 0;  // equipped armor and weapons
        float spells = 0;
        float consumable = 0;  // quality × appropriateness from packed supply
        float total = 0;
        int pillar = 0;  // rough specialty bucket for diversity
    };

    struct TeamScore {
        float teamPower = 0;
        float successChance = 0.0f;
        std::vector<bool> demandsMet;
        float gateFactor = 1.0f;
    };

    // One wearable copy of an item and the Power it is worth.
    template <class T>
    struct GearCopy {
        T* form = nullptr;
        float value = 0.0f;
    };
    struct Kit {
        std::vector<GearCopy<RE::TESObjectARMO>> armor;
        std::vector<GearCopy<RE::TESObjectWEAP>> weapons;
    };

    GearClass GearClassOf(const RE::TESForm* form);
    Wearer WearerOf(RE::Actor* actor);
    // What the copies that can be used at once are worth in Power to this wearer, best first.
    // Custom enchantments and tempering are read from entry; pass nullptr to score the base form only.
    std::vector<float> GearCopyValues(RE::TESForm* form, std::int32_t count, const RE::InventoryEntryData* entry,
        const Wearer& who);
    // Gear points of a plain copy for someone it suits (cloth: without magic skill), before
    // PowerWeights::gear. 0 for anything but armor and weapons.
    float GearPoints(RE::TESForm* form);
    // Armor from normalChest (base forms: NFF dresses them from a leveled list, so custom
    // enchantments never reach the worn copy), else inventory. Weapons always from inventory.
    Kit CollectKit(RE::Actor* actor, RE::TESObjectREFR* normalChest);
    // Best non-overlapping armor (2 rings ok) and the two best weapons.
    Kit PickBestKit(const Kit& kit);
    // What they have on right now. Worn flags also cover followers who are away. With a Normal
    // chest, armor counts only while the chest still holds it: recalling a piece leaves a worn copy.
    Kit CollectWornKit(RE::Actor* actor, RE::TESObjectREFR* normalChest);
    float SpellbookScore(RE::Actor* actor, Family family);
    float SkillScore(RE::Actor* actor, Family family);
    int SkillPillar(RE::Actor* actor);
    // Scores equipped gear only. normalChest: see CollectWornKit.
    MemberPower ScoreMember(RE::Actor* actor, Family family, RE::TESObjectREFR* normalChest);
    TeamScore ScoreTeam(const std::vector<MemberPower>& members, const MissionOffer& offer);
    bool DemandMet(const std::vector<RE::Actor*>& actors, const SkillDemand& demand);
}
