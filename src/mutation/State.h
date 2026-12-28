#pragma once

#include "model/FormRef.h"
#include "mutation/Ids.h"
#include "mutation/OverlayCatalog.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace nffa::mutation {
    struct GearDelta {
        std::string plugin = "Skyrim.esm";
        std::uint32_t localId = 0;
        std::int32_t count = 1;
        bool removeInstead = false;  // damaged kit
        bool cursed = false;
        bool given = false;  // handed over once; if it is gone since, someone took it
        MutId mutId = MutId::None;  // which mutation brought it; None in older saves
    };

    // A permanent actor value change that comes with a mutation, and goes with its cure.
    struct StatTweak {
        MutId id = MutId::None;
        std::uint32_t actorValue = 0;  // RE::ActorValue
        float delta = 0.0f;
    };
    inline constexpr std::array kStatTweaks{
        StatTweak{ MutId::Limp, 30, -8.0f },           // SpeedMult
        StatTweak{ MutId::FelTouched, 41, 25.0f },     // ResistFire
        StatTweak{ MutId::Frostbitten, 43, 25.0f },    // ResistFrost
        StatTweak{ MutId::DaedraTouched, 44, 25.0f },  // ResistMagic
    };

    // The werewolf's own speed, tracked by FollowerState::wereSpeedApplied.
    inline constexpr StatTweak kWereSpeed{ MutId::WereReal, 30, 20.0f };  // SpeedMult

    // Skill points a mutation teaches once. They are learned, so a cure leaves them.
    inline bool TeachesSkill(MutId id) {
        switch (id) {
        case MutId::SkillQuirkCombat:
        case MutId::SkillQuirkStealth:
        case MutId::SkillQuirkArcane:
        case MutId::SkillQuirkDig:
        case MutId::SkillQuirkSocial:
        case MutId::BattleHardened:
            return true;
        default:
            return false;
        }
    }

    inline bool HasOneTimeStats(MutId id) {
        return TeachesSkill(id) || std::ranges::any_of(kStatTweaks, [id](const StatTweak& t) { return t.id == id; });
    }

    // Undoing these isn't supported: they change race, blood and form.
    inline bool IsPermanentMut(MutId id) {
        return id == MutId::None || id == MutId::VampireReal || id == MutId::VampireCosmetic ||
               id == MutId::WereReal || id == MutId::WereCosmetic;
    }

    // Comes and goes with an item: whoever carries a cursed weapon has it (FollowerState::SyncCurse).
    inline bool IsItemBoundMut(MutId id) { return id == MutId::CursedTrophy; }

    inline bool IsCurableMut(MutId id) { return !IsPermanentMut(id) && !IsItemBoundMut(id); }

    // What nobody would ask for: exhausted followers bring these home, and cure recipes start with them. Gifts,
    // trophies and a new haircut aren't, and neither is anything permanent: tiredness makes no vampires.
    inline bool IsUnwelcomeMut(MutId id) {
        if (!IsCurableMut(id)) {
            return false;
        }
        switch (id) {
        case MutId::SkillQuirkCombat:
        case MutId::SkillQuirkStealth:
        case MutId::SkillQuirkArcane:
        case MutId::SkillQuirkDig:
        case MutId::SkillQuirkSocial:
        case MutId::DivineFavor:
        case MutId::ArcaneAttuned:
        case MutId::BattleHardened:
        case MutId::ShadowSoft:
        case MutId::LuckyCharm:
        case MutId::Woodswalker:
        case MutId::TrophyWeapon:
        case MutId::DwemerScrap:
        case MutId::BodyMuscle:
        case MutId::HairShift:
            return false;
        default:
            return true;
        }
    }

    enum class TalkKind : std::uint8_t {
        Mutation = 0,
        Marriage = 1,
        Generic = 2,  // legacy / unknown — never treat as marriage
        Hemomancy = 3,  // Sacrosanct blood-magic rank unlock; variant = new rank (1..5)
        Beastblood = 4,  // Growl mortal ladder unlock; variant = new rank (1..5)
    };

    struct PendingTalk {
        TalkKind kind = TalkKind::Mutation;
        MutId mutId = MutId::None;  // unused when kind == Marriage / Hemomancy / Beastblood
        std::uint8_t variant = 0;   // mut/marriage: 0|1; hemomancy/beastblood: unlocked rank
    };

    // Stable RaceMenu overlay write — path relative under Data/Textures (NiOverride form).
    struct OverlayAssignment {
        MutId mutId = MutId::None;
        OverlayArea area = OverlayArea::Face;
        std::uint8_t slot = 0;
        std::string path;
        std::int32_t tint = -1;  // -1 = none; else 0x00RRGGBB
        float alpha = 1.0f;
        std::int32_t glow = -1;  // -1 = none; not saved, the catalog fills it in on every apply
        float glowStrength = 1.0f;
    };

    constexpr std::uint32_t kDwemerScrapId = 0x13999;     // Dwarven Sword, the scrap arm's stand-in
    constexpr std::uint32_t kOldDwemerScrapId = 0x139A0;  // what older saves were given: an Elven Mace

    // The cursed weapons, each handed out once. Saves store the ids: add new ones at the end. Keep in step with
    // AddCursedWeapons in Tools/PluginGen/PluginGen/Program.cs.
    inline constexpr const char* kCursedPlugin = "NFFAdventures.esp";
    struct CursedWeapon {
        std::uint32_t localId = 0;
        int tier = 3;
    };
    inline constexpr std::array kCursedWeapons{
        CursedWeapon{ 0x920, 3 }, CursedWeapon{ 0x921, 3 }, CursedWeapon{ 0x922, 3 },  // glass
        CursedWeapon{ 0x923, 4 }, CursedWeapon{ 0x924, 4 }, CursedWeapon{ 0x925, 4 }, CursedWeapon{ 0x926, 4 },  // ebony
        CursedWeapon{ 0x927, 5 }, CursedWeapon{ 0x928, 5 }, CursedWeapon{ 0x929, 5 },  // daedric
    };

    struct FollowerState {
        std::string key;  // FormRef::key()
        std::vector<MutId> muts;
        // Held mutations whose one-time stat changes are already on the actor (HasOneTimeStats).
        std::vector<MutId> statsApplied;
        std::vector<GearDelta> gear;
        std::vector<PendingTalk> pendingTalks;  // cleared after reveal dialogue
        bool curseTold = false;  // has talked about carrying a cursed weapon: only once
        std::vector<OverlayAssignment> overlays;
        // Each entry = paint one more unused overlay candidate for that mut on next apply.
        std::vector<MutId> pendingOverlayStacks;
        model::FormRef hairOriginal;  // HeadPart before HairShift
        model::FormRef hairChosen;    // HeadPart style assigned for HairShift
        model::FormRef hairColorOriginal;  // ColorForm before our tint (empty = was none)
        std::int32_t hairTintRgb = -1;     // currently applied 0x00RRGGBB; -1 = none
        model::FormRef eyesOriginal;  // HeadPart before catalog eyes swap
        model::FormRef eyesChosen;    // Soft-picked eye HeadPart for active eyes mut
        // We had the game rebuild their head at least once. Stays set after a cure: the game goes on painting the
        // face itself (TickFaceTints).
        bool headRebuilt = false;
        // Accumulated BodyHeavy/Gaunt/Muscle strength under SKEE key "NFFA" (0..1). Additive vs OBody.
        float bodyIntensity = 0.0f;
        // Sacrosanct hemomancy ladder (0=none, 1=Blood Seed … 5=Blood Guillotine). Soft-dep apply.
        int vampHemomancyRank = 0;
        // Growl mortal Beastblood ladder (0=none, 1=Beastblood … 5=racial). Soft-dep apply.
        int wereBeastbloodRank = 0;
        // Humanoid race before temporary WerewolfBeastRace swap (empty until first WereReal apply).
        model::FormRef raceOriginal;
        bool wereTransformed = false;
        // Game-days deadline for auto-revert (0 = none). Lunar form uses this only (no combat-end).
        float wereBeastUntilDays = 0.0f;
        // Combat transforms also revert when leaving combat; lunar / timed forms do not.
        bool wereBeastCombatLinked = false;
        // floor(daysPassed) of last lunar transform (once per night in the 3-night full Masser stretch).
        int wereLastLunarDay = -1;
        // True after SpeedMult +20 applied for WereReal (anti-limp); cleared on strip / post-revert reassert.
        bool wereSpeedApplied = false;
        bool needsApply = false;
        bool attractionToMen = true;
        bool attractionToWomen = true;
        float withdrawalUntilDays = 0.0f;  // vice rest-like penalty
        float highUntilDays = 0.0f;        // skooma just taken
        bool drunkApplied = false;         // we put their animation graph in the drunk state
        bool sweatApplied = false;         // we forced Wet Function wetness on them

        bool Has(MutId id) const {
            return std::find(muts.begin(), muts.end(), id) != muts.end();
        }

        bool Add(MutId id) {
            if (id == MutId::None || Has(id)) {
                return false;
            }
            muts.push_back(id);
            needsApply = true;
            return true;
        }

        // The curse belongs to the weapon: they have it exactly while they carry one. True when that changed.
        bool SyncCurse(bool carrying, std::uint8_t variant) {
            if (carrying == Has(MutId::CursedTrophy)) {
                return false;
            }
            if (carrying) {
                Add(MutId::CursedTrophy);
                if (!curseTold) {
                    pendingTalks.push_back({ TalkKind::Mutation, MutId::CursedTrophy, variant });
                }
                return true;
            }
            curseTold = curseTold || HasTold(MutId::CursedTrophy);
            std::erase(muts, MutId::CursedTrophy);
            std::erase_if(pendingTalks, [](const PendingTalk& t) {
                return t.kind == TalkKind::Mutation && t.mutId == MutId::CursedTrophy;
            });
            return true;
        }

        // Re-trigger of an overlay mut: queue another texture they don't already wear.
        void StackOverlay(MutId id) {
            if (id == MutId::None || !IsOverlayMut(id)) {
                return;
            }
            pendingOverlayStacks.push_back(id);
            needsApply = true;
        }

        // First hit or re-trigger: add delta to bodyIntensity (clamped 0..1) under the same body MutId.
        bool StackBodyMorph(MutId id, float delta) {
            if (!IsBodyMorphMut(id) || delta <= 0.0f) {
                return false;
            }
            if (!Has(id)) {
                muts.push_back(id);
            }
            bodyIntensity = std::min(1.0f, bodyIntensity + delta);
            needsApply = true;
            return true;
        }

        // Silent heal: BodyHeavy/BodyGaunt move 25% toward baseline each return. Muscle is permanent.
        // Returns true if intensity/muts changed (caller should ApplyFollower). No talk queued.
        bool DecayBodyTowardBaseline() {
            const bool heavy = Has(MutId::BodyHeavy);
            const bool gaunt = Has(MutId::BodyGaunt);
            if (!heavy && !gaunt) {
                return false;
            }
            bodyIntensity *= 0.75f;
            if (bodyIntensity < 0.05f) {
                bodyIntensity = 0.0f;
                muts.erase(std::remove_if(muts.begin(), muts.end(),
                               [](MutId id) { return id == MutId::BodyHeavy || id == MutId::BodyGaunt; }),
                    muts.end());
            }
            needsApply = true;
            return true;
        }

        bool WantsTalk() const { return !pendingTalks.empty(); }

        // Told the player about it, or never had to. Untold traits stay unnamed on the board.
        bool HasTold(MutId id) const {
            return Has(id) && std::ranges::none_of(pendingTalks, [id](const PendingTalk& t) {
                return t.kind == TalkKind::Mutation && t.mutId == id;
            });
        }

        // Held mutations whose stat changes still have to go on the actor; marks them as done.
        std::vector<MutId> TakeUnappliedStats() {
            std::vector<MutId> due;
            for (auto id : muts) {
                if (HasOneTimeStats(id) && !std::ranges::contains(statsApplied, id)) {
                    statsApplied.push_back(id);
                    due.push_back(id);
                }
            }
            return due;
        }

        // Stat changes the actor should have but lost, per actor value, given what each one's permanent modifier
        // is now. A wipe takes everything, so only a modifier back at zero counts: other mods share it.
        template <class ModifierOf>
        std::vector<StatTweak> LostStats(ModifierOf&& modifierOf) const {
            std::vector<StatTweak> sums;
            const auto add = [&sums](const StatTweak& t) {
                const auto it = std::ranges::find(sums, t.actorValue, &StatTweak::actorValue);
                if (it == sums.end()) {
                    sums.push_back(t);
                } else {
                    it->delta += t.delta;
                }
            };
            for (const auto& t : kStatTweaks) {
                if (std::ranges::contains(statsApplied, t.id)) {
                    add(t);
                }
            }
            if (wereSpeedApplied) {
                add(kWereSpeed);
            }
            std::erase_if(sums, [&](const StatTweak& t) {
                const float now = modifierOf(t.actorValue);
                return t.delta == 0.0f || now > 0.01f || now < -0.01f;
            });
            return sums;
        }
    };

    // What is left to undo on the actor after a mutation is gone from the state.
    struct CureEffects {
        std::vector<StatTweak> undoStats;    // subtract these
        bool restoreOpacity = false;
    };

    // Takes one mutation out of the state. False, with nothing changed, when they don't have it or it is
    // permanent. Appearance and abilities follow the mutation list on the next ApplyFollower.
    inline bool CureState(FollowerState& s, MutId id, CureEffects& out) {
        if (!IsCurableMut(id) || !s.Has(id)) {
            return false;
        }
        std::erase(s.muts, id);
        std::erase(s.pendingOverlayStacks, id);
        std::erase_if(s.pendingTalks,
            [id](const PendingTalk& t) { return t.kind == TalkKind::Mutation && t.mutId == id; });

        if (std::ranges::contains(s.statsApplied, id)) {
            for (const auto& t : kStatTweaks) {
                if (t.id == id) {
                    out.undoStats.push_back(t);
                }
            }
            std::erase(s.statsApplied, id);
        }
        if (IsBodyMorphMut(id) && !s.Has(MutId::BodyHeavy) && !s.Has(MutId::BodyGaunt) &&
            !s.Has(MutId::BodyMuscle)) {
            s.bodyIntensity = 0.0f;
        }
        if (id == MutId::SkoomaHabit) {
            s.highUntilDays = 0.0f;
        }
        if ((id == MutId::SkoomaHabit || id == MutId::AlcoholHabit) && !s.Has(MutId::SkoomaHabit) &&
            !s.Has(MutId::AlcoholHabit)) {
            s.withdrawalUntilDays = 0.0f;
        }
        out.restoreOpacity = id == MutId::Haunted;

        // Forget what it brought, whether or not they still have it. The item itself is theirs to keep.
        std::erase_if(s.gear, [&](const GearDelta& g) {
            bool ours = g.mutId == id;
            if (g.mutId == MutId::None) {  // older saves
                switch (id) {
                case MutId::DamagedKit: ours = g.removeInstead || g.localId == 0; break;
                case MutId::DwemerScrap: ours = g.localId == kOldDwemerScrapId; break;
                case MutId::TrophyWeapon:
                    ours = !g.cursed && !g.removeInstead && g.localId != 0 && g.localId != kOldDwemerScrapId;
                    break;
                default: break;
                }
            }
            return ours;
        });
        s.needsApply = true;
        return true;
    }

    struct BondEdge {
        std::string a;  // FormRef keys, canonical a < b lexicographically for undirected
        std::string b;
        float affinity = 0.0f;
        RelKind kind = RelKind::None;
        int level = 0;  // 1..5
        bool locked = false;  // married / locked romance

        static std::pair<std::string, std::string> Canon(std::string x, std::string y) {
            if (y < x) {
                std::swap(x, y);
            }
            return { std::move(x), std::move(y) };
        }

        std::string edgeKey() const { return a + "|" + b; }
    };

    // Debug / History tab: one line per mutation or bond change (not shown when debug is off).
    struct HistoryEntry {
        float whenGameDays = 0.0f;
        std::string whenLabel;  // in-game calendar stamp, e.g. "17 Last Seed, 14:22"
        std::string mission;
        bool success = false;
        std::string who;     // display name at event time
        std::string key;     // FormRef key (optional for bonds)
        std::string kind;    // "mut" | "bond"
        std::string detail;  // e.g. "ScarFace, Limp" or "Mira + Lydia → Married"
    };

    struct Ledger {
        std::unordered_map<std::string, FollowerState> followers;
        std::unordered_map<std::string, BondEdge> bonds;  // edgeKey -> edge
        std::vector<HistoryEntry> history;               // newest at end; capped

        FollowerState& Ensure(const std::string& key) {
            auto& s = followers[key];
            if (s.key.empty()) {
                s.key = key;
            }
            return s;
        }

        void PushHistory(HistoryEntry e) {
            history.push_back(std::move(e));
            constexpr std::size_t kMax = 60;
            if (history.size() > kMax) {
                history.erase(history.begin(), history.begin() + static_cast<std::ptrdiff_t>(history.size() - kMax));
            }
        }

        BondEdge* FindBond(const std::string& ka, const std::string& kb) {
            auto [a, b] = BondEdge::Canon(ka, kb);
            auto it = bonds.find(a + "|" + b);
            return it == bonds.end() ? nullptr : &it->second;
        }

        const BondEdge* FindBond(const std::string& ka, const std::string& kb) const {
            auto [a, b] = BondEdge::Canon(ka, kb);
            auto it = bonds.find(a + "|" + b);
            return it == bonds.end() ? nullptr : &it->second;
        }

        BondEdge& EnsureBond(const std::string& ka, const std::string& kb) {
            auto [a, b] = BondEdge::Canon(ka, kb);
            const std::string ek = a + "|" + b;
            auto& e = bonds[ek];
            if (e.a.empty()) {
                e.a = a;
                e.b = b;
            }
            return e;
        }

        void clear() {
            followers.clear();
            bonds.clear();
            history.clear();
        }
    };

    inline void to_json(nlohmann::json& j, const HistoryEntry& e) {
        j = nlohmann::json{ { "when", e.whenGameDays }, { "whenLabel", e.whenLabel }, { "mission", e.mission },
            { "success", e.success }, { "who", e.who }, { "key", e.key }, { "kind", e.kind }, { "detail", e.detail } };
    }

    inline void from_json(const nlohmann::json& j, HistoryEntry& e) {
        e.whenGameDays = j.value("when", 0.0f);
        e.whenLabel = j.value("whenLabel", "");
        e.mission = j.value("mission", "");
        e.success = j.value("success", false);
        e.who = j.value("who", "");
        e.key = j.value("key", "");
        e.kind = j.value("kind", "");
        e.detail = j.value("detail", "");
    }

    inline void to_json(nlohmann::json& j, const GearDelta& g) {
        j = nlohmann::json{ { "plugin", g.plugin }, { "formId", g.localId }, { "count", g.count },
            { "remove", g.removeInstead }, { "cursed", g.cursed }, { "given", g.given } };
        if (g.mutId != MutId::None) {
            j["mut"] = MutIdName(g.mutId);
        }
    }

    inline void from_json(const nlohmann::json& j, GearDelta& g) {
        g.plugin = j.value("plugin", "Skyrim.esm");
        g.localId = j.value("formId", 0u);
        g.count = j.value("count", 1);
        g.removeInstead = j.value("remove", false);
        g.cursed = j.value("cursed", false);
        g.given = j.value("given", true);  // older saves handed it over without a note
        g.mutId = MutIdFromName(j.value("mut", ""));
    }

    inline const char* TalkKindName(TalkKind k) {
        switch (k) {
        case TalkKind::Marriage: return "marriage";
        case TalkKind::Generic: return "generic";
        case TalkKind::Hemomancy: return "hemomancy";
        case TalkKind::Beastblood: return "beastblood";
        default: return "mut";
        }
    }

    inline TalkKind TalkKindFromName(std::string_view name) {
        if (name == "marriage") return TalkKind::Marriage;
        if (name == "generic") return TalkKind::Generic;
        if (name == "hemomancy") return TalkKind::Hemomancy;
        if (name == "beastblood") return TalkKind::Beastblood;
        return TalkKind::Mutation;
    }

    inline void to_json(nlohmann::json& j, const PendingTalk& t) {
        j = nlohmann::json{ { "kind", TalkKindName(t.kind) },
            { "mut", t.kind == TalkKind::Mutation ? MutIdName(t.mutId) : "" }, { "variant", t.variant } };
    }

    inline void from_json(const nlohmann::json& j, PendingTalk& t) {
        t.kind = TalkKindFromName(j.value("kind", "mut"));
        t.mutId = MutIdFromName(j.value("mut", ""));
        const int raw = j.value("variant", 0);
        // Hemomancy / Beastblood store unlocked rank in variant; other kinds only use 0|1 dialogue picks.
        if (t.kind == TalkKind::Hemomancy || t.kind == TalkKind::Beastblood) {
            t.variant = static_cast<std::uint8_t>(std::clamp(raw, 0, 255));
        } else {
            t.variant = static_cast<std::uint8_t>(raw & 1);
        }
        // Malformed mut rows become Generic — never Marriage (that misread as a wedding).
        if (t.kind == TalkKind::Mutation && t.mutId == MutId::None) {
            t.kind = TalkKind::Generic;
        }
    }

    inline void to_json(nlohmann::json& j, const OverlayAssignment& a) {
        j = nlohmann::json{ { "mut", MutIdName(a.mutId) }, { "area", OverlayAreaName(a.area) }, { "slot", a.slot },
            { "path", a.path }, { "tint", a.tint }, { "alpha", a.alpha } };
    }

    inline void from_json(const nlohmann::json& j, OverlayAssignment& a) {
        a.mutId = MutIdFromName(j.value("mut", ""));
        a.area = OverlayAreaFromName(j.value("area", "face"));
        a.slot = static_cast<std::uint8_t>(j.value("slot", 0));
        a.path = j.value("path", "");
        a.tint = j.value("tint", -1);
        a.alpha = j.value("alpha", 1.0f);
    }

    inline void to_json(nlohmann::json& j, const FollowerState& s) {
        nlohmann::json muts = nlohmann::json::array();
        for (auto m : s.muts) {
            muts.push_back(MutIdName(m));
        }
        nlohmann::json stacks = nlohmann::json::array();
        for (auto m : s.pendingOverlayStacks) {
            stacks.push_back(MutIdName(m));
        }
        nlohmann::json applied = nlohmann::json::array();
        for (auto m : s.statsApplied) {
            applied.push_back(MutIdName(m));
        }
        j = nlohmann::json{ { "key", s.key }, { "muts", muts }, { "statsApplied", applied }, { "gear", s.gear }, { "pendingTalks", s.pendingTalks },
            { "overlays", s.overlays }, { "pendingOverlayStacks", stacks }, { "hairOriginal", s.hairOriginal },
            { "hairChosen", s.hairChosen }, { "hairColorOriginal", s.hairColorOriginal },
            { "hairTintRgb", s.hairTintRgb }, { "eyesOriginal", s.eyesOriginal }, { "eyesChosen", s.eyesChosen },
            { "headRebuilt", s.headRebuilt },
            { "bodyIntensity", s.bodyIntensity }, { "vampHemomancyRank", s.vampHemomancyRank },
            { "wereBeastbloodRank", s.wereBeastbloodRank }, { "raceOriginal", s.raceOriginal },
            { "wereTransformed", s.wereTransformed }, { "wereBeastUntilDays", s.wereBeastUntilDays },
            { "wereBeastCombatLinked", s.wereBeastCombatLinked }, { "wereLastLunarDay", s.wereLastLunarDay },
            { "wereSpeedApplied", s.wereSpeedApplied }, { "needsApply", s.needsApply }, { "curseTold", s.curseTold },
            { "attractMen", s.attractionToMen }, { "attractWomen", s.attractionToWomen },
            { "withdrawalUntil", s.withdrawalUntilDays }, { "highUntil", s.highUntilDays },
            { "drunkApplied", s.drunkApplied }, { "sweatApplied", s.sweatApplied } };
    }

    inline void from_json(const nlohmann::json& j, FollowerState& s) {
        s.key = j.value("key", "");
        s.muts.clear();
        if (j.contains("muts")) {
            for (const auto& m : j["muts"]) {
                if (m.is_string()) {
                    auto id = MutIdFromName(m.get<std::string>());
                    if (id != MutId::None) {
                        s.muts.push_back(id);
                    }
                }
            }
        }
        s.statsApplied.clear();
        if (j.contains("statsApplied")) {
            for (const auto& m : j["statsApplied"]) {
                const auto id = m.is_string() ? MutIdFromName(m.get<std::string>()) : MutId::None;
                if (s.Has(id)) {
                    s.statsApplied.push_back(id);
                }
            }
        } else {
            // Older saves applied every held one at least once, and didn't count.
            s.TakeUnappliedStats();
        }
        s.gear.clear();
        if (j.contains("gear")) {
            for (const auto& g : j["gear"]) {
                GearDelta d;
                from_json(g, d);
                s.gear.push_back(d);
            }
        }
        s.pendingTalks.clear();
        if (j.contains("pendingTalks")) {
            for (const auto& t : j["pendingTalks"]) {
                PendingTalk pt;
                from_json(t, pt);
                s.pendingTalks.push_back(pt);
            }
        } else if (j.contains("pendingHints")) {
            // Legacy pendingHints migrated in SanitizePendingTalks (Catalog) — do not map to marriage here.
            for (const auto& h : j["pendingHints"]) {
                if (h.is_string() && !h.get<std::string>().empty()) {
                    s.pendingTalks.push_back(PendingTalk{ TalkKind::Generic, MutId::None, 0 });
                    break;
                }
            }
        }
        s.overlays.clear();
        if (j.contains("overlays")) {
            for (const auto& o : j["overlays"]) {
                OverlayAssignment a;
                from_json(o, a);
                if (a.mutId != MutId::None && !a.path.empty()) {
                    s.overlays.push_back(std::move(a));
                }
            }
        }
        s.pendingOverlayStacks.clear();
        if (j.contains("pendingOverlayStacks")) {
            for (const auto& m : j["pendingOverlayStacks"]) {
                if (m.is_string()) {
                    auto id = MutIdFromName(m.get<std::string>());
                    if (id != MutId::None) {
                        s.pendingOverlayStacks.push_back(id);
                    }
                }
            }
        }
        s.hairOriginal = {};
        s.hairChosen = {};
        s.hairColorOriginal = {};
        s.eyesOriginal = {};
        s.eyesChosen = {};
        if (j.contains("hairOriginal")) {
            from_json(j["hairOriginal"], s.hairOriginal);
        }
        if (j.contains("hairChosen")) {
            from_json(j["hairChosen"], s.hairChosen);
        }
        if (j.contains("hairColorOriginal")) {
            from_json(j["hairColorOriginal"], s.hairColorOriginal);
        }
        if (j.contains("eyesOriginal")) {
            from_json(j["eyesOriginal"], s.eyesOriginal);
        }
        if (j.contains("eyesChosen")) {
            from_json(j["eyesChosen"], s.eyesChosen);
        }
        s.headRebuilt = j.value("headRebuilt", !s.hairChosen.empty());  // older saves: anyone with new hair
        s.hairTintRgb = j.value("hairTintRgb", -1);
        s.bodyIntensity = j.value("bodyIntensity", 0.0f);
        s.vampHemomancyRank = j.value("vampHemomancyRank", 0);
        if (s.vampHemomancyRank < 0) {
            s.vampHemomancyRank = 0;
        } else if (s.vampHemomancyRank > 5) {
            s.vampHemomancyRank = 5;
        }
        s.wereBeastbloodRank = j.value("wereBeastbloodRank", 0);
        if (s.wereBeastbloodRank < 0) {
            s.wereBeastbloodRank = 0;
        } else if (s.wereBeastbloodRank > 5) {
            s.wereBeastbloodRank = 5;
        }
        s.raceOriginal = {};
        if (j.contains("raceOriginal")) {
            from_json(j["raceOriginal"], s.raceOriginal);
        }
        s.wereTransformed = j.value("wereTransformed", false);
        s.wereBeastUntilDays = j.value("wereBeastUntilDays", 0.0f);
        s.wereBeastCombatLinked = j.value("wereBeastCombatLinked", false);
        s.wereLastLunarDay = j.value("wereLastLunarDay", -1);
        s.wereSpeedApplied = j.value("wereSpeedApplied", false);
        // Legacy saves had a fixed ~mid morph with no intensity field — treat as half strength.
        if (s.bodyIntensity <= 0.0f &&
            (s.Has(MutId::BodyHeavy) || s.Has(MutId::BodyGaunt) || s.Has(MutId::BodyMuscle))) {
            s.bodyIntensity = 0.5f;
        }
        s.curseTold = j.value("curseTold", false);
        s.needsApply = j.value("needsApply", false);
        s.attractionToMen = j.value("attractMen", true);
        s.attractionToWomen = j.value("attractWomen", true);
        s.withdrawalUntilDays = j.value("withdrawalUntil", 0.0f);
        s.highUntilDays = j.value("highUntil", 0.0f);
        s.drunkApplied = j.value("drunkApplied", false);
        s.sweatApplied = j.value("sweatApplied", false);
    }

    inline void to_json(nlohmann::json& j, const BondEdge& e) {
        j = nlohmann::json{ { "a", e.a }, { "b", e.b }, { "affinity", e.affinity }, { "kind", RelKindName(e.kind) },
            { "level", e.level }, { "locked", e.locked } };
    }

    inline void from_json(const nlohmann::json& j, BondEdge& e) {
        e.a = j.value("a", "");
        e.b = j.value("b", "");
        e.affinity = j.value("affinity", 0.0f);
        e.kind = RelKindFromName(j.value("kind", "None"));
        e.level = j.value("level", 0);
        e.locked = j.value("locked", false);
    }

    inline nlohmann::json LedgerToJson(const Ledger& L) {
        nlohmann::json j;
        j["followers"] = nlohmann::json::array();
        for (const auto& [_, s] : L.followers) {
            j["followers"].push_back(s);
        }
        j["bonds"] = nlohmann::json::array();
        for (const auto& [_, e] : L.bonds) {
            j["bonds"].push_back(e);
        }
        j["history"] = L.history;
        return j;
    }

    inline void LedgerFromJson(const nlohmann::json& j, Ledger& L) {
        L.clear();
        if (j.contains("followers")) {
            for (const auto& f : j["followers"]) {
                FollowerState s;
                from_json(f, s);
                if (!s.key.empty()) {
                    L.followers[s.key] = std::move(s);
                }
            }
        }
        if (j.contains("bonds")) {
            for (const auto& b : j["bonds"]) {
                BondEdge e;
                from_json(b, e);
                if (!e.a.empty() && !e.b.empty()) {
                    auto [a, c] = BondEdge::Canon(e.a, e.b);
                    e.a = a;
                    e.b = c;
                    L.bonds[e.edgeKey()] = std::move(e);
                }
            }
        }
        if (j.contains("history")) {
            for (const auto& h : j["history"]) {
                HistoryEntry e;
                from_json(h, e);
                L.history.push_back(std::move(e));
            }
        }
    }
}
