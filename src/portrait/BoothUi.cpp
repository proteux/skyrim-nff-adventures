#include "portrait/BoothUi.h"

#include "Debug.h"
#include "Version.h"
#include "game/Task.h"
#include "portrait/Booth.h"
#include "portrait/Input.h"
#include "portrait/Portrait.h"
#include "portrait/Settings.h"
#include "portrait/Writer.h"

#include "magelight/MagelightUI_Mod.h"

namespace nffa::portrait {
    namespace {
        MAGELIGHT_API::MagelightMod g_mod;
        MAGELIGHT_API::ViewId g_guides = 0;
        MAGELIGHT_API::ViewId g_review = 0;
        bool g_reviewOpen = false;
        std::string g_pendingStem;  // model::FormRef stem of the shot awaiting Accept / Retake
        std::string g_pendingName;

        std::string AbsPath(const char* relativeUnderMod) {
            auto p = GameDir() / L"Data" / L"Magelight" / L"NFFAdventures" / relativeUnderMod;
            const auto u = p.u8string();
            return std::string(reinterpret_cast<const char*>(u.data()), u.size());
        }

        void DeletePendingPngs() {
            if (g_pendingStem.empty()) {
                return;
            }
            const auto& root = Settings::Get().outputRoot;
            const auto file = std::wstring(g_pendingStem.begin(), g_pendingStem.end()) + L".png";
            std::error_code ec;
            std::filesystem::remove(root / L"portraits" / file, ec);
            std::filesystem::remove(root / L"dossiers" / file, ec);
            logger::info("Booth review: deleted pending PNGs for {}", g_pendingStem);
        }

        void AcceptPending() {
            const auto name = g_pendingName.empty() ? std::string("follower") : g_pendingName;
            HideReview();
            HideGuides();
            Booth::Get().End();
            g_pendingStem.clear();
            g_pendingName.clear();
            Notify(std::format("Portrait saved for {}", name));
        }

        // Review Retake/Accept only — guides are a click-through overlay (no Magelight UI mode).
        void OnBoothJs(const char* arg) {
            std::string cmd;
            try {
                auto msg = nlohmann::json::parse(arg && arg[0] ? arg : "{}");
                cmd = msg.value("cmd", "");
            } catch (const std::exception& e) {
                logger::error("Booth JS: {}", e.what());
                return;
            }

            if (cmd == "retake") {
                game::PostFromMagelight(g_mod.v4(), [] { Retake(); });
            } else if (cmd == "accept") {
                game::PostFromMagelight(g_mod.v4(), [] { AcceptPending(); });
            }
        }
    }

    bool InitBoothUi() {
        // Magelight allows one registration per mod id; the board owns "NFFAdventures", so booth views use their own.
        if (!g_mod.acquire("NFFAdventuresBooth", "NFF Adventures Booth", 0, 16, 0)) {
            logger::warn("Booth UI unavailable (Magelight)");
            return false;
        }

        const auto guidesPath = AbsPath("views/booth/guides.html");
        // Hud + click-through overlay only. Magelight UI mode (MagelightFocus) + free-cam + HDT-SMP
        // deadlocks Present — do not RequestUIMode while the booth is framing.
        g_guides = g_mod.createView("guides", guidesPath.c_str(), MAGELIGHT_API::Layer::Hud,
            { .fullscreen = true, .clickThrough = true, .startVisible = false });
        const auto reviewPath = AbsPath("views/booth/review.html");
        g_review = g_mod.createView("review", reviewPath.c_str(), MAGELIGHT_API::Layer::Panel,
            { .fullscreen = true, .clickThrough = false, .startVisible = false });

        if (g_review && g_mod.v4()) {
            g_mod.v4()->RegisterJSListenerEx(g_review, "nffaBooth",
                [](MAGELIGHT_API::ViewId, const char* arg, void*) { OnBoothJs(arg); }, nullptr);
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
        PumpBoothFrames();
    }

    void HideGuides() {
        if (g_guides && g_mod.v4()) {
            g_mod.v4()->ShowView(g_guides, false);
        }
    }

    void ShowReview(const std::string& stem, const std::string& name) {
        g_pendingStem = stem;
        g_pendingName = name;
        HideGuides();
        // Leave free-cam before MagelightFocus — same HDT deadlock as guides UI mode.
        Booth::Get().SuspendCamera();
        if (!g_review || !g_mod.v4()) {
            Booth::Get().End();
            return;
        }
        g_reviewOpen = true;
        const auto stamp = static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
        const auto portraitUrl = std::format("../../portraits/{}.png?t={}", stem, stamp);
        const auto dossierUrl = std::format("../../dossiers/{}.png?t={}", stem, stamp);
        const auto script = std::format(
            "window.__nffaBooth && window.__nffaBooth.setReview && window.__nffaBooth.setReview({{name:{}, mugshot:{}, "
            "dossier:{}}})",
            nlohmann::json(name).dump(), nlohmann::json(portraitUrl).dump(), nlohmann::json(dossierUrl).dump());
        g_mod.v4()->RequestUIMode(g_review, 0);
        g_mod.v4()->ShowView(g_review, true);
        g_mod.v4()->InvokeJS(g_review, script.c_str());
    }

    void HideReview() {
        const bool wasOpen = g_reviewOpen;
        g_reviewOpen = false;
        if (g_review && g_mod.v4()) {
            if (wasOpen) {
                g_mod.v4()->ExitUIMode();
            }
            g_mod.v4()->ShowView(g_review, false);
        }
    }

    bool ReviewOpen() { return g_reviewOpen; }

    void Retake() {
        DeletePendingPngs();
        HideReview();
        Booth::Get().ResumeCamera();
        ShowGuides();
    }

    void ResetBoothUi() {
        HideGuides();
        HideReview();
        g_reviewOpen = false;
        g_pendingStem.clear();
        g_pendingName.clear();
    }
}
