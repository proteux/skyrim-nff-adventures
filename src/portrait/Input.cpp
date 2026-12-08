#include "portrait/Input.h"

#include "Debug.h"
#include "portrait/BoothUi.h"
#include "portrait/Stage.h"

namespace nffa::portrait {
    namespace {
        // Esc is Magelight's UI-mode dismiss — do not use it for booth/review, or Fighting
        // controls can stay disabled after an Escape/ExitUIMode race.
        constexpr std::uint32_t kBackspace = 0x0E;    // DIK_BACK — cancel booth / discard review
        constexpr std::uint32_t kReturn = 0x1C;       // DIK_RETURN
        constexpr std::uint32_t kNumpadEnter = 0x9C;  // DIK_NUMPADENTER
        constexpr std::uint32_t kSpace = 0x39;        // DIK_SPACE — hold = live
        constexpr std::uint32_t kLBracket = 0x1A;     // DIK_LBRACKET
        constexpr std::uint32_t kRBracket = 0x1B;     // DIK_RBRACKET
        constexpr std::uint32_t kComma = 0x33;        // DIK_COMMA
        constexpr std::uint32_t kPeriod = 0x34;       // DIK_PERIOD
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
            logger::error("No input manager; portrait Backspace/Enter will not work");
        }
    }

    RE::BSEventNotifyControl InputSink::ProcessEvent(RE::InputEvent* const* events, RE::BSTEventSource<RE::InputEvent*>*) {
        for (auto* event = events ? *events : nullptr; event; event = event->next) {
            auto* button = event->AsButtonEvent();
            if (!button || button->GetDevice() != RE::INPUT_DEVICE::kKeyboard) {
                continue;
            }
            const auto code = button->GetIDCode();

            // Hold Space: live while pressed so pose/expression can transition; release freezes AI.
            if (code == kSpace) {
                if (!Stage::Get().Ready() || ReviewOpen()) {
                    continue;
                }
                if (button->IsDown()) {
                    Stage::Get().SetLive(true);
                } else if (button->IsUp()) {
                    Stage::Get().SetLive(false);
                }
                continue;
            }

            if (!button->IsDown()) {
                continue;
            }
            if (code == kBackspace) {
                if (ReviewOpen()) {
                    CancelReview();
                } else if (Stage::Get().Active()) {
                    Stage::Get().Quit();
                }
                continue;
            }
            if (!Stage::Get().Ready() || ReviewOpen()) {
                continue;
            }
            if (code == kReturn || code == kNumpadEnter) {
                Stage::Get().Take();
            } else if (code == kLBracket) {
                Stage::Get().CycleExpression(-1);
            } else if (code == kRBracket) {
                Stage::Get().CycleExpression(1);
            } else if (code == kComma) {
                Stage::Get().CyclePose(-1);
            } else if (code == kPeriod) {
                Stage::Get().CyclePose(1);
            }
        }
        return RE::BSEventNotifyControl::kContinue;
    }
}
