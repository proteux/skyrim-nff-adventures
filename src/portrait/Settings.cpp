#include "portrait/Settings.h"

#include "mission/Engine.h"
#include "portrait/History.h"

namespace nffa::portrait {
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
        const auto path = GameDir() / "Data" / "SKSE" / "Plugins" / "NFFAdventures.ini";
        CSimpleIniW ini;
        ini.SetUnicode();
        if (ini.LoadFile(path.c_str()) < 0) {
            logger::warn("No settings at {}; using the defaults", path.string());
        }

        hideFrames = std::clamp(static_cast<int>(ini.GetLongValue(L"Portrait", L"HideFrames", hideFrames)), 1, 30);
        const std::wstring root = ini.GetValue(L"Portrait", L"OutputRoot", L"");
        outputRoot = root.empty() ? GameDir() / "Data" / "Magelight" / "NFFAdventures" : std::filesystem::path(root);

        mugshotFraction = std::clamp(ini.GetDoubleValue(L"Portrait", L"MugshotFraction", mugshotFraction), 0.05, 1.0);
        mugshotSize = std::clamp(static_cast<int>(ini.GetLongValue(L"Portrait", L"MugshotSize", mugshotSize)), 16, 4096);
        dossierWidth = std::clamp(static_cast<int>(ini.GetLongValue(L"Portrait", L"DossierWidth", dossierWidth)), 16, 8192);
        dossierHeight = std::clamp(static_cast<int>(ini.GetLongValue(L"Portrait", L"DossierHeight", dossierHeight)), 16, 8192);

        std::string hdrText;
        std::ranges::transform(std::wstring_view(ini.GetValue(L"Portrait", L"HDR", L"Auto")), std::back_inserter(hdrText),
            [](wchar_t c) { return c < 128 ? static_cast<char>(c) : '?'; });
        hdr = ParseHdrMode(hdrText);

        logger::info("Portrait hide frames {}, mugshot {} of height at {}px, dossier {}x{}", hideFrames,
            mugshotFraction, mugshotSize, dossierWidth, dossierHeight);
        logger::info("Portrait HDR {}", hdr == HdrMode::kOn ? "on" : hdr == HdrMode::kOff ? "off" : "auto");
        logger::info("Portrait output {}", outputRoot.string());
    }

    std::filesystem::path ActiveRoot() {
        return ScopedRoot(Settings::Get().outputRoot, mission::Engine::Get().EnsurePortraitScope());
    }

    std::string MagelightPortraitBase() {
        return MagelightBaseForScope(mission::Engine::Get().EnsurePortraitScope());
    }
}
