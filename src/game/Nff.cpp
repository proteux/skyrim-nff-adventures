#include "game/Nff.h"

#include "Debug.h"

namespace nffa::game {
    namespace {
        constexpr const char* kLotdEsp = "LegacyoftheDragonborn.esm";
        // Soft LotD dig busy markers (explorer dig assignment factions / keywords when present).
        constexpr RE::FormID kLotdDigFactionCandidates[] = {
            0xAD3801,  // placeholder — LookupForm fails soft
        };

        std::mutex g_chestMx;
        std::unordered_map<std::uint32_t, RE::TESObjectREFR*> g_chests;
        std::mutex g_rosterMx;
        std::vector<std::uint32_t> g_roster;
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
        auto* fac = StoredFaction();
        return fac && actor->IsInFaction(fac);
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

    void BeginStoredRoster() {
        std::lock_guard lock(g_rosterMx);
        g_roster.clear();
    }

    void RegisterStoredFollower(RE::Actor* actor) {
        if (!actor || !IsNffFollower(actor) || actor->IsDead()) {
            return;
        }
        const auto id = actor->GetFormID();
        std::lock_guard lock(g_rosterMx);
        if (std::find(g_roster.begin(), g_roster.end(), id) == g_roster.end()) {
            g_roster.push_back(id);
        }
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
            if (actor && IsNffFollower(actor) && !actor->IsDead()) {
                out.push_back(actor);
            }
        }
        return out;
    }

    bool IsInPlayerParty(RE::Actor* actor) {
        return actor && actor->IsPlayerTeammate();
    }

    bool IsOnLotdDig(RE::Actor* actor) {
        if (!actor) {
            return false;
        }
        auto* data = RE::TESDataHandler::GetSingleton();
        if (!data || !data->LookupModByName(kLotdEsp)) {
            return false;
        }
        for (auto local : kLotdDigFactionCandidates) {
            if (auto* fac = data->LookupForm<RE::TESFaction>(local, kLotdEsp)) {
                if (actor->IsInFaction(fac)) {
                    return true;
                }
            }
        }
        // Soft keyword scan: editor IDs containing DigExplorer are unavailable without PO3;
        // leave false unless faction matched.
        return false;
    }

    RE::Actor* ActorByFormId(std::uint32_t id) {
        auto* form = RE::TESForm::LookupByID(id);
        return form ? form->As<RE::Actor>() : nullptr;
    }

    bool IsStillValidGuildMaster(std::uint32_t formId) {
        if (formId == 0) {
            return false;
        }
        auto* actor = ActorByFormId(formId);
        if (!actor || actor->IsDead()) {
            return false;
        }
        // Starter contact (non-NFF) is always valid while alive.
        if (!NffPresent()) {
            return true;
        }
        // Reassigned GM must remain an NFF stored follower; starter NPC is not in storedFac.
        if (IsNffFollower(actor)) {
            return true;
        }
        // Allow non-NFF starter (placed guild contact) as valid GM.
        return !actor->IsPlayerRef();
    }
}
