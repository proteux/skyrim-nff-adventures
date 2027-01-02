#include "model/FormRef.h"

#include <unordered_map>

namespace nffa::model {
    namespace {
        // CommonLib searches the plugin list on every call, and the engine's tick asks for the same few plugins
        // hundreds of times. Load order is fixed while the game runs. Per thread, so it needs no lock.
        const RE::TESFile* FileAt(RE::TESDataHandler* data, const FormIdParts& parts) {
            thread_local std::unordered_map<std::uint32_t, const RE::TESFile*> known;
            const auto slot = parts.index | (parts.light ? 0x10000u : 0u);
            if (const auto it = known.find(slot); it != known.end()) {
                return it->second;
            }
            const auto* file = parts.light ? data->LookupLoadedLightModByIndex(static_cast<std::uint16_t>(parts.index))
                                           : data->LookupLoadedModByIndex(static_cast<std::uint8_t>(parts.index));
            if (file) {
                known.emplace(slot, file);
            }
            return file;
        }
    }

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
        if (const auto* file = FileAt(data, parts)) {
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
