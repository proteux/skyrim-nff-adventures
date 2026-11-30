#include "portrait/Input.h"

#include "Debug.h"
#include "portrait/Booth.h"
#include "portrait/BoothUi.h"

#include <atomic>

namespace nffa::portrait {
    namespace {
        constexpr std::uint32_t kEscape = 0x01;  // DIK_ESCAPE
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
        // Camera is driven by PumpBoothFrames while Magelight holds UI mode (InputEvents go quiet).
        // Keep Esc here as a backup when Magelight passes polled keys / no escape capture.
        for (auto* event = events ? *events : nullptr; event; event = event->next) {
            auto* button = event->AsButtonEvent();
            if (!button || button->GetDevice() != RE::INPUT_DEVICE::kKeyboard || !button->IsDown()) {
                continue;
            }
            if (button->GetIDCode() == kEscape) {
                OnEscape();
            }
        }
        return RE::BSEventNotifyControl::kContinue;
    }
}
