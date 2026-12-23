#pragma once

#include <cstdint>
#include <string_view>

namespace nffa::mutation {
    // Stable string ids persisted in cosave — never renumber meaning; add new names only.
    // Mutations from packs have no enumerator: Ids.cpp hands them values above Count at runtime, so their
    // number differs between sessions and only their name ("pack:Name") may be saved.
    enum class MutId : std::uint16_t {
        None = 0,
        // Appearance
        HairShift,
        ScarFace,
        ScarBurn,
        ScarClaw,
        BodyHeavy,
        BodyGaunt,
        BodyMuscle,
        PaleEyes,
        WereCosmetic,
        TattooBrand,
        TattooRitual,
        MissingEye,
        Limp,
        // Vices
        SkoomaHabit,
        AlcoholHabit,
        GamblingItch,
        Insomnia,
        BloodThirst,
        PhobiaCaves,
        PhobiaFire,
        PhobiaFalmer,
        PhobiaUndead,
        ZealDivine,
        ZealDaedra,
        // Gear / skills
        TrophyWeapon,
        DamagedKit,
        CursedTrophy,
        SkillQuirkCombat,
        SkillQuirkStealth,
        SkillQuirkArcane,
        SkillQuirkDig,
        SkillQuirkSocial,
        // Rare themes
        VampireReal,
        VampireCosmetic,
        WereReal,
        DraugrTouched,
        FalmerScarred,
        DwemerScrap,
        HagravenBargain,
        Frostbitten,
        SprigganMark,
        FelTouched,
        DaedraTouched,
        Haunted,
        // Success-leaning boons
        DivineFavor,
        ArcaneAttuned,
        BattleHardened,
        ShadowSoft,
        LuckyCharm,
        Woodswalker,
        Count
    };

    enum class RelKind : std::uint8_t {
        None = 0,
        Friend,
        Rival,
        Lover,
        Married,
        Mentor,  // a mentors b (asymmetric stored as Friend + flag)
    };

    enum class Tag : std::uint8_t {
        None = 0,
        Undead,
        Falmer,
        Dwemer,
        Nightlife,
        Wilderness,
        Cave,
        Fire,
        Frost,
        Daedra,
        Divine,
    };

    inline const char* BuiltinMutName(MutId id) {
        switch (id) {
        case MutId::HairShift: return "HairShift";
        case MutId::ScarFace: return "ScarFace";
        case MutId::ScarBurn: return "ScarBurn";
        case MutId::ScarClaw: return "ScarClaw";
        case MutId::BodyHeavy: return "BodyHeavy";
        case MutId::BodyGaunt: return "BodyGaunt";
        case MutId::BodyMuscle: return "BodyMuscle";
        case MutId::PaleEyes: return "PaleEyes";
        case MutId::WereCosmetic: return "WereCosmetic";
        case MutId::TattooBrand: return "TattooBrand";
        case MutId::TattooRitual: return "TattooRitual";
        case MutId::MissingEye: return "MissingEye";
        case MutId::Limp: return "Limp";
        case MutId::SkoomaHabit: return "SkoomaHabit";
        case MutId::AlcoholHabit: return "AlcoholHabit";
        case MutId::GamblingItch: return "GamblingItch";
        case MutId::Insomnia: return "Insomnia";
        case MutId::BloodThirst: return "BloodThirst";
        case MutId::PhobiaCaves: return "PhobiaCaves";
        case MutId::PhobiaFire: return "PhobiaFire";
        case MutId::PhobiaFalmer: return "PhobiaFalmer";
        case MutId::PhobiaUndead: return "PhobiaUndead";
        case MutId::ZealDivine: return "ZealDivine";
        case MutId::ZealDaedra: return "ZealDaedra";
        case MutId::TrophyWeapon: return "TrophyWeapon";
        case MutId::DamagedKit: return "DamagedKit";
        case MutId::CursedTrophy: return "CursedTrophy";
        case MutId::SkillQuirkCombat: return "SkillQuirkCombat";
        case MutId::SkillQuirkStealth: return "SkillQuirkStealth";
        case MutId::SkillQuirkArcane: return "SkillQuirkArcane";
        case MutId::SkillQuirkDig: return "SkillQuirkDig";
        case MutId::SkillQuirkSocial: return "SkillQuirkSocial";
        case MutId::VampireReal: return "VampireReal";
        case MutId::VampireCosmetic: return "VampireCosmetic";
        case MutId::WereReal: return "WereReal";
        case MutId::DraugrTouched: return "DraugrTouched";
        case MutId::FalmerScarred: return "FalmerScarred";
        case MutId::DwemerScrap: return "DwemerScrap";
        case MutId::HagravenBargain: return "HagravenBargain";
        case MutId::Frostbitten: return "Frostbitten";
        case MutId::SprigganMark: return "SprigganMark";
        case MutId::FelTouched: return "FelTouched";
        case MutId::DaedraTouched: return "DaedraTouched";
        case MutId::Haunted: return "Haunted";
        case MutId::DivineFavor: return "DivineFavor";
        case MutId::ArcaneAttuned: return "ArcaneAttuned";
        case MutId::BattleHardened: return "BattleHardened";
        case MutId::ShadowSoft: return "ShadowSoft";
        case MutId::LuckyCharm: return "LuckyCharm";
        case MutId::Woodswalker: return "Woodswalker";
        default: return "None";
        }
    }

    // Never null, and valid until the game exits. "None" for an id nobody registered.
    const char* MutIdName(MutId id);
    // Built-in or already registered; None otherwise.
    MutId MutIdFromName(std::string_view name);
    // "pack:Name", both parts letters, digits and underscores.
    bool IsPackMutName(std::string_view name);
    // The id for a pack mutation, registering the name the first time. None if it isn't a pack name.
    MutId RegisterMutName(std::string_view name);
    // For names read from a save: registers pack names, so a missing pack's mutations are kept, not lost.
    MutId MutIdFromSave(std::string_view name);

    inline bool IsPackMut(MutId id) { return static_cast<std::uint16_t>(id) > static_cast<std::uint16_t>(MutId::Count); }

    // Old saves hold the cosmetic ids until they are applied; their rules are the real one's.
    inline MutId CanonicalMut(MutId id) {
        switch (id) {
        case MutId::VampireCosmetic: return MutId::VampireReal;
        case MutId::WereCosmetic: return MutId::WereReal;
        default: return id;
        }
    }

    // BodyHeavy / BodyGaunt / BodyMuscle — keyed SKEE morphs that stack intensity under "NFFA".
    inline bool IsBodyMorphMut(MutId id) {
        return id == MutId::BodyHeavy || id == MutId::BodyGaunt || id == MutId::BodyMuscle;
    }

    // VampireReal is the rolled id; VampireCosmetic remains for legacy cosaves (coalesced on apply).
    inline bool IsVampMut(MutId id) {
        return id == MutId::VampireReal || id == MutId::VampireCosmetic;
    }

    // WereReal is the rolled id; WereCosmetic remains for legacy cosaves (coalesced on apply).
    inline bool IsWereMut(MutId id) {
        return id == MutId::WereReal || id == MutId::WereCosmetic;
    }

    inline const char* RelKindName(RelKind k) {
        switch (k) {
        case RelKind::Friend: return "Friend";
        case RelKind::Rival: return "Rival";
        case RelKind::Lover: return "Lover";
        case RelKind::Married: return "Married";
        case RelKind::Mentor: return "Mentor";
        default: return "None";
        }
    }

    inline RelKind RelKindFromName(std::string_view name) {
        if (name == "Friend") return RelKind::Friend;
        if (name == "Rival") return RelKind::Rival;
        if (name == "Lover") return RelKind::Lover;
        if (name == "Married") return RelKind::Married;
        if (name == "Mentor") return RelKind::Mentor;
        return RelKind::None;
    }
}
