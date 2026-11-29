#include "portrait/BoothUi.h"

#include "Debug.h"
#include "Version.h"
#include "portrait/Booth.h"
#include "portrait/Settings.h"
#include "portrait/Writer.h"

#include "magelight/MagelightUI_Mod.h"

namespace nffa::portrait {
    namespace {
        MAGELIGHT_API::MagelightMod g_mod;
        MAGELIGHT_API::ViewId g_guides = 0;
        MAGELIGHT_API::ViewId g_review = 0;
        bool g_reviewOpen = false;
        std::string g_pendingHex;
        std::string g_pendingName;

        std::string AbsPath(const char* relativeUnderMod) {
            auto p = GameDir() / L"Data" / L"Magelight" / L"NFFAdventures" / relativeUnderMod;
            const auto u = p.u8string();
            return std::string(reinterpret_cast<const char*>(u.data()), u.size());
        }

        void DeletePendingPngs() {
            if (g_pendingHex.empty()) {
                return;
            }
            const auto& root = Settings::Get().outputRoot;
            const auto stem = std::wstring(g_pendingHex.begin(), g_pendingHex.end()) + L".png";
            std::error_code ec;
            std::filesystem::remove(root / L"portraits" / stem, ec);
            std::filesystem::remove(root / L"dossiers" / stem, ec);
            logger::info("Booth review: deleted pending PNGs for {}", g_pendingHex);
        }

        void OnReviewJs(const char* arg) {
            try {
                auto msg = nlohmann::json::parse(arg && arg[0] ? arg : "{}");
                const std::string cmd = msg.value("cmd", "");
                if (cmd == "retake") {
                    Retake();
                    return;
                }
                if (cmd == "accept") {
                    const auto name = g_pendingName.empty() ? std::string("follower") : g_pendingName;
                    HideReview();
                    HideGuides();
                    Booth::Get().End();
                    g_pendingHex.clear();
                    g_pendingName.clear();
                    Notify(std::format("Portrait saved for {}", name));
                    return;
                }
            } catch (const std::exception& e) {
                logger::error("Booth review JS: {}", e.what());
            }
        }
    }

    bool InitBoothUi() {
        if (!g_mod.acquire("NFFAdventuresBooth", "NFF Adventures Booth", 0, 16, 0)) {
            // Same Magelight host; RegisterMod id must be unique — use secondary acquire via board's host?
            // Magelight allows one mod id per process. Re-acquire fails if board already owns NFFAdventures.
            // Instead attach views under a separate mod id.
            logger::warn("Booth Magelight acquire failed — trying alternate id");
        }
        // Prefer sharing: if board already registered NFFAdventures, create views with a fresh mod id.
        if (!g_mod.acquire("NFFAdventuresBooth", "NFF Adventures Booth", 0, 16, 0)) {
            logger::warn("Booth UI unavailable (Magelight)");
            return false;
        }

        const auto guidesPath = AbsPath("views/booth/guides.html");
        g_guides = g_mod.createView("guides", guidesPath.c_str(), MAGELIGHT_API::Layer::Hud,
            { .fullscreen = true, .clickThrough = true, .startVisible = false });
        const auto reviewPath = AbsPath("views/booth/review.html");
        g_review = g_mod.createView("review", reviewPath.c_str(), MAGELIGHT_API::Layer::Panel,
            { .fullscreen = true, .clickThrough = false, .startVisible = false });

        if (g_review && g_mod.v4()) {
            g_mod.v4()->RegisterJSListenerEx(g_review, "nffaBooth",
                [](MAGELIGHT_API::ViewId, const char* arg, void*) { OnReviewJs(arg); }, nullptr);
        }
        logger::info("Booth Magelight views ready");
        return g_guides != 0;
    }

    void ShowGuides() {
        if (!g_guides || !g_mod.v4()) {
            return;
        }
        const auto& s = Settings::Get();
        const auto script = std::format(
            "window.__nffaBooth && window.__nffaBooth.setGuides && window.__nffaBooth.setGuides({{fraction:{}, "
            "dossierAspect:{}}})",
            s.mugshotFraction, 2.0 / 3.0);
        g_mod.v4()->ShowView(g_guides, true);
        g_mod.v4()->InvokeJS(g_guides, script.c_str());
    }

    void HideGuides() {
        if (g_guides && g_mod.v4()) {
            g_mod.v4()->ShowView(g_guides, false);
        }
    }

    void ShowReview(const std::string& formIdHex, const std::string& name) {
        g_pendingHex = formIdHex;
        g_pendingName = name;
        g_reviewOpen = true;
        HideGuides();
        if (!g_review || !g_mod.v4()) {
            // No Magelight review — accept immediately.
            Booth::Get().End();
            return;
        }
        const auto portraitUrl = std::format("../../portraits/{}.png?t={}", formIdHex,
            static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count()));
        const auto dossierUrl = std::format("../../dossiers/{}.png?t={}", formIdHex,
            static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count()));
        const auto script = std::format(
            "window.__nffaBooth && window.__nffaBooth.setReview && window.__nffaBooth.setReview({{name:{}, mugshot:{}, "
            "dossier:{}}})",
            nlohmann::json(name).dump(), nlohmann::json(portraitUrl).dump(), nlohmann::json(dossierUrl).dump());
        g_mod.v4()->RequestUIMode(g_review, 0);
        g_mod.v4()->ShowView(g_review, true);
        g_mod.v4()->InvokeJS(g_review, script.c_str());
    }

    void HideReview() {
        g_reviewOpen = false;
        if (g_review && g_mod.v4()) {
            g_mod.v4()->ExitUIMode();
            g_mod.v4()->ShowView(g_review, false);
        }
    }

    bool ReviewOpen() { return g_reviewOpen; }

    void Retake() {
        DeletePendingPngs();
        HideReview();
        ShowGuides();
    }
}
