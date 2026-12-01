#include "portrait/SmpPhysics.h"

#include "Debug.h"

namespace nffa::portrait {
    namespace {
        bool SmpPresent() {
            static const bool present = GetModuleHandleA("hdtSMP64") != nullptr;
            return present;
        }

        bool g_loggedAbsent = false;
        bool g_loggedDynamicOk = false;
        bool g_loggedConsoleFallback = false;
        bool g_useConsoleOnly = false;

        bool TryDynamicHdtFullReload(RE::Actor* actor) {
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            if (!vm) {
                return false;
            }
            // Pack as TESObjectREFR* — Actor* isn't always is_return_convertible for MakeFunctionArguments.
            // full=true → skeleton.reloadMeshes() (snap/rebuild; soft=false preserved old poses).
            auto* args = RE::MakeFunctionArguments(static_cast<RE::TESObjectREFR*>(actor), true);
            RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback;
            return vm->DispatchStaticCall("DynamicHDT", "ResetPhysics", args, callback);
        }

        void ConsoleSmpReset() {
            auto* factory = RE::IFormFactory::GetConcreteFormFactoryByType<RE::Script>();
            auto* script = factory ? factory->Create() : nullptr;
            if (!script) {
                return;
            }
            script->SetCommand("smp reset");
            script->CompileAndRun(nullptr);
            delete script;
        }
    }

    void RebindPhysics(RE::Actor* actor) {
        if (!actor) {
            return;
        }
        if (!SmpPresent()) {
            if (!g_loggedAbsent) {
                g_loggedAbsent = true;
                logger::info("Portrait: hdtSMP64 not loaded; SMP rebind skipped");
            }
            return;
        }

        if (!g_useConsoleOnly && TryDynamicHdtFullReload(actor)) {
            if (!g_loggedDynamicOk) {
                g_loggedDynamicOk = true;
                logger::info("Portrait: DynamicHDT.ResetPhysics(full) queued for clone {:08X}", actor->GetFormID());
            }
            NFFA_DEBUG("Portrait: SMP full rebind clone {:08X}", actor->GetFormID());
            return;
        }

        g_useConsoleOnly = true;
        if (!g_loggedConsoleFallback) {
            g_loggedConsoleFallback = true;
            logger::info("Portrait: using console smp reset for booth rebind");
        }
        ConsoleSmpReset();
        NFFA_DEBUG("Portrait: console smp reset");
    }
}
