#include "Settings.h"

namespace nffa_portrait {
    Settings& Settings::Get() {
        static Settings settings;
        return settings;
    }

    std::filesystem::path GameDir() {
        std::wstring buffer(MAX_PATH, L'\0');
        for (;;) {
            const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
            if (length == 0) {
                return std::filesystem::current_path();
            }
            if (length < buffer.size()) {
                buffer.resize(length);
                return std::filesystem::path(buffer).parent_path();
            }
            buffer.resize(buffer.size() * 2);
        }
    }

    void Settings::Load() {
        const auto path = GameDir() / "Data" / "SKSE" / "Plugins" / "NFFAdventuresPortrait.ini";
        CSimpleIniW ini;
        ini.SetUnicode();
        if (ini.LoadFile(path.c_str()) < 0) {
            logger::warn("No settings at {}; using the defaults", path.string());
        }

        hotkey = static_cast<std::uint32_t>(ini.GetLongValue(L"General", L"Hotkey", static_cast<long>(hotkey)));
        hideFrames = std::clamp(static_cast<int>(ini.GetLongValue(L"General", L"HideFrames", hideFrames)), 1, 30);
        const std::wstring root = ini.GetValue(L"General", L"OutputRoot", L"");
        outputRoot = root.empty() ? GameDir() / "Data" / "Magelight" / "NFFAdventures" : std::filesystem::path(root);

        mugshotFraction = std::clamp(ini.GetDoubleValue(L"Mugshot", L"Fraction", mugshotFraction), 0.05, 1.0);
        mugshotSize = std::clamp(static_cast<int>(ini.GetLongValue(L"Mugshot", L"Size", mugshotSize)), 16, 4096);
        dossierWidth = std::clamp(static_cast<int>(ini.GetLongValue(L"Dossier", L"Width", dossierWidth)), 16, 8192);
        dossierHeight = std::clamp(static_cast<int>(ini.GetLongValue(L"Dossier", L"Height", dossierHeight)), 16, 8192);

        logger::info("Hotkey {}, hide frames {}, mugshot {} of the height at {}px, dossier {}x{}", hotkey, hideFrames, mugshotFraction,
            mugshotSize, dossierWidth, dossierHeight);
        logger::info("Output folder {}", outputRoot.string());
    }
}
