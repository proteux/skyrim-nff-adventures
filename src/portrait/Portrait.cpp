#include "portrait/Portrait.h"

#include "Debug.h"
#include "portrait/BodySync.h"
#include "portrait/Booth.h"
#include "portrait/BoothUi.h"
#include "portrait/Capture.h"
#include "portrait/Input.h"
#include "portrait/Settings.h"
#include "portrait/Stem.h"

namespace nffa::portrait {
    namespace {
        constexpr float kHeadPickRadius = 0.12f;

        RE::Actor* AsActor(RE::TESObjectREFR* ref) { return ref ? ref->As<RE::Actor>() : nullptr; }

        RE::Actor* ActorWithHeadNearCentre() {
            auto* camera = RE::Main::WorldRootCamera();
            auto* processes = RE::ProcessLists::GetSingleton();
            if (!camera || !processes) {
                return nullptr;
            }
            const auto screen = RE::BSGraphics::Renderer::GetScreenSize();
            const float aspect = screen.height ? static_cast<float>(screen.width) / screen.height : 1.0f;
            const RE::BSFixedString headName("NPC Head [Head]");

            RE::Actor* best = nullptr;
            float bestDistance = kHeadPickRadius;
            for (auto& handle : processes->highActorHandles) {
                auto actor = handle.get();
                auto* root = actor ? actor->Get3D() : nullptr;
                if (!root || actor->IsPlayerRef() || actor->IsDisabled()) {
                    continue;
                }
                auto* head = root->GetObjectByName(headName);
                const RE::NiPoint3 point = head ? head->world.translate : actor->GetPosition();
                float x = 0.0f, y = 0.0f, z = 0.0f;
                if (!camera->WorldPtToScreenPt3(point, x, y, z, 1e-5f) || z <= 0.0f) {
                    continue;
                }
                const float distance = std::hypot((x - 0.5f) * aspect, y - 0.5f);
                if (distance < bestDistance) {
                    bestDistance = distance;
                    best = actor.get();
                }
            }
            return best;
        }

        RE::Actor* FindLiveTarget() {
            if (auto* pick = RE::CrosshairPickData::GetSingleton()) {
                if (auto* actor = AsActor(pick->GetActiveTarget().get().get())) {
                    return actor;
                }
            }
            if (auto* actor = AsActor(RE::Console::GetSelectedRef().get())) {
                return actor;
            }
            return ActorWithHeadNearCentre();
        }

        // Stem is model::RefOf(actor).stem() (plugin_sanitized_000abc); legacy is the old runtime-hex name.
        Job MakeJob(RE::Actor* actor, const char* fallbackName, bool fromBooth) {
            const char* rawName = actor ? actor->GetDisplayFullName() : nullptr;
            const auto stem = StemFor(actor);
            return Job{ rawName && rawName[0] ? rawName : fallbackName, std::wstring(stem.begin(), stem.end()),
                actor ? LegacyStem(actor->GetFormID()) : std::string{}, fromBooth };
        }
    }

    void Init() {
        Settings::Get().Load();
        Capture::Get().InstallHook();
        InputSink::Get().Register();
        InitBoothUi();
        InitBodySync();
    }

    void InitBodyApis() {
        InitBodySync();
        InitBodySyncPostPostLoad();
    }

    void OnSaveGame() { Booth::Get().OnSave(); }

    void OnLoadGame() {
        Booth::Get().Abandon();
        ResetBoothUi();
    }

    bool CanCaptureNearPlayer(RE::Actor* target) {
        return target && target->Is3DLoaded() && Booth::Get().CanBringToPlayer(target);
    }

    bool BeginBooth(RE::Actor* target, std::string& error) {
        if (!target) {
            error = "No follower selected";
            return false;
        }
        if (!Booth::Get().Begin(target, error)) {
            return false;
        }
        PumpBoothFrames();
        ShowGuides();
        Notify("Portrait booth — Photograph button or Photograph power to shoot, Esc to cancel, +/- zoom, 0 reset view");
        return true;
    }

    void ShootBoothCapture() {
        auto& booth = Booth::Get();
        auto& capture = Capture::Get();
        capture.AbandonIfStuck();
        if (!capture.Hooked() || capture.Busy() || !booth.active() || ReviewOpen()) {
            return;
        }
        const auto id = booth.targetId();
        auto* real = id ? RE::TESForm::LookupByID<RE::Actor>(id) : nullptr;
        capture.Request(MakeJob(real, "follower", true));
    }

    void ShootLiveCapture() {
        auto* ui = RE::UI::GetSingleton();
        if (!ui || ui->GameIsPaused() || ui->IsMenuOpen(RE::Console::MENU_NAME)) {
            return;
        }
        auto& capture = Capture::Get();
        capture.AbandonIfStuck();
        if (!capture.Hooked()) {
            Notify("NFF Adventures portrait is unavailable");
            return;
        }
        if (capture.Busy()) {
            return;
        }
        auto* actor = FindLiveTarget();
        if (!actor) {
            Notify("No target for an NFF Adventures portrait");
            return;
        }
        capture.Request(MakeJob(actor, "", false));
    }

    void CaptureFromPower() {
        if (Booth::Get().active()) {
            ShootBoothCapture();
        } else {
            ShootLiveCapture();
        }
    }
}
