#include "portrait/SmpPhysics.h"

#include "Debug.h"
#include "game/ScriptCheck.h"

namespace nffa::portrait {
    namespace {
        bool SmpPresent() {
            static const bool present = GetModuleHandleA("hdtSMP64") != nullptr;
            return present;
        }

        bool g_loggedAbsent = false;
        bool g_loggedNoReset = false;
        bool g_loggedDynamicOk = false;
        bool g_loggedConsoleFallback = false;
        bool g_useConsoleOnly = false;

        bool TryDynamicHdtReload(RE::Actor* actor, bool full) {
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            if (!vm) {
                return false;
            }
            // HDT-SMP before 3.0.0 has the DynamicHDT script without ResetPhysics.
            if (!game::HasGlobalFunction("DynamicHDT", "ResetPhysics")) {
                if (!g_loggedNoReset) {
                    g_loggedNoReset = true;
                    logger::warn("Portrait: DynamicHDT.ResetPhysics not found; update HDT-SMP to 3.0.0 or later, or "
                                 "check for a mod overwriting DynamicHDT.pex");
                }
                return false;
            }
            // Pack as TESObjectREFR* — Actor* isn't always is_return_convertible for MakeFunctionArguments.
            // full=true → skeleton.reloadMeshes() (wipes pose). soft=false preserves bones.
            // Literals only — MakeFunctionArguments deduces bool& from a named bool.
            auto* args = full ? RE::MakeFunctionArguments(static_cast<RE::TESObjectREFR*>(actor), true)
                              : RE::MakeFunctionArguments(static_cast<RE::TESObjectREFR*>(actor), false);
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

    void RebindPhysics(RE::Actor* actor, bool full) {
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

        if (!g_useConsoleOnly && TryDynamicHdtReload(actor, full)) {
            if (!g_loggedDynamicOk) {
                g_loggedDynamicOk = true;
                logger::info("Portrait: DynamicHDT.ResetPhysics({}) queued for clone {:08X}", full ? "full" : "soft",
                    actor->GetFormID());
            }
            NFFA_DEBUG("Portrait: SMP {} rebind clone {:08X}", full ? "full" : "soft", actor->GetFormID());
            return;
        }

        // Console smp reset is always a full rebuild — avoid it after a posed freeze.
        if (!full) {
            NFFA_DEBUG("Portrait: skip console smp reset (soft rebind, DynamicHDT unavailable)");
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
