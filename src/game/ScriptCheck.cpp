#include "game/ScriptCheck.h"

namespace nffa::game {
    bool HasGlobalFunction(const char* script, const char* function) {
        auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
        if (!vm) {
            return false;
        }
        RE::BSTSmartPointer<RE::BSScript::ObjectTypeInfo> type;
        if (!vm->GetScriptObjectType(RE::BSFixedString(script), type) || !type) {
            return false;
        }
        // DispatchStaticCall only finds functions on a script that linked without errors (kLinkedValid).
        // Masked because the two-bit field may read back as negative.
        constexpr auto kLinkedValid = static_cast<std::uint32_t>(RE::BSScript::ObjectTypeInfo::LinkValidState::kLinkedValid);
        if ((static_cast<std::uint32_t>(type->linkedValid) & 3U) != kLinkedValid) {
            return false;
        }
        const RE::BSFixedString name(function);
        const auto* funcs = type->GetGlobalFuncIter();
        for (std::uint32_t i = 0; funcs && i < type->GetNumGlobalFuncs(); ++i) {
            if (funcs[i].func && funcs[i].func->GetName() == name) {
                return true;
            }
        }
        return false;
    }
}
