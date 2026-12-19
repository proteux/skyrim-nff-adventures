#include "portrait/Portrait.h"

#include "Debug.h"
#include "portrait/BodySync.h"
#include "portrait/BoothUi.h"
#include "portrait/Capture.h"
#include "portrait/Input.h"
#include "portrait/Settings.h"
#include "portrait/Stage.h"

namespace nffa::portrait {
    namespace {
        constexpr float kHeadPickRadius = 0.12f;

        RE::Actor* AsActor(RE::TESObjectREFR* ref) { return ref ? ref->As<RE::Actor>() : nullptr; }

        bool IsInPlayersSpace(const RE::Actor* actor, const RE::PlayerCharacter* player) {
            const auto* worldspace = actor->GetWorldspace();
            if (worldspace != player->GetWorldspace()) {
                return false;
            }
            return worldspace || actor->GetParentCell() == player->GetParentCell();
        }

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
                if (!root || actor->IsPlayerRef() || actor->IsDisabled() ||
                    Stage::Get().IsPortraitClone(actor.get())) {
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

    void OnSaveGame() { Stage::Get().OnSave(); }

    void OnLoadGame() {
        Stage::Get().Abandon();
        ResetBoothUi();
    }

    bool IsNearPlayer(RE::Actor* target) {
        const auto* player = RE::PlayerCharacter::GetSingleton();
        return target && player && target != player && target->Is3DLoaded() && IsInPlayersSpace(target, player);
    }

    bool CanCaptureNearPlayer(RE::Actor* target) {
        return IsNearPlayer(target) && !RE::PlayerCharacter::GetSingleton()->IsOnMount();
    }

    RE::Actor* FindLiveTarget() {
        if (auto* pick = RE::CrosshairPickData::GetSingleton()) {
            if (auto* actor = AsActor(pick->GetActiveTarget().get().get())) {
                if (!Stage::Get().IsPortraitClone(actor)) {
                    return actor;
                }
            }
        }
        if (auto* actor = AsActor(RE::Console::GetSelectedRef().get())) {
            if (!Stage::Get().IsPortraitClone(actor)) {
                return actor;
            }
        }
        return ActorWithHeadNearCentre();
    }

    bool CaptureActor(RE::Actor* actor, std::string& error) {
        if (!actor) {
            error = "No follower selected";
            return false;
        }
        if (!CanCaptureNearPlayer(actor)) {
            error = "Follower must be in the same cell or worldspace (dismount first)";
            return false;
        }
        return Stage::Get().Begin(actor, error);
    }

    void CaptureFromPower() {
        auto* ui = RE::UI::GetSingleton();
        if (!ui || ui->GameIsPaused() || ui->IsMenuOpen(RE::Console::MENU_NAME) || ReviewOpen()) {
            return;
        }
        auto& stage = Stage::Get();
        if (stage.Active()) {
            stage.Take();
            return;
        }
        auto* actor = FindLiveTarget();
        if (!actor) {
            Notify("No target for an NFF Adventures portrait");
            return;
        }
        if (!CanCaptureNearPlayer(actor)) {
            Notify("Target must be in the same cell or worldspace (dismount first)");
            return;
        }
        std::string error;
        if (!stage.Begin(actor, error)) {
            Notify(error.empty() ? "Could not open portrait booth" : error);
        }
    }
}
