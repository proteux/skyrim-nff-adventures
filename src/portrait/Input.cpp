#include "portrait/Input.h"

#include "Debug.h"
#include "portrait/BoothUi.h"

namespace nffa::portrait {
    namespace {
        constexpr std::uint32_t kEscape = 0x01;  // DIK_ESCAPE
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
            logger::error("No input manager; portrait Esc will not work");
        }
    }

    RE::BSEventNotifyControl InputSink::ProcessEvent(RE::InputEvent* const* events, RE::BSTEventSource<RE::InputEvent*>*) {
        for (auto* event = events ? *events : nullptr; event; event = event->next) {
            auto* button = event->AsButtonEvent();
            if (!button || button->GetDevice() != RE::INPUT_DEVICE::kKeyboard || !button->IsDown()) {
                continue;
            }
            if (button->GetIDCode() == kEscape && ReviewOpen()) {
                Retake();
            }
        }
        return RE::BSEventNotifyControl::kContinue;
    }
}
