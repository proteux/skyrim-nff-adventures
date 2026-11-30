#include "game/Papyrus.h"

#include "Debug.h"
#include "game/Nff.h"
#include "game/Park.h"
#include "game/Task.h"
#include "game/TutorialNotify.h"
#include "mission/Engine.h"
#include "portrait/Portrait.h"
#include "ui/Board.h"

namespace nffa::game {
    namespace {
        void OpenBoard(RE::StaticFunctionTag*) {
            RunOnGame([] { ui::OpenBoard(); });
        }

        void CompleteTutorial(RE::StaticFunctionTag*, RE::Actor* starter) {
            const std::uint32_t starterId = starter ? starter->GetFormID() : 0;
            RunOnGame([starterId] {
                auto& eng = mission::Engine::Get();
                eng.SetTutorialDone(true);
                if (eng.TutorialStep() < 10) {
                    eng.SetTutorialStep(10);
                }
                if (starterId) {
                    eng.SetStarterNpcId(starterId);
                    eng.SetGuildMasterId(starterId);
                }
            });
        }

        // Synchronous: Papyrus needs the result. Engine::ClaimForSpeaker takes its own mutex.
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
            RunOnGame([step] { mission::Engine::Get().SetTutorialStep(step); });
        }

        bool NffIsPresent(RE::StaticFunctionTag*) { return NffPresent(); }

        void CacheNormalChestNative(RE::StaticFunctionTag*, RE::Actor* actor, RE::TESObjectREFR* chest) {
            CacheNormalChest(actor, chest);
        }

        void BeginStoredRosterNative(RE::StaticFunctionTag*) { BeginStoredRoster(); }

        void RegisterStoredFollowerNative(RE::StaticFunctionTag*, RE::Actor* actor) {
            RegisterStoredFollower(actor);
        }

        void TickEngine(RE::StaticFunctionTag*) {
            RunOnGame([] { mission::Engine::Get().Tick(); });
        }

        void CapturePortraitNative(RE::StaticFunctionTag*) {
            RunOnGame([] { portrait::CaptureFromPower(); });
        }
    }

    bool RegisterPapyrus(RE::BSScript::IVirtualMachine* vm) {
        if (!vm) {
            return false;
        }
        vm->RegisterFunction("OpenBoard", "NFFAdventures", OpenBoard);
        vm->RegisterFunction("CompleteTutorial", "NFFAdventures", CompleteTutorial);
        vm->RegisterFunction("ClaimFromSpeaker", "NFFAdventures", ClaimFromSpeaker);
        vm->RegisterFunction("NffIsPresent", "NFFAdventures", NffIsPresent);
        vm->RegisterFunction("CacheNormalChest", "NFFAdventures", CacheNormalChestNative);
        vm->RegisterFunction("BeginStoredRoster", "NFFAdventures", BeginStoredRosterNative);
        vm->RegisterFunction("RegisterStoredFollower", "NFFAdventures", RegisterStoredFollowerNative);
        vm->RegisterFunction("TickEngine", "NFFAdventures", TickEngine);
        vm->RegisterFunction("GetTutorialStep", "NFFAdventures", GetTutorialStep);
        vm->RegisterFunction("SetTutorialStep", "NFFAdventures", SetTutorialStepNative);
        vm->RegisterFunction("CapturePortrait", "NFFAdventures", CapturePortraitNative);
        return true;
    }
}
