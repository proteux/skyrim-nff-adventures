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

    std::vector<RE::Actor*> EnumerateStoredFollowers() {
        std::vector<RE::Actor*> out;
        auto* fac = StoredFaction();
        if (!fac) {
            return out;
        }
        if (auto* processes = RE::ProcessLists::GetSingleton()) {
            auto consider = [&](RE::ActorHandle& handle) {
                auto actor = handle.get();
                if (actor && IsNffFollower(actor.get())) {
                    out.push_back(actor.get());
                }
            };
            for (auto& handle : processes->highActorHandles) {
                consider(handle);
            }
            for (auto& handle : processes->middleHighActorHandles) {
                consider(handle);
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
