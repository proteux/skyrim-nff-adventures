#include "game/Vacation.h"

#include "game/Depart.h"
#include "game/Nff.h"
#include "game/Park.h"

#include <array>
#include <chrono>
#include <unordered_map>

namespace nffa::game {
    namespace {
        using Clock = std::chrono::steady_clock;

        // PluginGen local IDs. The package looks for the marker under LinkCustom02.
        constexpr const char* kEsp = "NFFAdventures.esp";
        constexpr RE::FormID kInnQuest = 0x8C1;
        constexpr RE::FormID kInnGuestFac = 0x8C2;
        constexpr RE::FormID kLinkCustom02 = 0x5D5E7;  // Skyrim.esm
        constexpr int kSlots = 12;
        constexpr auto kStrayCheck = std::chrono::seconds(30);

        std::unordered_map<std::uint32_t, Clock::time_point> g_nextStrayCheck;

        RE::TESQuest* InnQuest() {
            static RE::TESQuest* quest = [] {
                auto* data = RE::TESDataHandler::GetSingleton();
                auto* q = data ? data->LookupForm<RE::TESQuest>(kInnQuest, kEsp) : nullptr;
                if (!q) {
                    logger::warn("Leave: quest {:06X} not found in {}", kInnQuest, kEsp);
                }
                return q;
            }();
            return quest;
        }

        RE::TESObjectREFR* Marker(const mission::Inn& inn) {
            auto* marker = RE::TESForm::LookupByID<RE::TESObjectREFR>(inn.marker);
            return marker && !marker->IsDeleted() ? marker : nullptr;
        }

        // NFF's home quest is steering them instead of ours.
        bool HeadingHome(const RE::Actor* actor) {
            auto* data = RE::TESDataHandler::GetSingleton();
            const auto* home = data ? data->LookupForm<RE::TESQuest>(kNffHomeQuest, kNffEsp) : nullptr;
            const auto* pack = actor->GetCurrentPackage();
            return home && pack && pack->ownerQuest == home;
        }

        RE::BGSKeyword* InnLink() { return RE::TESForm::LookupByID<RE::BGSKeyword>(kLinkCustom02); }

        // Papyrus, because CommonLib's ForceRefTo(nullptr) doesn't clear. The slot empties a little later.
        void ClearSlot(RE::TESQuest* quest, int slot, RE::TESObjectREFR* guest) {
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            if (!vm) {
                return;
            }
            RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback;
            auto* args =
                RE::MakeFunctionArguments(static_cast<RE::TESForm*>(quest), std::int32_t{ slot }, std::move(guest));
            vm->DispatchStaticCall("nffa_DepartUtil", "ClearSlot", args, callback);
        }

        // Puts them in a slot, linked to the inn's marker. False when there is no slot left.
        bool CheckIn(RE::TESQuest* quest, RE::Actor* actor, RE::TESObjectREFR* marker) {
            if (!quest->IsRunning()) {
                quest->Start();
            }
            int free = -1;
            for (int i = 0; i < kSlots; ++i) {
                const auto guest = quest->GetAliasedRef(static_cast<std::uint32_t>(i)).get();
                if (guest && guest.get() == actor) {
                    free = i;
                    break;
                }
                if (!guest && free < 0) {
                    free = i;
                }
            }
            if (free < 0) {
                return false;
            }
            actor->extraList.SetLinkedRef(marker, InnLink());
            quest->ForceRefIntoAlias(static_cast<std::uint32_t>(free), actor);
            return true;
        }
    }

    void SetWantsRound(RE::Actor* actor, bool on) {
        static RE::TESFaction* faction = [] {
            auto* data = RE::TESDataHandler::GetSingleton();
            return data ? data->LookupForm<RE::TESFaction>(kInnGuestFac, kEsp) : nullptr;
        }();
        if (!actor || !faction || actor->IsInFaction(faction) == on) {
            return;
        }
        if (on) {
            actor->AddToFaction(faction, 0);
        } else {
            actor->RemoveFromFaction(faction);
        }
    }

    const mission::Inn* PlayerInn() {
        auto* player = RE::PlayerCharacter::GetSingleton();
        const auto* cell = player ? player->GetParentCell() : nullptr;
        if (!cell) {
            return nullptr;
        }
        for (const auto& inn : mission::kInns) {
            const auto* marker = Marker(inn);
            if (marker && marker->GetParentCell() == cell) {
                return &inn;
            }
        }
        return nullptr;
    }

    bool SendToInn(RE::Actor* actor, const mission::Inn& inn) {
        auto* quest = InnQuest();
        auto* marker = Marker(inn);
        if (!actor || !quest || !marker || !InnLink()) {
            logger::warn("Leave: can't use {} (quest={} marker={})", inn.name, quest != nullptr, marker != nullptr);
            return false;
        }
        CancelDepart(actor->GetFormID());
        actor->GetActorRuntimeData().boolBits.reset(RE::Actor::BOOL_BITS::kPlayerTeammate);
        if (!CheckIn(quest, actor, marker)) {
            logger::info("Leave: no room left for {:08X}", actor->GetFormID());
            return false;
        }
        RelocateActor(actor, marker);
        g_nextStrayCheck[actor->GetFormID()] = Clock::now() + kStrayCheck;
        logger::info("Leave: {:08X} to {}", actor->GetFormID(), inn.name);
        return true;
    }

    void SyncInnGuests(const std::vector<InnGuest>& guests) {
        auto* quest = InnQuest();
        auto* ui = RE::UI::GetSingleton();
        if (!quest || (guests.empty() && !quest->IsRunning()) || (ui && ui->GameIsPaused())) {
            return;
        }
        std::unordered_map<std::uint32_t, const mission::Inn*> wanted;
        for (const auto& g : guests) {
            wanted[g.actorId] = g.inn;
            SetWantsRound(ActorByFormId(g.actorId), g.wantsRound);
        }
        std::unordered_map<std::uint32_t, int> slotOf;
        for (int i = 0; i < kSlots; ++i) {
            const auto guest = quest->GetAliasedRef(static_cast<std::uint32_t>(i)).get();
            if (!guest) {
                continue;
            }
            const auto id = guest->GetFormID();
            if (wanted.contains(id) && slotOf.emplace(id, i).second) {
                continue;
            }
            if (auto* actor = guest->As<RE::Actor>(); actor && !wanted.contains(id)) {
                actor->extraList.SetLinkedRef(nullptr, InnLink());
                SetWantsRound(actor, false);
                logger::info("Leave: {:08X} checks out", id);
            }
            ClearSlot(quest, i, guest.get());
        }
        std::erase_if(g_nextStrayCheck, [&](const auto& row) { return !wanted.contains(row.first); });

        const auto now = Clock::now();
        for (const auto& [id, inn] : wanted) {
            auto* actor = ActorByFormId(id);
            auto* marker = inn ? Marker(*inn) : nullptr;
            if (!actor || !marker || actor->IsDead()) {
                continue;
            }
            // Neither the slot nor the link is certain to come back from a save.
            if (!slotOf.contains(id) || actor->GetLinkedRef(InnLink()) != marker) {
                if (CheckIn(quest, actor, marker)) {
                    actor->EvaluatePackage(false, false);
                }
            }
            auto& next = g_nextStrayCheck[id];
            if (now < next) {
                continue;
            }
            next = now + kStrayCheck;
            // A save can keep the quest order from when NFF's home quest ranked above ours. Emptying the slot
            // makes the next tick fill it again.
            if (const auto slot = slotOf.find(id); slot != slotOf.end() && HeadingHome(actor)) {
                logger::info("Leave: NFF is sending {:08X} home, checking them in again", id);
                ClearSlot(quest, slot->second, actor);
            }
            const auto* player = RE::PlayerCharacter::GetSingleton();
            const auto* cell = actor->GetParentCell();
            const auto* innCell = marker->GetParentCell();
            if (cell && innCell && cell != innCell && !actor->Is3DLoaded() && player &&
                player->GetParentCell() != innCell) {
                logger::info("Leave: {:08X} wandered off to {:08X}, back to {}", id, cell->GetFormID(), inn->name);
                RelocateActor(actor, marker);
            }
        }
    }
}
