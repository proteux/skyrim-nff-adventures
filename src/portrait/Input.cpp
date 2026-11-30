#include "portrait/Input.h"

#include "Debug.h"
#include "portrait/Booth.h"
#include "portrait/BoothUi.h"
#include "portrait/Portrait.h"

#include <atomic>

namespace nffa::portrait {
    namespace {
        constexpr std::uint32_t kEscape = 0x01;       // DIK_ESCAPE
        constexpr std::uint32_t kReturn = 0x1C;       // DIK_RETURN
        constexpr std::uint32_t kNumpadEnter = 0x9C;  // DIK_NUMPADENTER
        constexpr std::uint32_t kSpace = 0x39;        // DIK_SPACE
        std::atomic_bool g_pumpQueued{false};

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

        void OnShoot() {
            if (Booth::Get().active() && !ReviewOpen()) {
                ShootBoothCapture();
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
            logger::error("No input manager; booth Esc/camera input will not work");
        }
    }

    void PumpBoothFrames() {
        if (g_pumpQueued.exchange(true)) {
            return;
        }
        SKSE::GetTaskInterface()->AddTask([] {
            g_pumpQueued = false;
            auto& booth = Booth::Get();
            if (!booth.active() || ReviewOpen()) {
                return;
            }
            booth.HandleCameraInput();
            PumpBoothFrames();
        });
    }

    RE::BSEventNotifyControl InputSink::ProcessEvent(RE::InputEvent* const* events, RE::BSTEventSource<RE::InputEvent*>*) {
        for (auto* event = events ? *events : nullptr; event; event = event->next) {
            auto* button = event->AsButtonEvent();
            if (!button || button->GetDevice() != RE::INPUT_DEVICE::kKeyboard || !button->IsDown()) {
                continue;
            }
            const auto code = button->GetIDCode();
            if (code == kEscape) {
                OnEscape();
            } else if (code == kReturn || code == kNumpadEnter || code == kSpace) {
                OnShoot();
            }
        }
        return RE::BSEventNotifyControl::kContinue;
    }
}
