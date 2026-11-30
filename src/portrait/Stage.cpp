#include "portrait/Stage.h"

#include "Debug.h"
#include "portrait/BodySync.h"
#include "portrait/BoothUi.h"
#include "portrait/Capture.h"
#include "portrait/Stem.h"

namespace nffa::portrait {
    namespace {
        constexpr float kPi = std::numbers::pi_v<float>;
        constexpr float kHeadFill = 0.22F;       // head height as fraction of screen height
        constexpr float kHeadOfBody = 0.12F;     // approximate head size vs actor height
        constexpr float kMinDistance = 48.0F;
        constexpr float kMaxDistance = 280.0F;
        constexpr float kExtraDistance = 22.0F;  // ~1 ft farther from the camera
        constexpr auto kCopy3DTimeout = 5s;

        using UEFlag = RE::UserEvents::USER_EVENT_FLAG;
        // Keep looking so the player can fine-aim with the mouse; lock the rest.
        constexpr auto kLockFlags = static_cast<RE::ControlMap::UEFlag>(
            static_cast<std::uint32_t>(UEFlag::kMovement) | static_cast<std::uint32_t>(UEFlag::kActivate) |
            static_cast<std::uint32_t>(UEFlag::kFighting) | static_cast<std::uint32_t>(UEFlag::kMenu));

        float ActorHeight(RE::Actor* actor) {
            const float height = actor ? actor->GetHeight() : 0.0F;
            return height > 10.0F ? height : 128.0F;
        }

        float TanHalfFovHeight() {
            if (auto* niCamera = RE::Main::WorldRootCamera()) {
                const auto& frustum = niCamera->GetRuntimeData2().viewFrustum;
                if (frustum.fTop > 0.0F) {
                    return frustum.fTop;
                }
            }
            return 0.55F;
        }

        RE::NiPoint3 HeadWorld(RE::Actor* actor) {
            if (!actor) {
                return {};
            }
            if (auto* root = actor->Get3D(false)) {
                static const RE::BSFixedString headName("NPC Head [Head]");
                if (auto* head = root->GetObjectByName(headName)) {
                    return head->world.translate;
                }
            }
            const auto pos = actor->GetPosition();
            return { pos.x, pos.y, pos.z + ActorHeight(actor) * 0.90F };
        }

        Job MakeJob(RE::Actor* actor) {
            const char* rawName = actor ? actor->GetDisplayFullName() : nullptr;
            const auto stem = StemFor(actor);
            return Job{ rawName && rawName[0] ? rawName : "follower", std::wstring(stem.begin(), stem.end()),
                actor ? LegacyStem(actor->GetFormID()) : std::string{}, true };
        }
    }

    Stage& Stage::Get() {
        static Stage stage;
        return stage;
    }

    bool Stage::Begin(RE::Actor* real, std::string& error) {
        if (!real) {
            error = "No follower selected";
            return false;
        }
        if (ReviewOpen()) {
            error = "Finish the current portrait review first";
            return false;
        }
        auto& capture = Capture::Get();
        capture.AbandonIfStuck();
        if (!capture.Hooked()) {
            error = "NFF Adventures portrait is unavailable";
            return false;
        }
        if (capture.Busy()) {
            error = "Portrait capture already in progress";
            return false;
        }
        if (active_) {
            End();
        }

        target_ = RE::NiPointer<RE::Actor>{ real };
        targetId_ = real->GetFormID();
        lastTargetId_ = targetId_;
        copyReady_ = false;
        pose_ = Pose::IdleStand;

        if (!SpawnCopy(real, error)) {
            target_.reset();
            targetId_ = 0;
            return false;
        }

        active_ = true;
        EnterScene();
        ++pumpGen_;
        QueuePump();
        logger::info("Portrait stage begin target={:08X} copy={:08X}", targetId_, copyId_);
        return true;
    }

    void Stage::End() {
        ++pumpGen_;
        if (!active_ && !copy_) {
            FlushDisabledCopies();
            return;
        }
        LeaveScene();
        DeleteCopy();
        FlushDisabledCopies();
        target_.reset();
        targetId_ = 0;
        active_ = false;
        copyReady_ = false;
    }

    void Stage::Abandon() {
        End();
        lastTargetId_ = 0;
    }

    void Stage::OnSave() { End(); }

    void Stage::QueuePump() {
        const auto gen = pumpGen_;
        SKSE::GetTaskInterface()->AddTask([this, gen] {
            if (gen != pumpGen_ || !active_) {
                return;
            }
            Pump();
            if (active_ && !copyReady_ && gen == pumpGen_) {
                QueuePump();
            }
        });
    }

    void Stage::Pump() {
        if (!active_ || copyReady_) {
            return;
        }
        if (EnsureCopy3D()) {
            OnCopyReady();
            return;
        }
        if (std::chrono::steady_clock::now() - copyRequestedAt_ > kCopy3DTimeout) {
            FailCopy("clone 3D timed out");
        }
    }

    bool Stage::SpawnCopy(RE::Actor* target, std::string& error) {
        auto* base = target->GetActorBase();
        if (!base) {
            error = "Target has no actor base";
            return false;
        }

        const auto placed = target->PlaceObjectAtMe(base, false);
        auto* copy = placed ? placed->As<RE::Actor>() : nullptr;
        if (!copy) {
            error = "Could not spawn portrait clone";
            return false;
        }

        copyId_ = copy->GetFormID();
        copy_ = RE::NiPointer<RE::Actor>{ copy };
        copyRequestedAt_ = std::chrono::steady_clock::now();
        copyReady_ = false;

        ForceFadeVisible(copy);
        copy->EnableAI(false);
        copy->SetCollision(false);
        copy->SetScale(static_cast<float>(target->GetReferenceRuntimeData().refScale) / 100.0F);
        SyncCloneBody(target, copy);
        CopyWornArmor(target, copy);
        PlaceCopyInFront(copy);
        EnsureCopy3D();
        return true;
    }

    void Stage::ForceFadeVisible(RE::Actor* copy) {
        if (!copy) {
            return;
        }
        if (auto* process = copy->GetActorRuntimeData().currentProcess; process && process->high) {
            process->high->fadeState = RE::HighProcessData::FADE_STATE::kNormal;
            process->high->fadeAlpha = 1.0F;
        }
    }

    bool Stage::EnsureCopy3D() {
        auto* copy = copy_.get();
        if (!copy || copy->IsDeleted()) {
            return false;
        }
        if (copy->Is3DLoaded() && copy->Get3D(false)) {
            return true;
        }
        copy->Load3D(false);
        ForceFadeVisible(copy);
        if (copy->Is3DLoaded()) {
            copy->Update3DModel();
            ForceFadeVisible(copy);
        }
        return copy->Is3DLoaded() && copy->Get3D(false) != nullptr;
    }

    void Stage::OnCopyReady() {
        auto* copy = copy_.get();
        auto* target = target_.get();
        if (!copy || !target) {
            return;
        }
        ForceFadeVisible(copy);
        SyncCloneBody(target, copy);
        CopyWornArmor(target, copy);
        PlaceCopyInFront(copy);
        ApplyPose();
        HideOthers();
        FrameFace();
        copyReady_ = true;
        const char* rawName = target->GetDisplayFullName();
        ShowHints(rawName && rawName[0] ? rawName : "");
        logger::info("Portrait stage: copy {:08X} ready", copyId_);
    }

    void Stage::FailCopy(const char* reason) {
        logger::warn("Portrait stage: {}", reason);
        Notify(std::format("Portrait booth failed: {}", reason));
        End();
    }

    void Stage::PlaceCopyInFront(RE::Actor* copy) {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!copy || !player) {
            return;
        }
        const float height = ActorHeight(copy);
        const float headSize = height * kHeadOfBody;
        const float tanHalf = TanHalfFovHeight();
        float distance = (headSize * 0.5F) / std::max(0.05F, kHeadFill * tanHalf);
        distance += kExtraDistance;
        distance = std::clamp(distance, kMinDistance, kMaxDistance);

        const float yaw = player->GetAngleZ();
        const RE::NiPoint3 forward{ std::sin(yaw), std::cos(yaw), 0.0F };
        const auto playerPos = player->GetPosition();
        // Put the clone's feet so the head sits near eye height for a near-zero pitch.
        const float eyeZ = playerPos.z + ActorHeight(player) * 0.90F;
        const float footZ = eyeZ - height * 0.90F;
        RE::NiPoint3 pos = playerPos + forward * distance;
        pos.z = footZ;
        copy->SetPosition(pos, true);
        copy->SetHeading(std::remainder(yaw + kPi, 2.0F * kPi));
        if (copy->Is3DLoaded()) {
            copy->Update3DPosition(true);
        }
    }

    void Stage::CopyWornArmor(RE::Actor* from, RE::Actor* to) {
        if (!from || !to) {
            return;
        }
        auto* mgr = RE::ActorEquipManager::GetSingleton();
        if (!mgr) {
            return;
        }
        using Slot = RE::BGSBipedObjectForm::BipedObjectSlot;
        std::unordered_set<RE::FormID> seen;
        for (std::uint32_t bit = 0; bit < 32; ++bit) {
            const auto slot = static_cast<Slot>(1u << bit);
            auto* armor = from->GetWornArmor(slot);
            if (!armor || !seen.insert(armor->GetFormID()).second) {
                continue;
            }
            const auto counts = to->GetInventoryCounts();
            if (const auto it = counts.find(armor); it == counts.end() || it->second < 1) {
                to->AddObjectToContainer(armor, nullptr, 1, nullptr);
            }
            mgr->EquipObject(to, armor, nullptr, 1, nullptr, false, true, false, true);
        }
    }

    void Stage::SetPose(Pose pose) {
        pose_ = pose;
        if (copyReady_) {
            ApplyPose();
        }
    }

    void Stage::ApplyPose() {
        auto* copy = copy_.get();
        if (!copy) {
            return;
        }
        // IdleStand: AI already off. Future poses: play Idle.* / furniture anims on the clone here.
        switch (pose_) {
        case Pose::IdleStand:
        default:
            copy->EnableAI(false);
            break;
        }
    }

    void Stage::FrameFace() {
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* copy = copy_.get();
        auto* camera = RE::PlayerCamera::GetSingleton();
        if (!player || !copy || !camera) {
            return;
        }
        if (!camera->IsInFirstPerson()) {
            wasFirstPerson_ = false;
            camera->ForceFirstPerson();
        } else {
            wasFirstPerson_ = true;
        }

        const auto eye = player->GetPosition() + RE::NiPoint3{ 0.0F, 0.0F, ActorHeight(player) * 0.90F };
        const auto head = HeadWorld(copy);
        const auto delta = head - eye;
        const float horiz = std::hypot(delta.x, delta.y);
        if (horiz > 1.0F) {
            // Skyrim angles: X = pitch, Z = yaw.
            player->SetAngle(RE::NiPoint3{ -std::atan2(delta.z, horiz), 0.0F, std::atan2(delta.x, delta.y) });
        }
        camera->Update();
    }

    void Stage::EnterScene() {
        LockControls(true);
        if (auto* ui = RE::UI::GetSingleton()) {
            if (auto hud = ui->GetMenu(RE::HUDMenu::MENU_NAME); hud && hud->uiMovie && hud->uiMovie->GetVisible()) {
                hud->uiMovie->SetVisible(false);
            }
        }
    }

    void Stage::LeaveScene() {
        HideHints();
        ShowHidden();
        LockControls(false);
        if (auto* ui = RE::UI::GetSingleton()) {
            if (auto hud = ui->GetMenu(RE::HUDMenu::MENU_NAME); hud && hud->uiMovie) {
                hud->uiMovie->SetVisible(true);
            }
        }
        if (auto* camera = RE::PlayerCamera::GetSingleton(); camera && !wasFirstPerson_ && camera->IsInFirstPerson()) {
            camera->ForceThirdPerson();
        }
        wasFirstPerson_ = false;
    }

    void Stage::HideOthers() {
        ShowHidden();
        const auto hide = [&](RE::Actor* actor) {
            if (!actor || actor == copy_.get() || !actor->Is3DLoaded()) {
                return;
            }
            if (auto* object = actor->Get3D(); object && !object->GetAppCulled()) {
                object->SetAppCulled(true);
                hidden_.emplace_back(object);
            }
        };

        if (auto* player = RE::PlayerCharacter::GetSingleton()) {
            if (auto* body = player->Get3D(false)) {
                body->SetAppCulled(true);
                hidden_.emplace_back(body);
            }
            // First-person arms / equipped geom.
            if (auto* fp = player->Get3D(true); fp && fp != player->Get3D(false)) {
                fp->SetAppCulled(true);
                hidden_.emplace_back(fp);
            }
        }
        if (auto* lists = RE::ProcessLists::GetSingleton()) {
            for (const auto& handle : lists->highActorHandles) {
                hide(handle.get().get());
            }
        }
        // Real target may be mid/low process — cull explicitly.
        hide(target_.get());
    }

    void Stage::ShowHidden() {
        for (const auto& object : hidden_) {
            if (object) {
                object->SetAppCulled(false);
            }
        }
        hidden_.clear();
    }

    void Stage::LockControls(bool on) {
        auto* map = RE::ControlMap::GetSingleton();
        if (!map) {
            return;
        }
        if (on && !controlsLocked_) {
            map->ToggleControls(kLockFlags, false, true);
            controlsLocked_ = true;
        } else if (!on && controlsLocked_) {
            map->ToggleControls(kLockFlags, true, false);
            controlsLocked_ = false;
        }
    }

    void Stage::DeleteCopy() {
        auto copy = std::move(copy_);
        copyId_ = 0;
        copyReady_ = false;
        if (!copy) {
            return;
        }
        disabledCopies_.push_back(copy);
        SKSE::GetTaskInterface()->AddTask([this, copy = std::move(copy)]() mutable {
            if (!copy || copy->IsDeleted()) {
                return;
            }
            const auto id = copy->GetFormID();
            copy->Disable();
            logger::info("Portrait stage: disabled copy {:08X}", id);
            SKSE::GetTaskInterface()->AddTask([this, copy = std::move(copy)]() mutable {
                if (!copy || copy->IsDeleted()) {
                    std::erase_if(disabledCopies_, [&](const auto& p) { return p.get() == copy.get(); });
                    return;
                }
                const auto id = copy->GetFormID();
                copy->SetDelete(true);
                logger::info("Portrait stage: deleted copy {:08X}", id);
                std::erase_if(disabledCopies_, [&](const auto& p) { return p.get() == copy.get(); });
            });
        });
    }

    void Stage::FlushDisabledCopies() {
        SKSE::GetTaskInterface()->AddTask([this] {
            SKSE::GetTaskInterface()->AddTask([this] {
                for (auto& copy : disabledCopies_) {
                    if (copy && !copy->IsDeleted()) {
                        copy->Disable();
                        copy->SetDelete(true);
                    }
                }
                disabledCopies_.clear();
            });
        });
    }

    bool Stage::Take() {
        if (!Ready()) {
            if (active_) {
                Notify("Portrait clone is still loading");
            }
            return false;
        }
        auto* target = target_.get();
        if (!target) {
            Notify("Portrait target is gone");
            End();
            return false;
        }
        auto& capture = Capture::Get();
        capture.AbandonIfStuck();
        if (!capture.Hooked() || capture.Busy()) {
            return false;
        }
        // Keep the clone visible through the Present grab; Capture ends the stage after the frame.
        if (!capture.Request(MakeJob(target))) {
            Notify("Could not start portrait capture");
            return false;
        }
        return true;
    }

    void Stage::Quit() {
        if (!active_) {
            return;
        }
        End();
        Notify("Portrait cancelled");
    }
}
