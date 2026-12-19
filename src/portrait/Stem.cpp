#include "portrait/Stem.h"

#include "Debug.h"
#include "model/FormRef.h"
#include "portrait/History.h"
#include "portrait/Settings.h"

namespace nffa::portrait {
    std::string LegacyStem(RE::FormID runtimeId) { return std::format("{:08x}", static_cast<std::uint32_t>(runtimeId)); }

    std::string StemFor(RE::TESForm* form) {
        if (!form) {
            return {};
        }
        auto stem = model::RefOf(form).stem();
        return stem.empty() ? LegacyStem(form->GetFormID()) : stem;
    }

    std::string StemForId(RE::FormID runtimeId) {
        auto* form = runtimeId ? RE::TESForm::LookupByID(runtimeId) : nullptr;
        return form ? StemFor(form) : LegacyStem(runtimeId);
    }

    void MigrateLegacyStem(const std::filesystem::path& outputRoot, const std::string& stem, const std::string& legacy) {
        if (stem.empty() || legacy.empty() || stem == legacy) {
            return;
        }
        for (const wchar_t* folder : { L"portraits", L"dossiers" }) {
            const auto dir = outputRoot / folder;
            const auto from = dir / (std::wstring(legacy.begin(), legacy.end()) + L".png");
            const auto to = dir / (std::wstring(stem.begin(), stem.end()) + L".png");
            std::error_code ec;
            if (!std::filesystem::exists(from, ec) || std::filesystem::exists(to, ec)) {
                continue;
            }
            std::filesystem::rename(from, to, ec);
            if (ec) {
                logger::warn("Could not migrate {} to {}: {}", from.string(), to.string(), ec.message());
            } else {
                logger::info("Migrated portrait {} -> {}", legacy, stem);
            }
        }
    }

    void PrepareStem(const std::string& stem, const std::string& legacy) {
        if (stem.empty()) {
            return;
        }
        const auto& global = Settings::Get().outputRoot;
        const auto scoped = ActiveRoot();
        MigrateLegacyStem(global, stem, legacy);
        MigrateLegacyStem(scoped, stem, legacy);
        ImportUnscopedLatest(scoped, global, stem);
    }
}
