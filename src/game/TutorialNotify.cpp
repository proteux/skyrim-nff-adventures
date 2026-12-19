#include "game/TutorialNotify.h"

#include "Debug.h"

namespace nffa::game {
    namespace {
        constexpr RE::FormID kMainQuest = 0x801;
        constexpr RE::FormID kTrackQuest = 0x834;
        constexpr RE::FormID kTalkQuest = 0x851;
        constexpr RE::FormID kRosterTrackQuest = 0x860;
        constexpr const char* kEsp = "NFFAdventures.esp";
        constexpr const char* kMainScript = "nffa_MainQuest";
        constexpr const char* kTrackScript = "nffa_TrackSera";
        constexpr const char* kTalkScript = "nffa_TalkFollowers";
        constexpr const char* kRosterTrackScript = "nffa_TrackFollowers";

        void NotifyQuest(RE::FormID questId, const char* script, const char* functionName) {
            if (!functionName || !functionName[0] || !script || !script[0]) {
                return;
            }
            auto* data = RE::TESDataHandler::GetSingleton();
            auto* quest = data ? data->LookupForm<RE::TESQuest>(questId, kEsp) : nullptr;
            if (!quest) {
                return;
            }

            // Dispatch on the Papyrus/task thread so we don't call VM mid-frame from UI/activate.
            SKSE::GetTaskInterface()->AddTask(
                [quest, scriptName = std::string(script), fn = std::string(functionName)]() {
                    auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
                    if (!vm) {
                        return;
                    }
                    auto handle = vm->GetObjectHandlePolicy()->GetHandleForObject(quest->GetFormType(), quest);
                    if (!handle || handle == static_cast<RE::VMHandle>(0)) {
                        logger::warn("QuestNotify: no handle for {} ({})", scriptName, fn);
                        return;
                    }
                    RE::BSTSmartPointer<RE::BSScript::Object> object;
                    if (!vm->FindBoundObject(handle, scriptName.c_str(), object) || !object) {
                        logger::warn("QuestNotify: script {} not bound ({})", scriptName, fn);
                        return;
                    }
                    auto args = RE::MakeFunctionArguments();
                    auto callback = RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor>();
                    if (!vm->DispatchMethodCall(object, fn.c_str(), args, callback)) {
                        logger::warn("QuestNotify: DispatchMethodCall failed for {}.{}", scriptName, fn);
                    }
                });
        }
    }

    void NotifyMainQuest(const char* functionName) {
        NotifyQuest(kMainQuest, kMainScript, functionName);
    }

    void NotifyTrackSera(const char* functionName) {
        NotifyQuest(kTrackQuest, kTrackScript, functionName);
    }

    void NotifyTalkFollowers(const char* functionName) {
        NotifyQuest(kTalkQuest, kTalkScript, functionName);
    }

    void NotifyRosterTrack(const char* functionName) {
        NotifyQuest(kRosterTrackQuest, kRosterTrackScript, functionName);
    }

    void ScheduleForceRefreshTrackers() {
        auto* tasks = SKSE::GetTaskInterface();
        if (!tasks) {
            NotifyTalkFollowers("ForceRefreshTracked");
            NotifyRosterTrack("ForceRefreshTracked");
            return;
        }
        // RelocateActor Enable runs on the next task — nest one more so pins attach
        // to the post-move ref, not the hold-cell one.
        tasks->AddTask([] {
            auto* inner = SKSE::GetTaskInterface();
            if (!inner) {
                NotifyTalkFollowers("ForceRefreshTracked");
                NotifyRosterTrack("ForceRefreshTracked");
                return;
            }
            inner->AddTask([] {
                NotifyTalkFollowers("ForceRefreshTracked");
                NotifyRosterTrack("ForceRefreshTracked");
            });
        });
    }
}
