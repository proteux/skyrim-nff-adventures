#include "game/Nff.h"

#include "Debug.h"
#include "game/RosterPasses.h"

#include <chrono>

namespace nffa::game {
    namespace {
        std::mutex g_chestMx;
        std::unordered_map<std::uint32_t, RE::TESObjectREFR*> g_chests;
        std::unordered_map<std::uint32_t, RE::TESObjectREFR*> g_homes;
        std::unordered_map<std::uint32_t, RE::TESObjectREFR*> g_homeMarkers;
        std::mutex g_rosterMx;
        std::vector<std::uint32_t> g_roster;
        // Seconds since 1970, so ids differ between sessions.
        RosterPasses g_passes{ static_cast<std::int32_t>(
            std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch())
                .count() &
            0x7FFFFFFF) };

        RE::TESFaction* LookupNffFaction(RE::FormID localId) {
            auto* data = RE::TESDataHandler::GetSingleton();
            return data ? data->LookupForm<RE::TESFaction>(localId, kNffEsp) : nullptr;
        }

        bool InRosterUnlocked(std::uint32_t id) {
            return std::find(g_roster.begin(), g_roster.end(), id) != g_roster.end();
        }
    }

    bool NffPresent() {
        auto* data = RE::TESDataHandler::GetSingleton();
        return data && data->LookupModByName(kNffEsp) != nullptr;
    }

    RE::TESQuest* NffSetsQuest() {
        auto* data = RE::TESDataHandler::GetSingleton();
        return data ? data->LookupForm<RE::TESQuest>(kNffQuest, kNffEsp) : nullptr;
    }

    RE::TESFaction* StoredFaction() {
        auto* data = RE::TESDataHandler::GetSingleton();
        return data ? data->LookupForm<RE::TESFaction>(kNffStoredFac, kNffEsp) : nullptr;
    }

    bool IsNffFollower(RE::Actor* actor) {
        if (!actor || !NffPresent() || actor->IsPlayerRef()) {
            return false;
        }
        // Outfit sets (storedFac) are only one NFF list. Party / home / import also count —
        // NFF's own UI shows those even when no outfit has been created yet.
        for (const RE::FormID id : { kNffStoredFac, kNffFollowerFac, kNffHomeFac, kNffImportFac }) {
            if (auto* fac = LookupNffFaction(id); fac && actor->IsInFaction(fac)) {
                return true;
            }
        }
        std::lock_guard lock(g_rosterMx);
        return InRosterUnlocked(actor->GetFormID());
    }

    int FollowerSlot(RE::Actor* actor) {
        auto* fac = StoredFaction();
        if (!actor || !fac || !actor->IsInFaction(fac)) {
            return -1;
        }
        return actor->GetFactionRank(fac, false);
    }

    void CacheNormalChest(RE::Actor* actor, RE::TESObjectREFR* chest) {
        if (!actor) {
            return;
        }
        std::lock_guard lock(g_chestMx);
        if (chest) {
            g_chests[actor->GetFormID()] = chest;
        } else {
            g_chests.erase(actor->GetFormID());
        }
    }

    RE::TESObjectREFR* NormalOutfitChest(RE::Actor* actor) {
        if (!actor) {
            return nullptr;
        }
        std::lock_guard lock(g_chestMx);
        if (auto it = g_chests.find(actor->GetFormID()); it != g_chests.end()) {
            return it->second;
        }
        return nullptr;
    }

    void CacheHomeChest(RE::Actor* actor, RE::TESObjectREFR* chest) {
        if (!actor) {
            return;
        }
        std::lock_guard lock(g_chestMx);
        if (chest) {
            g_homes[actor->GetFormID()] = chest;
        } else {
            g_homes.erase(actor->GetFormID());
        }
    }

    RE::TESObjectREFR* HomeChest(RE::Actor* actor) {
        if (!actor) {
            return nullptr;
        }
        std::lock_guard lock(g_chestMx);
        if (auto it = g_homes.find(actor->GetFormID()); it != g_homes.end()) {
            return it->second;
        }
        return nullptr;
    }

    void CacheHomeMarker(RE::Actor* actor, RE::TESObjectREFR* marker) {
        if (!actor) {
            return;
        }
        std::lock_guard lock(g_chestMx);
        if (marker) {
            g_homeMarkers[actor->GetFormID()] = marker;
        } else {
            g_homeMarkers.erase(actor->GetFormID());
        }
    }

    RE::TESObjectREFR* HomeMarker(RE::Actor* actor) {
        if (!actor) {
            return nullptr;
        }
        std::lock_guard lock(g_chestMx);
        if (auto it = g_homeMarkers.find(actor->GetFormID()); it != g_homeMarkers.end()) {
            return it->second;
        }
        return nullptr;
    }

    std::int32_t BeginStoredRoster() {
        std::lock_guard lock(g_rosterMx);
        return g_passes.Begin();
    }

    void CommitStoredRoster(std::int32_t pass) {
        std::lock_guard lock(g_rosterMx);
        if (auto ids = g_passes.Commit(pass)) {
            g_roster = std::move(*ids);
        }
    }

    void RegisterStoredFollower(RE::Actor* actor, std::int32_t pass) {
        // Papyrus feeds party aliases / homeActors / outfitActors — trust that source.
        // Do not require storedFac: that faction is only set when an NFF outfit exists.
        if (!actor || !NffPresent() || actor->IsPlayerRef() || actor->IsDead()) {
            return;
        }
        const auto id = actor->GetFormID();
        std::lock_guard lock(g_rosterMx);
        g_passes.Add(pass, id);
    }

    std::vector<RE::Actor*> EnumerateStoredFollowers() {
        std::vector<std::uint32_t> ids;
        {
            std::lock_guard lock(g_rosterMx);
            ids = g_roster;
        }
        std::vector<RE::Actor*> out;
        out.reserve(ids.size());
        for (auto id : ids) {
            auto* actor = ActorByFormId(id);
            if (actor && !actor->IsDead() && !actor->IsPlayerRef()) {
                out.push_back(actor);
            }
        }
        return out;
    }

    int CountFollowersForInvite() {
        constexpr RE::FormID kSeraRef = 0x821;
        auto* data = RE::TESDataHandler::GetSingleton();
        const auto seraId = data ? data->LookupFormID(kSeraRef, "NFFAdventures.esp") : 0;
        const auto followers = EnumerateStoredFollowers();
        return static_cast<int>(std::ranges::count_if(
            followers, [seraId](RE::Actor* actor) { return actor->GetFormID() != seraId; }));
    }

    bool IsInPlayerParty(RE::Actor* actor) {
        return actor && actor->IsPlayerTeammate();
    }

    bool IsOnLotdDig(RE::Actor*) {
        // LotD dig faction FormIDs are not verified — leave soft-dep stub returning false.
        return false;
    }

    RE::Actor* ActorByFormId(std::uint32_t id) {
        auto* form = RE::TESForm::LookupByID(id);
        return form ? form->As<RE::Actor>() : nullptr;
    }

}
