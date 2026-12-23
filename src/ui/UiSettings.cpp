#include "ui/UiSettings.h"

#include "portrait/Settings.h"
#include "ui/UiScale.h"

namespace nffa::ui {
    namespace {
        std::filesystem::path IniPath() {
            return portrait::GameDir() / "Data" / "SKSE" / "Plugins" / "NFFAdventures.ini";
        }

        std::string Narrow(std::wstring_view w) {
            std::string out;
            std::ranges::transform(w, std::back_inserter(out), [](wchar_t c) { return c < 128 ? static_cast<char>(c) : '?'; });
            return out;
        }
    }

    UiSettings& UiSettings::Get() {
        static UiSettings settings;
        return settings;
    }

    void UiSettings::Load() {
        CSimpleIniW ini;
        ini.SetUnicode();
        ini.LoadFile(IniPath().c_str());  // missing file or key = Auto
        scalePercent = ParseUiScale(Narrow(ini.GetValue(L"UI", L"Scale", L"Auto")));
        logger::info("UI scale setting {}", UiScaleText(scalePercent));
    }

    bool UiSettings::SaveScale(int percent) {
        scalePercent = percent <= 0 ? 0 : std::clamp(percent, kMinPercent, kMaxPercent);
        const auto path = IniPath();
        CSimpleIniW ini;
        ini.SetUnicode();
        ini.LoadFile(path.c_str());
        const auto text = UiScaleText(scalePercent);
        ini.SetValue(L"UI", L"Scale", std::wstring(text.begin(), text.end()).c_str(),
            L"; Board and photo booth size: Auto (matches 1080p on any screen) or a percent, 100-300.\n"
            L"; Set from the board's Config tab. Capped so the board still fits the screen.");
        // Temp + rename: the INI may be a mod manager hardlink.
        auto temp = path;
        temp += L".tmp";
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(), ec);
        if (ini.SaveFile(temp.c_str()) < 0 ||
            !MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            logger::warn("Could not save UI scale to {}", path.string());
            std::filesystem::remove(temp, ec);
            return false;
        }
        logger::info("UI scale set to {}", text);
        return true;
    }
}

namespace nffa::ui {
    ScaleInfo CurrentScale(const MAGELIGHT_API::MagelightApi4* api) {
        ScaleInfo info;
        if (!api) {
            return info;
        }
        info.supported = api->hostVersionNumber >= 3107 && api->QueryCapability("rebuildscale") == 1;
        std::int32_t w = 0;
        std::int32_t h = 0;
        if (api->GetDisplaySize) {
            api->GetDisplaySize(&w, &h);
        }
        info.width = w;
        info.height = h;
        info.autoScale = AutoScale(w, h);
        info.maxFit = MaxFitScale(w, h);
        info.effective = info.supported ? EffectiveScale(UiSettings::Get().scalePercent, w, h) : 1.0;
        return info;
    }

    bool ApplyViewScale(const MAGELIGHT_API::MagelightApi4* api, MAGELIGHT_API::ViewId view, const char* label) {
        if (!api || !view) {
            return false;
        }
        const auto info = CurrentScale(api);
        if (!info.supported || info.width <= 0 || info.height <= 0) {
            return false;
        }
        const auto r = api->RebuildViewAtScale(view, static_cast<float>(info.effective));
        static std::string lastLogged;
        const auto line = std::format("{} {}x{} scale {:.2f} (setting {})", label, info.width, info.height,
            info.effective, UiScaleText(UiSettings::Get().scalePercent));
        if (line != lastLogged) {
            logger::info("UI {}", line);
            lastLogged = line;
        }
        return r == MAGELIGHT_API::Result::Ok;
    }
}
