#pragma once

#include "model/FormRef.h"
#include "mutation/Ids.h"
#include "mutation/OverlayCatalog.h"

#include <algorithm>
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
    };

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
        std::uint8_t variant = 0;   // mut: which reveal line; marriage: 0|1; hemomancy/beastblood: unlocked rank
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

    // Game-days deadlines of one held mutation; 0 = none.
    struct MutClock {
        MutId id = MutId::None;
        float endsAt = 0.0f;
        float becomesAt = 0.0f;
    };

    struct FollowerState {
        std::string key;  // FormRef::key()
        std::vector<MutId> muts;
        std::vector<GearDelta> gear;
        std::vector<PendingTalk> pendingTalks;  // cleared after reveal dialogue
        std::vector<OverlayAssignment> overlays;
        // Each entry = paint one more unused overlay candidate for that mut on next apply.
        std::vector<MutId> pendingOverlayStacks;
        model::FormRef hairOriginal;  // HeadPart before HairShift
        model::FormRef hairChosen;    // HeadPart style assigned for HairShift
        model::FormRef hairColorOriginal;  // ColorForm before our tint (empty = was none)
        std::int32_t hairTintRgb = -1;     // currently applied 0x00RRGGBB; -1 = none
        model::FormRef eyesOriginal;  // HeadPart before catalog eyes swap
        model::FormRef eyesChosen;    // Soft-picked eye HeadPart for active eyes mut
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
        std::vector<MutId> freshMuts;      // gained, one-time gifts not handed over yet
        std::vector<MutClock> clocks;
        // What we have put on the actor. Each apply changes only the difference (Lifecycle.h), so it can be
        // taken off again, also after the pack that asked for it is gone.
        std::vector<std::pair<std::string, float>> statsApplied;
        std::vector<model::FormRef> spellsApplied;
        std::vector<std::string> morphsApplied;
        bool opacityApplied = false;
        bool legacyApplied = false;  // read from a save without these records; not saved

        bool Has(MutId id) const {
            return std::find(muts.begin(), muts.end(), id) != muts.end();
        }

        bool Add(MutId id) {
            if (id == MutId::None || Has(id)) {
                return false;
            }
            muts.push_back(id);
            freshMuts.push_back(id);
            needsApply = true;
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
                freshMuts.push_back(id);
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
    };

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
            { "remove", g.removeInstead }, { "cursed", g.cursed } };
    }

    inline void from_json(const nlohmann::json& j, GearDelta& g) {
        g.plugin = j.value("plugin", "Skyrim.esm");
        g.localId = j.value("formId", 0u);
        g.count = j.value("count", 1);
        g.removeInstead = j.value("remove", false);
        g.cursed = j.value("cursed", false);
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
        t.mutId = MutIdFromSave(j.value("mut", ""));
        const int raw = j.value("variant", 0);
        // Marriage and generic talks only have two lines.
        if (t.kind != TalkKind::Marriage && t.kind != TalkKind::Generic) {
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
        a.mutId = MutIdFromSave(j.value("mut", ""));
        a.area = OverlayAreaFromName(j.value("area", "face"));
        a.slot = static_cast<std::uint8_t>(j.value("slot", 0));
        a.path = j.value("path", "");
        a.tint = j.value("tint", -1);
        a.alpha = j.value("alpha", 1.0f);
    }

    inline void to_json(nlohmann::json& j, const MutClock& c) {
        j = nlohmann::json{ { "mut", MutIdName(c.id) }, { "ends", c.endsAt }, { "becomes", c.becomesAt } };
    }

    inline void from_json(const nlohmann::json& j, MutClock& c) {
        c.id = MutIdFromSave(j.value("mut", ""));
        c.endsAt = j.value("ends", 0.0f);
        c.becomesAt = j.value("becomes", 0.0f);
    }

    inline nlohmann::json MutIdsToJson(const std::vector<MutId>& ids) {
        auto out = nlohmann::json::array();
        for (auto id : ids) {
            out.push_back(MutIdName(id));
        }
        return out;
    }

    inline std::vector<MutId> MutIdsFromJson(const nlohmann::json& j, const char* key) {
        std::vector<MutId> out;
        if (const auto it = j.find(key); it != j.end() && it->is_array()) {
            for (const auto& m : *it) {
                if (const auto id = m.is_string() ? MutIdFromSave(m.get<std::string>()) : MutId::None; id != MutId::None) {
                    out.push_back(id);
                }
            }
        }
        return out;
    }

    inline void to_json(nlohmann::json& j, const FollowerState& s) {
        auto stats = nlohmann::json::object();
        for (const auto& [name, amount] : s.statsApplied) {
            stats[name] = amount;
        }
        j = nlohmann::json{ { "key", s.key }, { "muts", MutIdsToJson(s.muts) }, { "gear", s.gear }, { "pendingTalks", s.pendingTalks },
            { "overlays", s.overlays }, { "pendingOverlayStacks", MutIdsToJson(s.pendingOverlayStacks) }, { "hairOriginal", s.hairOriginal },
            { "hairChosen", s.hairChosen }, { "hairColorOriginal", s.hairColorOriginal },
            { "hairTintRgb", s.hairTintRgb }, { "eyesOriginal", s.eyesOriginal }, { "eyesChosen", s.eyesChosen },
            { "bodyIntensity", s.bodyIntensity }, { "vampHemomancyRank", s.vampHemomancyRank },
            { "wereBeastbloodRank", s.wereBeastbloodRank }, { "raceOriginal", s.raceOriginal },
            { "wereTransformed", s.wereTransformed }, { "wereBeastUntilDays", s.wereBeastUntilDays },
            { "wereBeastCombatLinked", s.wereBeastCombatLinked }, { "wereLastLunarDay", s.wereLastLunarDay },
            { "wereSpeedApplied", s.wereSpeedApplied }, { "needsApply", s.needsApply },
            { "attractMen", s.attractionToMen }, { "attractWomen", s.attractionToWomen },
            { "withdrawalUntil", s.withdrawalUntilDays }, { "highUntil", s.highUntilDays },
            { "drunkApplied", s.drunkApplied }, { "sweatApplied", s.sweatApplied },
            { "freshMuts", MutIdsToJson(s.freshMuts) }, { "clocks", s.clocks }, { "statsApplied", stats },
            { "spellsApplied", s.spellsApplied }, { "morphsApplied", s.morphsApplied },
            { "opacityApplied", s.opacityApplied } };
    }

    inline void from_json(const nlohmann::json& j, FollowerState& s) {
        s.key = j.value("key", "");
        s.muts = MutIdsFromJson(j, "muts");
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
        s.pendingOverlayStacks = MutIdsFromJson(j, "pendingOverlayStacks");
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
        s.needsApply = j.value("needsApply", false);
        s.attractionToMen = j.value("attractMen", true);
        s.attractionToWomen = j.value("attractWomen", true);
        s.withdrawalUntilDays = j.value("withdrawalUntil", 0.0f);
        s.highUntilDays = j.value("highUntil", 0.0f);
        s.drunkApplied = j.value("drunkApplied", false);
        s.sweatApplied = j.value("sweatApplied", false);
        s.freshMuts = MutIdsFromJson(j, "freshMuts");
        s.clocks.clear();
        for (const auto& row : j.value("clocks", nlohmann::json::array())) {
            if (MutClock c = row.get<MutClock>(); c.id != MutId::None) {
                s.clocks.push_back(c);
            }
        }
        s.legacyApplied = !j.contains("statsApplied");
        s.statsApplied.clear();
        for (const auto& [name, amount] : j.value("statsApplied", nlohmann::json::object()).items()) {
            s.statsApplied.emplace_back(name, amount.get<float>());
        }
        s.spellsApplied.clear();
        for (const auto& row : j.value("spellsApplied", nlohmann::json::array())) {
            from_json(row, s.spellsApplied.emplace_back());
        }
        s.morphsApplied = j.value("morphsApplied", std::vector<std::string>{});
        s.opacityApplied = j.value("opacityApplied", false);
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
