#include "model/FormRef.h"

namespace nffa::model {
    FormRef RefOf(RE::TESForm* form) {
        FormRef r;
        if (!form) {
            return r;
        }
        if (auto* file = form->GetFile(0)) {
            r.plugin = file->GetFilename();
            r.localId = form->GetLocalFormID() & 0xFFFFFFu;
        }
        return r;
    }

    FormRef RefOfRuntimeId(std::uint32_t runtimeId) { return RefOf(RE::TESForm::LookupByID(runtimeId)); }

    RE::TESForm* Resolve(const FormRef& ref) {
        if (ref.empty()) {
            return nullptr;
        }
        auto* data = RE::TESDataHandler::GetSingleton();
        return data ? data->LookupForm(ref.localId, ref.plugin) : nullptr;
    }

    std::uint32_t ResolveRuntimeId(const FormRef& ref) {
        auto* form = Resolve(ref);
        return form ? form->GetFormID() : 0;
    }
}
