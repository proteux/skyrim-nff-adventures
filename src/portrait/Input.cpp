#include "portrait/Input.h"

#include "Debug.h"
#include "portrait/BoothUi.h"
#include "portrait/Stage.h"

namespace nffa::portrait {
    namespace {
        constexpr std::uint32_t kEscape = 0x01;       // DIK_ESCAPE
        constexpr std::uint32_t kReturn = 0x1C;       // DIK_RETURN
        constexpr std::uint32_t kNumpadEnter = 0x9C;  // DIK_NUMPADENTER
        constexpr std::uint32_t kSpace = 0x39;        // DIK_SPACE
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
            logger::error("No input manager; portrait Esc/Enter will not work");
        }
    }

    RE::BSEventNotifyControl InputSink::ProcessEvent(RE::InputEvent* const* events, RE::BSTEventSource<RE::InputEvent*>*) {
        for (auto* event = events ? *events : nullptr; event; event = event->next) {
            auto* button = event->AsButtonEvent();
            if (!button || button->GetDevice() != RE::INPUT_DEVICE::kKeyboard || !button->IsDown()) {
                continue;
            }
            const auto code = button->GetIDCode();
            if (code == kEscape) {
                if (ReviewOpen()) {
                    Retake();
                } else if (Stage::Get().Active()) {
                    Stage::Get().Quit();
                }
                continue;
            }
            if ((code == kReturn || code == kNumpadEnter || code == kSpace) && Stage::Get().Ready()) {
                Stage::Get().Take();
            }
        }
        return RE::BSEventNotifyControl::kContinue;
    }
}
