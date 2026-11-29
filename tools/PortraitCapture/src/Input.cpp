#include "Input.h"

#include "Capture.h"
#include "Settings.h"
#include "Writer.h"

namespace nffa_portrait {
    namespace {
        // Within this distance of the screen centre, as a fraction of the screen height, a head counts as under the
        // reticle. Covers the free camera, where the crosshair picks nothing.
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

        RE::Actor* FindTarget() {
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

        void OnHotkey() {
            auto* ui = RE::UI::GetSingleton();
            if (!ui || ui->GameIsPaused() || ui->IsMenuOpen(RE::Console::MENU_NAME)) {
                return;
            }
            auto& capture = Capture::Get();
            capture.AbandonIfStuck();
            if (!capture.Hooked()) {
                RE::SendHUDMessage::ShowHUDMessage("NFF Adventures portrait is unavailable; see NFFAdventuresPortrait.log");
                return;
            }
            if (capture.Busy()) {
                return;
            }

            auto* actor = FindTarget();
            if (!actor) {
                RE::SendHUDMessage::ShowHUDMessage("No target for an NFF Adventures portrait");
                return;
            }
            const char* rawName = actor->GetDisplayFullName();
            const std::string name = rawName ? rawName : "";
            const auto formId = actor->GetFormID();
            const std::wstring slug = FormIdStem(formId);
            logger::info("Capturing {} ({:08X}) as {}.png", name, formId, std::string(slug.begin(), slug.end()));
            capture.Request({ name, slug });
        }
    }

    InputSink& InputSink::Get() {
        static InputSink sink;
        return sink;
    }

    void InputSink::Register() {
        if (auto* input = RE::BSInputDeviceManager::GetSingleton()) {
            input->AddEventSink<RE::InputEvent*>(this);
            logger::info("Listening for the hotkey");
        } else {
            logger::error("No input manager; the hotkey will not work");
        }
    }

    RE::BSEventNotifyControl InputSink::ProcessEvent(RE::InputEvent* const* events, RE::BSTEventSource<RE::InputEvent*>*) {
        for (auto* event = events ? *events : nullptr; event; event = event->next) {
            auto* button = event->AsButtonEvent();
            if (button && button->GetDevice() == RE::INPUT_DEVICE::kKeyboard && button->IsDown() &&
                button->GetIDCode() == Settings::Get().hotkey) {
                OnHotkey();
            }
        }
        return RE::BSEventNotifyControl::kContinue;
    }
}
