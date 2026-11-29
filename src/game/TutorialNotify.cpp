#include "game/TutorialNotify.h"

#include "Debug.h"

namespace nffa::game {
    namespace {
        constexpr RE::FormID kMainQuest = 0x801;
        constexpr const char* kEsp = "NFFAdventures.esp";
        constexpr const char* kScript = "nffa_MainQuest";
    }

    void NotifyMainQuest(const char* functionName) {
        if (!functionName || !functionName[0]) {
            return;
        }
        auto* data = RE::TESDataHandler::GetSingleton();
        auto* quest = data ? data->LookupForm<RE::TESQuest>(kMainQuest, kEsp) : nullptr;
        auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
        if (!quest || !vm) {
            return;
        }

        // Dispatch on the Papyrus/task thread so we don't call VM mid-frame from UI/activate.
        SKSE::GetTaskInterface()->AddTask([quest, fn = std::string(functionName)]() {
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            if (!vm) {
                return;
            }
            auto handle = vm->GetObjectHandlePolicy()->GetHandleForObject(quest->GetFormType(), quest);
            if (!handle || handle == static_cast<RE::VMHandle>(0)) {
                logger::warn("TutorialNotify: no handle for main quest ({})", fn);
                return;
            }
            RE::BSTSmartPointer<RE::BSScript::Object> object;
            if (!vm->FindBoundObject(handle, kScript, object) || !object) {
                logger::warn("TutorialNotify: script {} not bound ({})", kScript, fn);
                return;
            }
            auto args = RE::MakeFunctionArguments();
            auto callback = RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor>();
            if (!vm->DispatchMethodCall(object, fn.c_str(), args, callback)) {
                logger::warn("TutorialNotify: DispatchMethodCall failed for {}", fn);
            }
        });
    }
}
