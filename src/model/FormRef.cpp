#include "model/FormRef.h"

namespace nffa::model {
    FormRef RefOf(RE::TESForm* form) {
        FormRef r;
        if (!form) {
            return r;
        }
        // Not GetFile(0): for a placed actor that other plugins edit it can name one of those plugins,
        // and the ref then never resolves again.
        const auto parts = SplitFormId(form->GetFormID());
        auto* data = RE::TESDataHandler::GetSingleton();
        if (parts.created || !data) {
            return r;
        }
        const auto* file = parts.light ? data->LookupLoadedLightModByIndex(static_cast<std::uint16_t>(parts.index))
                                       : data->LookupLoadedModByIndex(static_cast<std::uint8_t>(parts.index));
        if (file) {
            r.plugin = file->GetFilename();
            r.localId = parts.localId;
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
