#include "portrait/SmpPhysics.h"

namespace nffa::portrait {
    namespace {
        bool SmpPresent() {
            static const bool present = GetModuleHandleA("hdtSMP64") != nullptr;
            return present;
        }

        bool g_warnedMissing = false;
        bool g_disabled = false;

        // Prefer actor-scoped DynamicHDT soft reload; fall back to console "smp reset".
        bool TryDynamicHdtSoftReload(RE::Actor* actor) {
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            if (!vm) {
                return false;
            }
            // Pack as TESObjectREFR* — Actor* isn't always is_return_convertible for MakeFunctionArguments.
            auto* args = RE::MakeFunctionArguments(static_cast<RE::TESObjectREFR*>(actor), false);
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

    void SoftRebindPhysics(RE::Actor* actor) {
        if (!actor || g_disabled || !SmpPresent()) {
            return;
        }

        if (TryDynamicHdtSoftReload(actor)) {
            return;
        }

        // Older FSMP / no DynamicHDT — OBody-style global reset (heavier hitch).
        if (!g_warnedMissing) {
            g_warnedMissing = true;
            logger::info("Portrait: DynamicHDT.ResetPhysics unavailable; using console smp reset");
        }
        ConsoleSmpReset();
    }
}
