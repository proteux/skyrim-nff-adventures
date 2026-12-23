#include "portrait/BoothUi.h"

#include "Debug.h"
#include "Version.h"
#include "game/Nff.h"
#include "game/Task.h"
#include "mission/Engine.h"
#include "portrait/History.h"
#include "portrait/Portrait.h"
#include "portrait/Settings.h"
#include "portrait/Stage.h"
#include "portrait/Writer.h"
#include "ui/Board.h"
#include "ui/UiSettings.h"

#include "magelight/MagelightUI_Mod.h"

namespace nffa::portrait {
    namespace {
        MAGELIGHT_API::MagelightMod g_mod;
        MAGELIGHT_API::ViewId g_hints = 0;
        MAGELIGHT_API::ViewId g_review = 0;
        bool g_hintsOpen = false;
        bool g_reviewOpen = false;
        // True after we RequestUIMode until we ExitUIMode or Magelight Esc/onClose already left.
        bool g_reviewHoldsUiMode = false;
        bool g_reopenBoardAfterReview = false;
        std::string g_pendingStem;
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
            DeletePending(ActiveRoot(), g_pendingStem);
            logger::info("Portrait review: deleted pending PNGs for {}", g_pendingStem);
        }

        // Hide the review view. Exit UI mode only if we still hold it (Magelight Esc may have left already).
        void CloseReviewView(bool magelightAlreadyExited) {
            g_reviewOpen = false;
            if (g_review && g_mod.v4()) {
                if (g_reviewHoldsUiMode && !magelightAlreadyExited) {
                    g_mod.v4()->ExitUIMode();
                }
                g_mod.v4()->ShowView(g_review, false);
            }
            g_reviewHoldsUiMode = false;
        }

        void FinishAccept() {
            const auto name = g_pendingName.empty() ? std::string("follower") : g_pendingName;
            const auto stem = g_pendingStem;
            const bool reopen = g_reopenBoardAfterReview;
            g_reopenBoardAfterReview = false;
            CloseReviewView(false);
            g_pendingStem.clear();
            g_pendingName.clear();
            if (!stem.empty() && !AcceptPending(ActiveRoot(), stem)) {
                logger::error("Portrait accept failed to promote pending for {}", stem);
                Notify(std::format("Portrait save failed for {}", name));
            } else {
                if (!stem.empty()) {
                    mission::Engine::Get().CountPortraitSaved(stem, Stage::Get().ShotUsedImportedPose());
                }
                Notify(std::format("Portrait saved for {}", name));
            }
            Stage::Get().ForceUnlockControls();
            if (reopen) {
                // Defer one game task: ExitUIMode is async; OpenBoard uses kUIModeFlagQueue
                // so Magelight hands UI mode to the board after Booth releases it.
                game::RunOnGame([] { ui::OpenBoard(); });
            }
        }

        // Discard pending shot and leave review without reopening the booth.
        void DiscardReview(bool magelightAlreadyExited) {
            // Accept/Retake/Cancel already closed the view; Magelight still sends UIModeExited.
            if (!g_reviewOpen && !g_reviewHoldsUiMode) {
                // Retake reopens the booth before this fires — do not unlock Jump under it.
                if (!Stage::Get().Active()) {
                    Stage::Get().ForceUnlockControls();
                }
                return;
            }
            DeletePendingPngs();
            g_reopenBoardAfterReview = false;
            CloseReviewView(magelightAlreadyExited);
            g_pendingStem.clear();
            g_pendingName.clear();
            Stage::Get().End();
            Stage::Get().ForceUnlockControls();
            Notify("Portrait discarded");
        }

        void OnReviewJs(const char* arg) {
            std::string cmd;
            try {
                auto msg = nlohmann::json::parse(arg && arg[0] ? arg : "{}");
                cmd = msg.value("cmd", "");
            } catch (const std::exception& e) {
                logger::error("Portrait review JS: {}", e.what());
                return;
            }

            if (cmd == "retake") {
                game::PostFromMagelight(g_mod.v4(), [] { Retake(); });
            } else if (cmd == "accept") {
                game::PostFromMagelight(g_mod.v4(), [] { FinishAccept(); });
            } else if (cmd == "cancel") {
                game::PostFromMagelight(g_mod.v4(), [] { DiscardReview(false); });
            }
        }
    }

    bool InitBoothUi() {
        if (!g_mod.acquire("NFFAdventuresBooth", "NFF Adventures Booth", 0, 16, 0)) {
            logger::warn("Portrait review UI unavailable (Magelight)");
            return false;
        }

        // Click-through Hud only — never RequestUIMode (that + framing hung Present under HDT).
        const auto hintsPath = AbsPath("views/booth/hints.html");
        g_hints = g_mod.createView("hints", hintsPath.c_str(), MAGELIGHT_API::Layer::Hud,
            { .fullscreen = true, .clickThrough = true, .startVisible = false });

        const auto reviewPath = AbsPath("views/booth/review.html");
        g_review = g_mod.createView("review", reviewPath.c_str(), MAGELIGHT_API::Layer::Panel,
            { .fullscreen = true, .clickThrough = false, .startVisible = false });

        if (g_review && g_mod.v4()) {
            g_mod.v4()->RegisterJSListenerEx(g_review, "nffaBooth",
                [](MAGELIGHT_API::ViewId, const char* arg, void*) { OnReviewJs(arg); }, nullptr);
            // Magelight Esc / hotkey / load-boundary leaves UI mode without our HideReview —
            // treat that as discard so Fighting controls are not left half-restored.
            g_mod.onClose(g_review, [](MAGELIGHT_API::ViewId) {
                game::PostFromMagelight(g_mod.v4(), [] { DiscardReview(true); });
            });
        }

        logger::info("Portrait Magelight hints+review ready");
        return g_review != 0;
    }

    void ShowHints(const std::string& name, const std::string& expression, const std::string& pose,
        const std::string& poseCount, const std::string& note, bool live) {
        if (!g_hints || !g_mod.v4()) {
            if (!g_hintsOpen) {
                Notify(std::format(
                    "Portrait ready - look for background, hold Space live, [/] expression, ,/. pose, Enter shoot, "
                    "Q cancel{}",
                    name.empty() ? "" : std::format(" ({})", name)));
            }
            g_hintsOpen = true;
            return;
        }
        if (!g_hintsOpen) {
            // Same interface size as the board; the view is hidden, so a rebuild is invisible.
            ui::ApplyViewScale(g_mod.v4(), g_hints, "booth hints");
        }
        g_hintsOpen = true;
        nlohmann::json opts{ { "name", name }, { "expression", expression }, { "pose", pose },
            { "poseCount", poseCount }, { "note", note }, { "live", live },
            { "mugshotFraction", Settings::Get().mugshotFraction } };
        const auto script = std::format(
            "window.__nffaBoothHints && window.__nffaBoothHints.setGuide && window.__nffaBoothHints.setGuide({})",
            opts.dump());
        g_mod.v4()->ShowView(g_hints, true);
        g_mod.v4()->InvokeJS(g_hints, script.c_str());
    }

    void HideHints() {
        g_hintsOpen = false;
        if (g_hints && g_mod.v4()) {
            g_mod.v4()->ShowView(g_hints, false);
        }
    }

    void ShowReview(const std::string& stem, const std::string& name) {
        HideHints();
        // Booth may still be tearing down on another task; drop it before UI mode.
        Stage::Get().End();
        Stage::Get().ForceUnlockControls();
        if (auto* ui = RE::UI::GetSingleton()) {
            ui->ShowMenus(true);
        }
        if (auto* map = RE::ControlMap::GetSingleton(); map && !map->IsMenuControlsEnabled()) {
            map->ToggleControls(RE::UserEvents::USER_EVENT_FLAG::kMenu, true, true);
        }

        g_pendingStem = stem;
        g_pendingName = name;
        if (!g_review || !g_mod.v4()) {
            // No review UI — promote pending to latest immediately.
            if (!AcceptPending(ActiveRoot(), stem)) {
                logger::error("Portrait auto-accept failed for {}", stem);
                Notify(std::format("Portrait save failed for {}", name.empty() ? "follower" : name));
            } else {
                mission::Engine::Get().CountPortraitSaved(stem, Stage::Get().ShotUsedImportedPose());
                Notify(std::format("Portrait saved for {}", name.empty() ? "follower" : name));
            }
            g_pendingStem.clear();
            g_pendingName.clear();
            return;
        }
        g_reviewOpen = true;
        g_reviewHoldsUiMode = true;
        const auto stamp = static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
        const auto pending = PendingFileName(stem);
        const auto base = MagelightPortraitBase();
        const auto portraitUrl = std::format("{}portraits/{}?t={}", base, pending, stamp);
        const auto dossierUrl = std::format("{}dossiers/{}?t={}", base, pending, stamp);
        const auto script = std::format(
            "window.__nffaBooth && window.__nffaBooth.setReview && window.__nffaBooth.setReview({{name:{}, mugshot:{}, "
            "dossier:{}}})",
            nlohmann::json(name).dump(), nlohmann::json(portraitUrl).dump(), nlohmann::json(dossierUrl).dump());
        ui::ApplyViewScale(g_mod.v4(), g_review, "booth review");
        // Queue if something else still holds focus (board teardown race).
        g_mod.v4()->RequestUIMode(g_review, MAGELIGHT_API::kUIModeFlagQueue);
        g_mod.v4()->ShowView(g_review, true);
        g_mod.v4()->InvokeJS(g_review, script.c_str());
    }

    void HideReview() {
        CloseReviewView(false);
    }

    bool ReviewOpen() { return g_reviewOpen; }

    void Retake() {
        DeletePendingPngs();
        CloseReviewView(false);
        // Keep g_reopenBoardAfterReview — Accept after a later shot should still return to the journal.
        g_pendingStem.clear();
        g_pendingName.clear();

        const auto id = Stage::Get().LastTargetId();
        auto* target = id ? game::ActorByFormId(id) : nullptr;
        if (target && CanCaptureNearPlayer(target)) {
            std::string error;
            if (Stage::Get().Begin(target, error, /*retake=*/true)) {
                return;
            }
            Stage::Get().ForceUnlockControls();
            Notify(error.empty() ? "Portrait discarded - could not reopen booth" : error);
            return;
        }
        Stage::Get().ForceUnlockControls();
        Notify("Portrait discarded - Photograph again when ready");
    }

    void CancelReview() { DiscardReview(false); }

    void OnBoothCancelled() { g_reopenBoardAfterReview = false; }

    void ResetBoothUi() {
        HideHints();
        g_reopenBoardAfterReview = false;
        g_pendingStem.clear();
        g_pendingName.clear();
        CloseReviewView(false);
        g_hintsOpen = false;
        Stage::Get().ForceUnlockControls();
    }

    void RequestReopenBoardAfterReview() { g_reopenBoardAfterReview = true; }
}
