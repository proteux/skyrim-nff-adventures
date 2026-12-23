#include "mutation/PackLoad.h"

#include "mutation/OverlayApply.h"
#include "mutation/Packs.h"
#include "portrait/Settings.h"

namespace nffa::mutation {
    namespace {
        std::atomic_bool g_authorMode{ false };

        RE::TESForm* Lookup(const model::FormRef& ref) {
            auto* data = RE::TESDataHandler::GetSingleton();
            return data ? data->LookupForm(ref.localId, ref.plugin) : nullptr;
        }

        PackEnv GameEnv() {
            return PackEnv{
                .pluginLoaded =
                    [](const std::string& name) {
                        auto* data = RE::TESDataHandler::GetSingleton();
                        return data && data->LookupModByName(name) != nullptr;
                    },
                .dllLoaded = [](const std::string& name) { return GetModuleHandleA(name.c_str()) != nullptr; },
                .textureExists = [](const std::string& path) { return OverlayTextureExists(path); },
                .formExists = [](const model::FormRef& ref) { return Lookup(ref) != nullptr; },
                .hairColor = [](const model::FormRef& ref) -> std::int32_t {
                    auto* form = Lookup(ref);
                    auto* color = form ? form->As<RE::BGSColorForm>() : nullptr;
                    return color ? (color->color.red << 16) | (color->color.green << 8) | color->color.blue : -1;
                },
            };
        }
    }

    void LoadInstalledPacks() {
        const auto plugins = portrait::GameDir() / "Data" / "SKSE" / "Plugins";
        CSimpleIniW ini;
        ini.SetUnicode();
        ini.LoadFile((plugins / "NFFAdventures.ini").c_str());
        g_authorMode = ini.GetBoolValue(L"Packs", L"AuthorMode", false);

        LoadPacks(ReadPackFolder(plugins / "NFFAdventures" / "mutations"), GameEnv());
        for (const auto& p : LoadedPacks()) {
            if (!p.error.empty()) {
                logger::warn("Mutation pack {} not loaded: {}", p.file, p.error);
                continue;
            }
            logger::info("Mutation pack {} ({} {}): {} mutations, {} off", p.file, p.id, p.version, p.mutations,
                p.offMutations.size());
            for (const auto& w : p.warnings) {
                logger::warn("Mutation pack {}: {}", p.file, w);
            }
            for (const auto& d : p.dependencies) {
                if (!d.ok) {
                    logger::info("Mutation pack {}: {} {} missing", p.file, d.required ? "required" : "optional", d.name);
                }
            }
        }
    }

    bool AuthorControls() {
#ifdef NFFADVENTURES_DEBUG
        return true;
#else
        return g_authorMode;
#endif
    }
}
