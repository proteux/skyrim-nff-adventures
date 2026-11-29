#include "portrait/Input.h"

#include "Debug.h"
#include "portrait/Booth.h"
#include "portrait/BoothUi.h"
#include "portrait/Capture.h"
#include "portrait/Settings.h"

namespace nffa::portrait {
    namespace {
        constexpr float kHeadPickRadius = 0.12f;
        constexpr std::uint32_t kEscape = 0x01;  // DIK_ESCAPE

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

        std::wstring FormIdStem(RE::FormID formId) {
            const std::string hex = std::format("{:08x}", static_cast<std::uint32_t>(formId));
            return std::wstring(hex.begin(), hex.end());
        }

        void ShootBooth() {
            auto& booth = Booth::Get();
            auto& capture = Capture::Get();
            capture.AbandonIfStuck();
            if (!capture.Hooked() || capture.Busy() || !booth.active()) {
                return;
            }
            const auto id = booth.targetId();
            auto* real = id ? RE::TESForm::LookupByID<RE::Actor>(id) : nullptr;
            const char* raw = real ? real->GetDisplayFullName() : nullptr;
            capture.Request({ raw ? raw : "follower", FormIdStem(id), true });
        }

        void ShootLive() {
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
            const char* rawName = actor->GetDisplayFullName();
            capture.Request({ rawName ? rawName : "", FormIdStem(actor->GetFormID()), false });
        }

        void OnEscape() {
            if (ReviewOpen()) {
                Retake();
                return;
            }
            if (Booth::Get().active()) {
                HideGuides();
                HideReview();
                Booth::Get().End();
                Notify("Portrait booth cancelled");
            }
        }
    }

    InputSink& InputSink::Get() {
        static InputSink sink;
        return sink;
    }

    void InputSink::Register() {
        if (auto* input = RE::BSInputDeviceManager::GetSingleton()) {
            input->AddEventSink<RE::InputEvent*>(this);
            logger::info("Portrait input listening");
        } else {
            logger::error("No input manager; portrait hotkeys will not work");
        }
    }

    RE::BSEventNotifyControl InputSink::ProcessEvent(RE::InputEvent* const* events, RE::BSTEventSource<RE::InputEvent*>*) {
        auto& booth = Booth::Get();
        if (booth.active() && !ReviewOpen()) {
            booth.HandleCameraInput();
        }

        for (auto* event = events ? *events : nullptr; event; event = event->next) {
            auto* button = event->AsButtonEvent();
            if (!button || button->GetDevice() != RE::INPUT_DEVICE::kKeyboard || !button->IsDown()) {
                // Mouse wheel zoom while booth framing
                if (booth.active() && !ReviewOpen()) {
                    if (auto* mouse = event->AsMouseMoveEvent()) {
                        (void)mouse;
                    }
                }
                continue;
            }
            const auto code = button->GetIDCode();
            if (code == kEscape) {
                OnEscape();
                continue;
            }
            if (code == Settings::Get().hotkey) {
                if (ReviewOpen()) {
                    continue;
                }
                if (booth.active()) {
                    ShootBooth();
                } else {
                    ShootLive();
                }
            }
        }

        // Wheel via CharEvent not available; poll separately in HandleCameraInput — add GetAsyncKeyState wheel is hard.
        // Use MouseMoveEvent wheel if present:
        for (auto* event = events ? *events : nullptr; event; event = event->next) {
            if (auto* thumb = event->AsThumbstickEvent()) {
                (void)thumb;
            }
        }
        return RE::BSEventNotifyControl::kContinue;
    }
}
