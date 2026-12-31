#pragma once

#include "mission/GearFormulas.h"
#include "mission/Types.h"

#include <functional>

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
        // This copy's own data (enchantment, tempering, name); null for a plain one. Belongs to the container,
        // so only valid until something moves.
        const RE::ExtraDataList* list = nullptr;
        float share = 1.0f;  // below 1 for an off-hand weapon
        GearUse use = GearUse::Main;
        bool pinned = false;  // by the player: always used, whatever it is worth

        float Power() const { return value * share; }
    };
    struct Kit {
        std::vector<GearCopy<RE::TESObjectARMO>> armor;
        std::vector<GearCopy<RE::TESObjectWEAP>> weapons;
        bool dualWields = false;
    };

    GearClass GearClassOf(const RE::TESForm* form);
    Wearer WearerOf(RE::Actor* actor);
    // Whether their combat style lets the AI fight with a weapon in each hand.
    bool CanDualWield(RE::Actor* actor);
    // What one copy is worth in Power to this wearer, with its custom enchantment and tempering.
    float GearCopyValue(RE::TESForm* form, const RE::ExtraDataList* list, const Wearer& who);
    // What enchants this copy: its custom enchantment, else the item's own. Null if nothing does.
    const RE::EnchantmentItem* EnchantmentOf(const RE::TESForm* form, const RE::ExtraDataList* list);
    // Gear points of a plain copy for someone it suits (cloth: without magic skill), before
    // PowerWeights::gear. 0 for anything but armor and weapons.
    float GearPoints(RE::TESForm* form);
    // Armor from normalChest, else inventory. Weapons always from inventory. Chest armor counts with its
    // custom enchantments and tempering, though the copy NFF dresses them in is a plain one.
    // isPinned marks the copies the player pinned.
    using PinTest = std::function<bool(const RE::TESForm* form, const RE::ExtraDataList* list)>;
    Kit CollectKit(RE::Actor* actor, RE::TESObjectREFR* normalChest, const PinTest& isPinned = {});
    // Best non-overlapping armor, and the weapons (with or without a shield) from PlanWeapons, main one first.
    // Pinned pieces always make it.
    Kit PickBestKit(const Kit& kit);
    // What they have on right now. Worn flags also cover followers who are away. With a Normal
    // chest, armor counts only while the chest still holds it: recalling a piece leaves a worn copy.
    Kit CollectWornKit(RE::Actor* actor, RE::TESObjectREFR* normalChest);
    // A spell that counts toward Power.
    struct KnownSpell {
        RE::SpellItem* spell = nullptr;
        std::size_t school = 0;     // index into SpellScoring::schools rows
        std::int32_t required = 0;  // skill level of the spell (0/25/50/75/100)
        float skill = 0.0f;         // the caster's skill in its school
    };
    // Every scored spell they know, from their base and learned since, in no particular order.
    std::vector<KnownSpell> KnownSpells(RE::Actor* actor);
    float SpellbookScore(const std::vector<KnownSpell>& known, Family family);
    float SpellbookScore(RE::Actor* actor, Family family);
    float SkillScore(RE::Actor* actor, Family family);
    int SkillPillar(RE::Actor* actor);
    // gear: what they go out in, from game::MissionKit. Every piece in it counts.
    MemberPower ScoreMember(RE::Actor* actor, Family family, const Kit& gear);
    // Their resistance with gear on in place of the armor they wear now.
    float ResistWith(RE::Actor* actor, RE::ActorValue av, const Kit& gear);
    // Summed Power with the mixed-specialty bonus; bonds are applied by Engine preview.
    float TeamPower(const std::vector<MemberPower>& members);
    // gear: one kit per actor, same order.
    bool DemandMet(const std::vector<RE::Actor*>& actors, const std::vector<Kit>& gear, const SkillDemand& demand);
}
