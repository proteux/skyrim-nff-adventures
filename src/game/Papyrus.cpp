#include "game/Papyrus.h"

#include "Debug.h"
#include "game/BoardTalk.h"
#include "game/Nff.h"
#include "game/OutfitKit.h"
#include "game/Park.h"
#include "game/Task.h"
#include "game/TutorialNotify.h"
#include "mission/Engine.h"
#include "portrait/Portrait.h"
#include "portrait/Stage.h"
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
                }
            });
        }

        bool OpenHaul(RE::StaticFunctionTag*, RE::Actor* speaker) {
            if (!speaker) {
                return false;
            }
            return mission::Engine::Get().OpenHaulForSpeaker(speaker->GetFormID()) == "ok";
        }

        bool SellHaulRemainder(RE::StaticFunctionTag*, RE::Actor* speaker) {
            if (!speaker) {
                return false;
            }
            const bool ok = mission::Engine::Get().SellHaulRemainder(speaker->GetFormID()) == "ok";
            if (ok) {
                NotifyMainQuest("OnFirstClaim");
            }
            return ok;
        }

        bool ClaimFromSpeaker(RE::StaticFunctionTag*, RE::Actor* speaker) {
            return SellHaulRemainder(nullptr, speaker);
        }

        std::int32_t GetTutorialStep(RE::StaticFunctionTag*) {
            return mission::Engine::Get().TutorialStep();
        }

        std::int32_t CountFollowersForInviteNative(RE::StaticFunctionTag*) { return CountFollowersForInvite(); }

        void SetTutorialStepNative(RE::StaticFunctionTag*, std::int32_t step) {
            RunOnGame([step] { mission::Engine::Get().SetTutorialStep(step); });
        }

        bool NffIsPresent(RE::StaticFunctionTag*) { return NffPresent(); }

        void CacheNormalChestNative(RE::StaticFunctionTag*, RE::Actor* actor, RE::TESObjectREFR* chest) {
            CacheNormalChest(actor, chest);
        }

        void CacheHomeChestNative(RE::StaticFunctionTag*, RE::Actor* actor, RE::TESObjectREFR* chest) {
            CacheHomeChest(actor, chest);
        }

        void CacheHomeMarkerNative(RE::StaticFunctionTag*, RE::Actor* actor, RE::TESObjectREFR* marker) {
            CacheHomeMarker(actor, marker);
        }

        std::vector<RE::TESForm*> WithoutLockedGearNative(
            RE::StaticFunctionTag*, RE::Actor* actor, std::vector<RE::TESForm*> forms) {
            return WithoutLockedGear(actor, forms);
        }

        std::int32_t BeginStoredRosterNative(RE::StaticFunctionTag*) { return BeginStoredRoster(); }

        void RegisterStoredFollowerNative(RE::StaticFunctionTag*, RE::Actor* actor, std::int32_t pass) {
            RegisterStoredFollower(actor, pass);
        }

        void CommitStoredRosterNative(RE::StaticFunctionTag*, std::int32_t pass) { CommitStoredRoster(pass); }

        void SyncGuildMasterTalkNative(RE::StaticFunctionTag*) {
            SyncBoardTalkToSera(mission::Engine::Get().StarterNpcId());
        }

        void TickEngine(RE::StaticFunctionTag*) {
            RunOnGame([] {
                mission::Engine::Get().Tick();
                portrait::Stage::Get().SweepOrphans();
            });
        }

        void CapturePortraitNative(RE::StaticFunctionTag*) {
            RunOnGame([] { portrait::CaptureFromPower(); });
        }

        std::int32_t GetPendingTalkCount(RE::StaticFunctionTag*) {
            return mission::Engine::Get().PendingTalkActorCount();
        }

        RE::Actor* GetPendingTalkActor(RE::StaticFunctionTag*, std::int32_t index) {
            return mission::Engine::Get().PendingTalkActorAt(index);
        }

        std::int32_t GetPendingTalkSignature(RE::StaticFunctionTag*) {
            return mission::Engine::Get().PendingTalkSignature();
        }

        void DeliverTalkReveal(RE::StaticFunctionTag*, RE::Actor* speaker) {
            if (!speaker) {
                return;
            }
            // Dialogue fragment runs on the VM thread — deliver boxes then sync immediately.
            mission::Engine::Get().DeliverTalkReveal(speaker);
        }

        bool BuyRound(RE::StaticFunctionTag*, RE::Actor* guest) { return mission::Engine::Get().BuyRound(guest); }

        std::int32_t GetRosterTrackCount(RE::StaticFunctionTag*) {
            return mission::Engine::Get().RosterTrackActorCount();
        }

        RE::Actor* GetRosterTrackActor(RE::StaticFunctionTag*, std::int32_t index) {
            return mission::Engine::Get().RosterTrackActorAt(index);
        }

        std::int32_t GetRosterTrackSignature(RE::StaticFunctionTag*) {
            return mission::Engine::Get().RosterTrackSignature();
        }
    }

    bool RegisterPapyrus(RE::BSScript::IVirtualMachine* vm) {
        if (!vm) {
            return false;
        }
        vm->RegisterFunction("OpenBoard", "NFFAdventures", OpenBoard);
        vm->RegisterFunction("CompleteTutorial", "NFFAdventures", CompleteTutorial);
        vm->RegisterFunction("OpenHaul", "NFFAdventures", OpenHaul);
        vm->RegisterFunction("SellHaulRemainder", "NFFAdventures", SellHaulRemainder);
        vm->RegisterFunction("ClaimFromSpeaker", "NFFAdventures", ClaimFromSpeaker);
        vm->RegisterFunction("NffIsPresent", "NFFAdventures", NffIsPresent);
        vm->RegisterFunction("CacheNormalChest", "NFFAdventures", CacheNormalChestNative);
        vm->RegisterFunction("WithoutLockedGear", "NFFAdventures", WithoutLockedGearNative);
        vm->RegisterFunction("CacheHomeChest", "NFFAdventures", CacheHomeChestNative);
        vm->RegisterFunction("CacheHomeMarker", "NFFAdventures", CacheHomeMarkerNative);
        vm->RegisterFunction("BeginStoredRoster", "NFFAdventures", BeginStoredRosterNative);
        vm->RegisterFunction("RegisterStoredFollower", "NFFAdventures", RegisterStoredFollowerNative);
        vm->RegisterFunction("CommitStoredRoster", "NFFAdventures", CommitStoredRosterNative);
        vm->RegisterFunction("SyncGuildMasterTalk", "NFFAdventures", SyncGuildMasterTalkNative);
        vm->RegisterFunction("TickEngine", "NFFAdventures", TickEngine);
        vm->RegisterFunction("GetTutorialStep", "NFFAdventures", GetTutorialStep);
        vm->RegisterFunction("CountFollowersForInvite", "NFFAdventures", CountFollowersForInviteNative);
        vm->RegisterFunction("SetTutorialStep", "NFFAdventures", SetTutorialStepNative);
        vm->RegisterFunction("CapturePortrait", "NFFAdventures", CapturePortraitNative);
        vm->RegisterFunction("GetPendingTalkCount", "NFFAdventures", GetPendingTalkCount);
        vm->RegisterFunction("GetPendingTalkActor", "NFFAdventures", GetPendingTalkActor);
        vm->RegisterFunction("GetPendingTalkSignature", "NFFAdventures", GetPendingTalkSignature);
        vm->RegisterFunction("DeliverTalkReveal", "NFFAdventures", DeliverTalkReveal);
        vm->RegisterFunction("BuyRound", "NFFAdventures", BuyRound);
        vm->RegisterFunction("GetRosterTrackCount", "NFFAdventures", GetRosterTrackCount);
        vm->RegisterFunction("GetRosterTrackActor", "NFFAdventures", GetRosterTrackActor);
        vm->RegisterFunction("GetRosterTrackSignature", "NFFAdventures", GetRosterTrackSignature);
        return true;
    }
}
