#include "game/Papyrus.h"

#include "Debug.h"
#include "game/Nff.h"
#include "game/Park.h"
#include "game/TutorialNotify.h"
#include "mission/Engine.h"
#include "ui/Board.h"

namespace nffa::game {
    namespace {
        void OpenBoard(RE::StaticFunctionTag*) { ui::OpenBoard(); }

        void CompleteTutorial(RE::StaticFunctionTag*, RE::Actor* starter) {
            auto& eng = mission::Engine::Get();
            eng.SetTutorialDone(true);
            if (eng.TutorialStep() < 10) {
                eng.SetTutorialStep(10);
            }
            if (starter) {
                const auto id = starter->GetFormID();
                eng.SetStarterNpcId(id);
                eng.SetGuildMasterId(id);
            }
        }

        bool ClaimFromSpeaker(RE::StaticFunctionTag*, RE::Actor* speaker) {
            if (!speaker) {
                return false;
            }
            const bool ok = mission::Engine::Get().ClaimForSpeaker(speaker->GetFormID()) == "ok";
            if (ok) {
                NotifyMainQuest("OnFirstClaim");
            }
            return ok;
        }

        std::int32_t GetTutorialStep(RE::StaticFunctionTag*) {
            return mission::Engine::Get().TutorialStep();
        }

        void SetTutorialStepNative(RE::StaticFunctionTag*, std::int32_t step) {
            mission::Engine::Get().SetTutorialStep(step);
        }

        bool CanClaimFromSpeaker(RE::StaticFunctionTag*, RE::Actor* speaker) {
            if (!speaker) {
                return false;
            }
            auto& eng = mission::Engine::Get();
            const auto id = speaker->GetFormID();
            if (id == eng.GuildMasterId()) {
                for (const auto& m : eng.Active()) {
                    if (m.completed && m.success && !m.claimed) {
                        return true;
                    }
                }
            }
            return eng.HasUnclaimedLoot(id);
        }

        void SetHoldingCell(RE::StaticFunctionTag*, RE::TESObjectCELL* cell) { SetHoldingCellForm(cell); }

        void NotifyFollowerReacquired(RE::StaticFunctionTag*, RE::Actor* actor) {
            if (actor) {
                mission::Engine::Get().OnFollowerReacquired(actor->GetFormID());
            }
        }

        bool NffIsPresent(RE::StaticFunctionTag*) { return NffPresent(); }

        RE::TESObjectREFR* GetNormalChest(RE::StaticFunctionTag*, RE::Actor* actor) { return NormalOutfitChest(actor); }

        void CacheNormalChestNative(RE::StaticFunctionTag*, RE::Actor* actor, RE::TESObjectREFR* chest) {
            CacheNormalChest(actor, chest);
        }

        void BeginStoredRosterNative(RE::StaticFunctionTag*) { BeginStoredRoster(); }

        void RegisterStoredFollowerNative(RE::StaticFunctionTag*, RE::Actor* actor) {
            RegisterStoredFollower(actor);
        }

        void TickEngine(RE::StaticFunctionTag*) { mission::Engine::Get().Tick(); }
    }

    bool RegisterPapyrus(RE::BSScript::IVirtualMachine* vm) {
        if (!vm) {
            return false;
        }
        vm->RegisterFunction("OpenBoard", "NFFAdventures", OpenBoard);
        vm->RegisterFunction("CompleteTutorial", "NFFAdventures", CompleteTutorial);
        vm->RegisterFunction("ClaimFromSpeaker", "NFFAdventures", ClaimFromSpeaker);
        vm->RegisterFunction("CanClaimFromSpeaker", "NFFAdventures", CanClaimFromSpeaker);
        vm->RegisterFunction("SetHoldingCell", "NFFAdventures", SetHoldingCell);
        vm->RegisterFunction("NotifyFollowerReacquired", "NFFAdventures", NotifyFollowerReacquired);
        vm->RegisterFunction("NffIsPresent", "NFFAdventures", NffIsPresent);
        vm->RegisterFunction("GetNormalChest", "NFFAdventures", GetNormalChest);
        vm->RegisterFunction("CacheNormalChest", "NFFAdventures", CacheNormalChestNative);
        vm->RegisterFunction("BeginStoredRoster", "NFFAdventures", BeginStoredRosterNative);
        vm->RegisterFunction("RegisterStoredFollower", "NFFAdventures", RegisterStoredFollowerNative);
        vm->RegisterFunction("TickEngine", "NFFAdventures", TickEngine);
        vm->RegisterFunction("GetTutorialStep", "NFFAdventures", GetTutorialStep);
        vm->RegisterFunction("SetTutorialStep", "NFFAdventures", SetTutorialStepNative);
        return true;
    }
}
