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

    // How a best kit uses a piece. A backup is kept but not scored: see PlanWeapons.
    enum class GearUse : std::uint8_t { Main, OffHand, Backup };

    // One wearable copy of an item and the Power it is worth.
    template <class T>
    struct GearCopy {
        T* form = nullptr;
        float value = 0.0f;
        float share = 1.0f;  // below 1 for an off-hand weapon
        GearUse use = GearUse::Main;

        float Power() const { return value * share; }
    };
    struct Kit {
        std::vector<GearCopy<RE::TESObjectARMO>> armor;
        std::vector<GearCopy<RE::TESObjectWEAP>> weapons;
        // Where the armor is kept if not in their own inventory. Only valid as long as the kit is in use.
        RE::TESObjectREFR* chest = nullptr;
        bool dualWields = false;
    };

    GearClass GearClassOf(const RE::TESForm* form);
    Wearer WearerOf(RE::Actor* actor);
    // Whether their combat style lets the AI fight with a weapon in each hand.
    bool CanDualWield(RE::Actor* actor);
    // What the copies that can be used at once are worth in Power to this wearer, best first.
    // Custom enchantments and tempering are read from entry; pass nullptr to score the base form only.
    std::vector<float> GearCopyValues(RE::TESForm* form, std::int32_t count, const RE::InventoryEntryData* entry,
        const Wearer& who);
    // Gear points of a plain copy for someone it suits (cloth: without magic skill), before
    // PowerWeights::gear. 0 for anything but armor and weapons.
    float GearPoints(RE::TESForm* form);
    // Armor from normalChest, else inventory. Weapons always from inventory. Chest armor counts with its
    // custom enchantments and tempering, though the copy NFF dresses them in is a plain one.
    Kit CollectKit(RE::Actor* actor, RE::TESObjectREFR* normalChest);
    // Best non-overlapping armor, and the weapons (with or without a shield) from PlanWeapons, main one first.
    Kit PickBestKit(const Kit& kit);
    // What they have on right now. Worn flags also cover followers who are away. With a Normal
    // chest, armor counts only while the chest still holds it: recalling a piece leaves a worn copy.
    Kit CollectWornKit(RE::Actor* actor, RE::TESObjectREFR* normalChest);
    float SpellbookScore(RE::Actor* actor, Family family);
    float SkillScore(RE::Actor* actor, Family family);
    int SkillPillar(RE::Actor* actor);
    // gear: what they go out in, from game::MissionKit. Every piece in it counts.
    MemberPower ScoreMember(RE::Actor* actor, Family family, const Kit& gear);
    // How improved one copy is: enchanted 2, tempered 1, both 3, plain (or null) 0.
    int CopyRank(const RE::ExtraDataList* list);
    // The copy a kit puts on: the highest CopyRank, the first on a tie. Null when none is improved.
    RE::ExtraDataList* BestCopy(const RE::InventoryEntryData* entry);
    // Their resistance with gear on in place of the armor they wear now.
    float ResistWith(RE::Actor* actor, RE::ActorValue av, const Kit& gear);
    // Summed Power with the mixed-specialty bonus; bonds are applied by Engine preview.
    float TeamPower(const std::vector<MemberPower>& members);
    // gear: one kit per actor, same order.
    bool DemandMet(const std::vector<RE::Actor*>& actors, const std::vector<Kit>& gear, const SkillDemand& demand);
}
