#include "portrait/Booth.h"

#include "Debug.h"
#include "portrait/BodySync.h"

#include <cmath>
#include <mutex>
#include <unordered_map>

namespace nffa::portrait {
    namespace {
        constexpr float kPi = std::numbers::pi_v<float>;
        constexpr float kBodyFill = 0.85F;
        // Slightly above mid-body so the default frame sits a bit higher.
        constexpr float kBodyMiddle = 0.55F;
        constexpr float kMaxOccluderSize = 2.5F;
        constexpr float kMinPitch = -0.25F;
        constexpr float kMaxPitch = 1.3F;
        constexpr float kOrbitPerScreen = kPi;
        constexpr float kPitchPerScreen = kPi * 0.75F;
        constexpr float kEaseRate = 12.0F;
        constexpr float kMinZoom = 0.35F;
        constexpr float kMaxZoom = 1.5F;
        constexpr float kZoomStep = 0.08F;
        constexpr std::int64_t kDeletedCopyMs = 5000;
        constexpr std::int64_t kDisabledCopyDeleteMs = 1000;
        // Menu pause delays 3D attach; wait before giving up on the clone.
        constexpr auto kCopy3DTimeout = std::chrono::seconds{5};
        // OBody often assigns presets shortly after a new temp actor loads — re-sync once past that window.
        constexpr auto kBodyResyncDelay = std::chrono::milliseconds{400};
        // In-memory only: clone FormID -> its actor base FormID, so Cancel/menu-close leaks can be swept on
        // save/load. Not persisted on the ref. The base is checked on sweep so a stale ID (a temp FormID reused
        // after a load) is never mistaken for a clone.
        std::mutex g_cloneLock;
        std::unordered_map<RE::FormID, RE::FormID> g_clones;

        std::int64_t NowMs() {
            return std::chrono::duration_cast<std::chrono::milliseconds>(
                       std::chrono::steady_clock::now().time_since_epoch())
                .count();
        }

        float ActorHeight(RE::Actor* actor) {
            const float height = actor->GetHeight();
            return height > 10.0F ? height : 128.0F;
        }

        struct FOV {
            float tanHalfWidth = 0.9F;
            float tanHalfHeight = 0.55F;
        };

        FOV FieldOfView() {
            FOV fov;
            if (auto* niCamera = RE::Main::WorldRootCamera()) {
                const auto& frustum = niCamera->GetRuntimeData2().viewFrustum;
                if (frustum.fRight > 0.0F) {
                    fov.tanHalfWidth = frustum.fRight;
                }
                if (frustum.fTop > 0.0F) {
                    fov.tanHalfHeight = frustum.fTop;
                }
            }
            return fov;
        }

        RE::FreeCameraState* GetActiveFreeCameraState(RE::PlayerCamera* camera) {
            if (!camera || REL::Module::IsVR() || !camera->IsInFreeCameraMode()) {
                return nullptr;
            }
            return static_cast<RE::FreeCameraState*>(camera->currentState.get());
        }

        RE::ThirdPersonState* GetActiveThirdPersonState(RE::PlayerCamera* camera) {
            if (!camera || !camera->currentState) {
                return nullptr;
            }
            const auto state = camera->currentState->id;
            if (state != RE::CameraState::kThirdPerson && state != RE::CameraState::kMount) {
                return nullptr;
            }
            return static_cast<RE::ThirdPersonState*>(camera->currentState.get());
        }

        void ToggleFreeCamera(RE::PlayerCamera* camera) {
            auto& mainData = RE::Main::GetSingleton()->GetRuntimeData();
            const bool frozen = mainData.freezeTime;
            camera->ToggleFreeCameraMode(false);
            mainData.freezeTime = frozen;
        }

        RE::NiPoint3 Direction(float yaw, float pitch) {
            return {std::sin(yaw) * std::cos(pitch), std::cos(yaw) * std::cos(pitch), -std::sin(pitch)};
        }

        template <class OnHit>
        void ForEachHit(RE::bhkWorld* world, RE::NiPoint3 from, const RE::NiPoint3& to, OnHit&& onHit) {
            const float scale = RE::bhkWorld::GetWorldScale();
            for (int i = 0; i < 8; ++i) {
                const auto segment = to - from;
                const float length = segment.Length();
                if (length < 1.0F) {
                    return;
                }
                RE::bhkPickData pick{};
                pick.rayInput.from = RE::hkVector4{from * scale};
                pick.rayInput.to = RE::hkVector4{to * scale};
                pick.rayInput.filterInfo.SetCollisionLayer(RE::COL_LAYER::kLOS);
                world->PickObject(pick);
                if (!pick.rayOutput.HasHit()) {
                    return;
                }
                const auto* collidable = pick.rayOutput.rootCollidable;
                if (!onHit(collidable ? RE::TESHavokUtilities::FindCollidableRef(*collidable) : nullptr)) {
                    return;
                }
                from = from + segment * pick.rayOutput.hitFraction + segment * (4.0F / length);
            }
        }

        bool IsClear(RE::bhkWorld* world, const RE::NiPoint3& from, const RE::NiPoint3& to) {
            bool clear = true;
            ForEachHit(world, from, to, [&](RE::TESObjectREFR* ref) {
                if (ref && ref->As<RE::Actor>()) {
                    return true;
                }
                clear = false;
                return false;
            });
            return clear;
        }

        bool IsInPlayersSpace(const RE::Actor* actor, const RE::PlayerCharacter* player) {
            const auto* worldspace = actor->GetWorldspace();
            if (worldspace != player->GetWorldspace()) {
                return false;
            }
            return worldspace || actor->GetParentCell() == player->GetParentCell();
        }
    }  // namespace

    Booth& Booth::Get() {
        static Booth s;
        return s;
    }

    bool Booth::CanBringToPlayer(const RE::Actor* target) const {
        const auto* player = RE::PlayerCharacter::GetSingleton();
        return target && player && target != player && !player->IsOnMount() && IsInPlayersSpace(target, player);
    }

    bool Booth::active() const {
        std::lock_guard lock{lock_};
        return copy_ != nullptr || sceneActive_;
    }

    bool Booth::presented() const {
        std::lock_guard lock{lock_};
        return presented_;
    }

    bool Booth::ready() const {
        std::lock_guard lock{lock_};
        return copyReady_ && copy_ != nullptr;
    }

    RE::Actor* Booth::CopyActor() const {
        std::lock_guard lock{lock_};
        return copy_.get();
    }

    bool Booth::IsCopy(RE::FormID id) const {
        if (id == 0) {
            return false;
        }
        if (id == copyId_.load()) {
            return true;
        }
        return id == deletedCopyId_.load() && NowMs() - deletedCopyAt_.load() < kDeletedCopyMs;
    }

    bool Booth::IsAnyCopy(const RE::Actor* actor) const {
        if (!actor) {
            return false;
        }
        if (IsCopy(actor->GetFormID())) {
            return true;
        }
        std::lock_guard lock{lock_};
        return std::ranges::any_of(disabledCopies_,
                                   [actor](const auto& disabled) { return disabled.first.get() == actor; });
    }

    bool Booth::Begin(RE::Actor* target, std::string& error) {
        std::lock_guard lock{lock_};
        End();
        failed_ = false;
        copyReady_ = false;

        if (!target || !target->Is3DLoaded()) {
            error = "Target 3D is not loaded";
            return false;
        }
        if (!CanBringToPlayer(target)) {
            error = "NPC must be in the same cell/worldspace (dismount first)";
            return false;
        }

        target_ = RE::NiPointer<RE::Actor>{target};
        targetId_ = target->GetFormID();

        if (!SpawnCopy(target, error)) {
            target_.reset();
            targetId_ = 0;
            return false;
        }

        // Scene/camera wait until the copy's 3D exists — Update() drives OnCopyReady.
        EnterScene();
        lastEase_ = std::chrono::steady_clock::now();
        if (EnsureCopy3D()) {
            OnCopyReady();
        } else {
            logger::info("Booth: waiting for copy {:08X} 3D", copyId_.load());
        }
        logger::info("Booth begin target={:08X} copy={:08X}", targetId_.load(), copyId_.load());
        return true;
    }

    void Booth::End() {
        std::lock_guard lock{lock_};
        LeaveScene();
        DeleteCopy();
        // Cancel / menu-close stop TickPreview, so Update() never finishes the soft delete.
        FlushDisabledCopies();
        target_.reset();
        targetId_ = 0;
        root_.reset();
    }

    void Booth::Abandon() {
        std::lock_guard lock{lock_};
        // Skip camera restore mid-load; still unhide and drop copy refs.
        RemoveFaceLight();  // always: LeaveScene (which normally removes it) is skipped here
        ShowAll(hiddenActors_);
        ShowAll(hiddenOccluders_);
        RestoreBlur();
        RestoreHUD();
        if (frozeTime_) {
            if (auto* main = RE::Main::GetSingleton()) {
                main->GetRuntimeData().freezeTime = false;
            }
            frozeTime_ = false;
        }
        sceneActive_ = false;
        presented_ = false;
        framingAvailable_ = false;
        cameraBackup_.reset();
        DeleteCopy();
        FlushDisabledCopies();
        target_.reset();
        targetId_ = 0;
        root_.reset();
        SweepMarkedClones();
    }

    void Booth::OnSave() {
        std::lock_guard lock{lock_};
        End();
        // End already queued a flush; sweep any clone that leaked into a prior save.
        SweepMarkedClones();
    }

    bool Booth::SpawnCopy(RE::Actor* target, std::string& error) {
        auto* base = target->GetActorBase();
        if (!base) {
            error = "Target has no actor base";
            return false;
        }

        DeleteDisabledCopies(false);

        const auto placed = target->PlaceObjectAtMe(base, false);
        auto* copy = placed ? placed->As<RE::Actor>() : nullptr;
        if (!copy) {
            error = "Could not spawn preview clone";
            return false;
        }

        copyId_ = copy->GetFormID();
        copy_ = RE::NiPointer<RE::Actor>{copy};
        copyRequestedAt_ = std::chrono::steady_clock::now();
        copyReady_ = false;
        bodyResynced_ = false;
        failed_ = false;

        ForceFadeVisible(copy);
        copy->EnableAI(false);
        copy->SetCollision(false);
        copy->SetScale(static_cast<float>(target->GetReferenceRuntimeData().refScale) / 100.0F);
        // Morphs before 3D attach so RaceMenu/OBody shape the mesh as it builds (same as OBody's own preview).
        SyncCloneBody(target, copy);
        MarkClone(copy);
        PlaceCopyAtPlayer(copy);
        EnsureCopy3D();

        if (auto* root = copy->Get3D(false)) {
            root_ = RE::NiPointer<RE::NiAVObject>{root};
        }

        NFFA_DEBUG("Booth spawned copy {:08X} of {:08X} 3D={}", copyId_.load(), target->GetFormID(),
                 copy->Is3DLoaded());
        return true;
    }

    void Booth::ForceFadeVisible(RE::Actor* copy) {
        if (!copy) {
            return;
        }
        // Menu pause freezes time; new actors would stay invisible without forcing fade.
        if (auto* process = copy->GetActorRuntimeData().currentProcess; process && process->high) {
            process->high->fadeState = RE::HighProcessData::FADE_STATE::kNormal;
            process->high->fadeAlpha = 1.0F;
        } else {
            logger::warn("Booth: copy {:08X} has no high process; may stay invisible", copy->GetFormID());
        }
    }

    bool Booth::EnsureCopy3D() {
        auto* copy = copy_.get();
        if (!copy || copy->IsDeleted()) {
            return false;
        }
        if (copy->Is3DLoaded() && copy->Get3D(false)) {
            return true;
        }

        // Nudge a sync load; with the menu unpaused, background attach usually finishes on its own.
        copy->Load3D(false);
        ForceFadeVisible(copy);
        if (copy->Is3DLoaded()) {
            copy->Update3DModel();
            ForceFadeVisible(copy);
        }
        return copy->Is3DLoaded() && copy->Get3D(false) != nullptr;
    }

    void Booth::OnCopyReady() {
        auto* copy = copy_.get();
        if (!copy) {
            return;
        }
        ForceFadeVisible(copy);
        PlaceCopyAtPlayer(copy);
        // Re-apply after 3D exists; also covers OBody first-load racing the spawn copy.
        if (auto* target = target_.get()) {
            SyncCloneBody(target, copy);
        }
        root_ = RE::NiPointer<RE::NiAVObject>{copy->Get3D(false)};
        copyReady_ = true;
        copyReadyAt_ = std::chrono::steady_clock::now();
        bodyResynced_ = false;
        AttachFaceLight();
        Present(false);
        logger::info("Booth: copy {:08X} 3D ready, presenting", copyId_.load());
    }

    void Booth::FailCopy(const char* reason) {
        logger::warn("Booth: {}", reason);
        failed_ = true;
        copyReady_ = false;
        // Drop the clone but leave scene teardown to Session fallback / End.
        LeaveScene();
        DeleteCopy();
        root_.reset();
    }

    void Booth::PlaceCopyAtPlayer(RE::Actor* copy) {
        const auto* player = RE::PlayerCharacter::GetSingleton();
        if (!copy || !player) {
            return;
        }
        copy->SetPosition(player->GetPosition(), true);
        copy->SetHeading(std::remainder(player->GetAngleZ() + kPi, 2.0F * kPi));
        if (copy->Is3DLoaded()) {
            copy->Update3DPosition(true);
        }
    }

    void Booth::MarkClone(RE::Actor* copy) {
        if (!copy) {
            return;
        }
        auto* base = copy->GetActorBase();
        std::lock_guard guard{g_cloneLock};
        g_clones[copy->GetFormID()] = base ? base->GetFormID() : 0;
    }

    void Booth::UnmarkClone(RE::Actor* copy) {
        if (!copy) {
            return;
        }
        std::lock_guard guard{g_cloneLock};
        g_clones.erase(copy->GetFormID());
    }

    void Booth::SweepMarkedClones() {
        std::unordered_map<RE::FormID, RE::FormID> marked;
        {
            std::lock_guard guard{g_cloneLock};
            marked.swap(g_clones);
        }
        std::size_t swept = 0;
        for (const auto& [id, baseId] : marked) {
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(id);
            if (!actor || actor->IsDeleted() || actor->IsPlayerRef()) {
                continue;
            }
            const auto* base = actor->GetActorBase();
            if (!base || base->GetFormID() != baseId) {
                continue;  // a different actor now owns this temp FormID
            }
            actor->Disable();
            actor->SetDelete(true);
            std::erase_if(disabledCopies_, [&](const auto& disabled) { return disabled.first.get() == actor; });
            ++swept;
        }
        if (swept > 0) {
            logger::info("Booth: swept {} marked clone(s)", swept);
        }
    }

    void Booth::DeleteCopy() {
        ++copyRequest_;
        auto copy = std::move(copy_);
        if (copy) {
            deletedCopyAt_ = NowMs();
            deletedCopyId_ = copy->GetFormID();
            // Track immediately so End/Abandon/OnSave can SetDelete even if Disable is still queued.
            disabledCopies_.emplace_back(copy, NowMs());
        }
        ResetCopyState();
        if (!copy) {
            return;
        }

        SKSE::GetTaskInterface()->AddTask([this, copy = std::move(copy)]() mutable {
            std::lock_guard lock{lock_};
            if (!copy || copy->IsDeleted()) {
                return;
            }
            UnmarkClone(copy.get());
            copy->Disable();
            deletedCopyAt_ = NowMs();
            logger::info("Booth: disabled copy {:08X}", copy->GetFormID());
            // Hard-delete on the next task so Cancel/menu-close do not need Update().
            SKSE::GetTaskInterface()->AddTask([this, copy = std::move(copy)]() mutable {
                std::lock_guard lock{lock_};
                if (!copy || copy->IsDeleted()) {
                    std::erase_if(disabledCopies_,
                                  [&](const auto& disabled) { return disabled.first.get() == copy.get(); });
                    return;
                }
                const auto id = copy->GetFormID();
                copy->SetDelete(true);
                logger::info("Booth: deleted copy {:08X}", id);
                std::erase_if(disabledCopies_,
                              [&](const auto& disabled) { return disabled.first.get() == copy.get(); });
            });
        });
    }

    void Booth::FlushDisabledCopies() {
        SKSE::GetTaskInterface()->AddTask([this] {
            // Run after DeleteCopy's Disable task (FIFO) so SetDelete sees a disabled ref.
            SKSE::GetTaskInterface()->AddTask([this] {
                std::lock_guard lock{lock_};
                DeleteDisabledCopies(true);
            });
        });
    }

    void Booth::DeleteDisabledCopies(bool all) {
        const auto now = NowMs();
        const auto deleted = std::erase_if(disabledCopies_, [&](const auto& disabled) {
            const auto& [copy, disabledAt] = disabled;
            if (!all && now - disabledAt < kDisabledCopyDeleteMs) {
                return false;
            }
            if (copy && !copy->IsDeleted()) {
                UnmarkClone(copy.get());
                copy->Disable();
                copy->SetDelete(true);
            }
            return true;
        });
        if (deleted > 0) {
            logger::info("Booth: deleted {} disabled {}", deleted, deleted == 1 ? "copy" : "copies");
        }
    }

    void Booth::ResetCopyState() {
        copyId_ = 0;
        copy_.reset();
        copyReady_ = false;
        bodyResynced_ = false;
    }

    void Booth::EnterScene() {
        sceneActive_ = true;
        auto* camera = RE::PlayerCamera::GetSingleton();
        framingAvailable_ = camera && !REL::Module::IsVR();

        if (framingAvailable_) {
            cameraBackup_.emplace();
            if (const auto* state = GetActiveFreeCameraState(camera)) {
                cameraBackup_->translation = state->translation;
                cameraBackup_->rotation = state->rotation;
            } else {
                if (const auto* thirdPerson = GetActiveThirdPersonState(camera)) {
                    cameraBackup_->thirdPerson =
                        ThirdPersonBackup{camera->currentState->id, thirdPerson->freeRotation,
                                          thirdPerson->freeRotationEnabled};
                }
                ToggleFreeCamera(camera);
                cameraBackup_->switched = true;
            }
        }

        // Leave time running — the clone has AI off; freeze blocked 3D attach under menu pause.

        if (auto* ui = RE::UI::GetSingleton()) {
            if (auto hud = ui->GetMenu(RE::HUDMenu::MENU_NAME); hud && hud->uiMovie && hud->uiMovie->GetVisible()) {
                hud->uiMovie->SetVisible(false);
                hiddenHUD_ = std::move(hud);
            }
        }
    }

    void Booth::RestoreBlur() {
        if (!removedBlur_) {
            return;
        }
        removedBlur_ = false;
        if (auto* blurManager = RE::UIBlurManager::GetSingleton()) {
            blurManager->IncrementBlurCount();
        }
    }

    void Booth::RestoreHUD() {
        if (hiddenHUD_ && hiddenHUD_->uiMovie) {
            hiddenHUD_->uiMovie->SetVisible(true);
        }
        hiddenHUD_.reset();
    }

    void Booth::LeaveScene() {
        if (!sceneActive_) {
            return;
        }
        RemoveFaceLight();
        ShowAll(hiddenActors_);
        ShowAll(hiddenOccluders_);
        RestoreCamera();
        RestoreBlur();
        RestoreHUD();
        if (frozeTime_) {
            RE::Main::GetSingleton()->GetRuntimeData().freezeTime = false;
            frozeTime_ = false;
        }
        sceneActive_ = false;
        presented_ = false;
        framingAvailable_ = false;
        cameraBackup_.reset();
        mouseTracking_ = false;
    }

    void Booth::AttachFaceLight() {
        RemoveFaceLight();
        auto* copy = copy_.get();
        auto* data = RE::TESDataHandler::GetSingleton();
        auto* lightBase = data ? data->LookupForm<RE::TESObjectLIGH>(0x1CBB3, "Skyrim.esm") : nullptr;  // MagLight
        if (!copy || !lightBase) {
            return;
        }
        const auto placed = copy->PlaceObjectAtMe(lightBase, false);
        if (!placed) {
            return;
        }
        faceLight_ = RE::NiPointer<RE::TESObjectREFR>{placed.get()};
        auto pos = copy->GetPosition();
        const float h = ActorHeight(copy);
        const float yaw = copy->GetAngleZ();
        pos.z += h * 0.92f;
        pos.x += std::sin(yaw) * 40.0f;
        pos.y += std::cos(yaw) * 40.0f;
        placed->SetPosition(pos);
        logger::info("Booth: face light placed");
    }

    void Booth::RemoveFaceLight() {
        if (!faceLight_) {
            return;
        }
        if (!faceLight_->IsDeleted()) {
            faceLight_->Disable();
            faceLight_->SetDelete(true);
        }
        faceLight_.reset();
    }

    void Booth::HandleCameraInput() {
        Update();
        if (!presented()) {
            return;
        }
        const auto screen = RE::BSGraphics::Renderer::GetScreenSize();
        const float h = screen.height > 1 ? static_cast<float>(screen.height) : 1080.0f;

        POINT pt{};
        GetCursorPos(&pt);
        if (!mouseTracking_) {
            lastMouseX_ = pt.x;
            lastMouseY_ = pt.y;
            mouseTracking_ = true;
            return;
        }
        const float across = static_cast<float>(pt.x - lastMouseX_) / h;
        const float down = static_cast<float>(pt.y - lastMouseY_) / h;
        lastMouseX_ = pt.x;
        lastMouseY_ = pt.y;

        const bool lmb = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
        const bool rmb = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
        const bool mmb = (GetAsyncKeyState(VK_MBUTTON) & 0x8000) != 0;
        if (lmb && rmb) {
            Height(down);
        } else if (rmb) {
            Orbit(across, down);
        }
        if (mmb) {
            Pan(across, down);
        }
        // Keyboard zoom (mouse wheel is awkward without ImGui)
        if (GetAsyncKeyState(VK_OEM_PLUS) & 0x8000 || GetAsyncKeyState(VK_ADD) & 0x8000) {
            Zoom(1.0f);
        }
        if (GetAsyncKeyState(VK_OEM_MINUS) & 0x8000 || GetAsyncKeyState(VK_SUBTRACT) & 0x8000) {
            Zoom(-1.0f);
        }
        if (GetAsyncKeyState('0') & 0x8000) {
            ResetView();
        }
    }

    void Booth::Present(bool keepView) {
        if (!copy_ || !framingAvailable_) {
            return;
        }
        if (!GetActiveFreeCameraState(RE::PlayerCamera::GetSingleton())) {
            presented_ = false;
            return;
        }

        const bool wasPresented = presented_;
        presented_ = true;
        root_ = RE::NiPointer<RE::NiAVObject>{copy_->Get3D(false)};
        HideOtherActors();

        if (!keepView || !wasPresented) {
            ChooseView();
        }
        ApplyFraming();
    }

    void Booth::HideOtherActors() {
        ShowAll(hiddenActors_);

        const auto hide = [&](RE::Actor* actor) {
            if (!actor || actor == copy_.get() || !actor->Is3DLoaded()) {
                return;
            }
            if (auto* object = actor->Get3D(); object && !object->GetAppCulled()) {
                object->SetAppCulled(true);
                hiddenActors_.emplace_back(object);
            }
        };

        if (auto* player = RE::PlayerCharacter::GetSingleton(); player != copy_.get()) {
            if (auto* body = player->Get3D(false)) {
                body->SetAppCulled(true);
                hiddenActors_.emplace_back(body);
                RE::BSVisit::TraverseScenegraphGeometries(body, [&](RE::BSGeometry* geometry) {
                    if (!geometry->GetAppCulled()) {
                        geometry->SetAppCulled(true);
                        hiddenActors_.emplace_back(geometry);
                    }
                    return RE::BSVisit::BSVisitControl::kContinue;
                });
            }
        }
        if (auto* processLists = RE::ProcessLists::GetSingleton()) {
            for (const auto& handle : processLists->highActorHandles) {
                hide(handle.get().get());
            }
        }
    }

    void Booth::UpdateOccluders(const RE::NiPoint3& cameraPosition) {
        auto* actor = copy_.get();
        if (!actor) {
            return;
        }
        auto* cell = actor->GetParentCell();
        auto* world = cell ? cell->GetbhkWorld() : nullptr;
        if (!world) {
            return;
        }

        std::vector<RE::NiAVObject*> inTheWay;
        const auto origin = actor->GetPosition();
        const float height = ActorHeight(actor);
        for (const float part : {0.2F, 0.35F, 0.5F, 0.65F, 0.85F}) {
            const RE::NiPoint3 to{origin.x, origin.y, origin.z + height * part};
            ForEachHit(world, cameraPosition, to, [&](RE::TESObjectREFR* ref) {
                if (!ref) {
                    return true;
                }
                if (ref == actor) {
                    return false;
                }
                if (ref->As<RE::Actor>()) {
                    return true;
                }
                auto* object = ref->Get3D();
                if (object && object->worldBound.radius > height * kMaxOccluderSize) {
                    return true;
                }
                if (object && !std::ranges::contains(inTheWay, object)) {
                    inTheWay.push_back(object);
                }
                return true;
            });
        }

        std::vector<RE::NiPointer<RE::NiAVObject>> hidden;
        for (auto& object : hiddenOccluders_) {
            if (std::ranges::contains(inTheWay, object.get())) {
                hidden.push_back(std::move(object));
            } else {
                object->SetAppCulled(false);
            }
        }
        for (auto* object : inTheWay) {
            if (object->GetAppCulled()) {
                continue;
            }
            object->SetAppCulled(true);
            hidden.emplace_back(object);
        }
        hiddenOccluders_ = std::move(hidden);
    }

    void Booth::ShowAll(std::vector<RE::NiPointer<RE::NiAVObject>>& hidden) {
        for (const auto& object : hidden) {
            if (object) {
                object->SetAppCulled(false);
            }
        }
        hidden.clear();
    }

    void Booth::ChooseView() {
        View chosen{};
        auto* actor = copy_.get();
        if (!actor) {
            defaultView_ = targetView_ = view_ = chosen;
            return;
        }
        auto* cell = actor->GetParentCell();
        if (auto* world = cell ? cell->GetbhkWorld() : nullptr) {
            const auto origin = actor->GetPosition();
            const RE::NiPoint3 middle{origin.x, origin.y, origin.z + ActorHeight(actor) * kBodyMiddle};
            bool found = false;
            for (const float zoom : {1.0F, 0.75F, 0.55F}) {
                View candidate{};
                candidate.zoom = zoom;
                for (const float degrees :
                     {0.0F, 30.0F, -30.0F, 60.0F, -60.0F, 90.0F, -90.0F, 120.0F, -120.0F, 150.0F, -150.0F, 180.0F}) {
                    candidate.orbit = kPi + degrees * kPi / 180.0F;
                    if (IsClear(world, middle, CameraPosition(candidate))) {
                        chosen = candidate;
                        found = true;
                        break;
                    }
                }
                if (found) {
                    break;
                }
            }
        }
        defaultView_ = targetView_ = view_ = chosen;
    }

    Booth::Framing Booth::ComputeFraming(const View& view) const {
        const float height = ActorHeight(copy_.get());
        const auto fov = FieldOfView();
        const float distance = height * 0.5F / (kBodyFill * fov.tanHalfHeight) * view.zoom;
        return {
            .distance = distance,
            .offset = {-screenPosition_ * fov.tanHalfWidth * distance + view.panRight, 0.0F, view.panUp},
        };
    }

    float Booth::CameraYaw(const View& view) const {
        return copy_->GetAngleZ() + view.orbit;
    }

    RE::NiPoint3 Booth::CameraPosition(const View& view) const {
        const auto origin = copy_->GetPosition();
        const RE::NiPoint3 middle{origin.x, origin.y, origin.z + ActorHeight(copy_.get()) * kBodyMiddle};
        const auto framing = ComputeFraming(view);
        const float yaw = CameraYaw(view);
        const RE::NiPoint3 right{std::cos(yaw), -std::sin(yaw), 0.0F};
        return middle - Direction(yaw, view.pitch) * framing.distance + right * framing.offset.x +
               RE::NiPoint3{0.0F, 0.0F, framing.offset.z};
    }

    void Booth::ApplyFraming() {
        if (!presented_) {
            return;
        }
        occludersDirty_ = true;
        QueueCameraUpdate();
    }

    void Booth::QueueCameraUpdate() {
        if (cameraUpdateQueued_.exchange(true)) {
            return;
        }
        SKSE::GetTaskInterface()->AddTask([this] {
            std::lock_guard lock{lock_};
            cameraUpdateQueued_ = false;
            UpdateCamera();
        });
    }

    void Booth::UpdateCamera() {
        if (!presented_ || !copy_) {
            return;
        }
        auto* camera = RE::PlayerCamera::GetSingleton();
        auto* state = GetActiveFreeCameraState(camera);
        if (!state) {
            return;
        }
        state->translation = CameraPosition(view_);
        state->rotation.x = view_.pitch;
        state->rotation.y = CameraYaw(view_);
        camera->Update();

        for (const auto& object : hiddenActors_) {
            if (object) {
                object->SetAppCulled(true);
            }
        }
        if (occludersDirty_) {
            occludersDirty_ = false;
            UpdateOccluders(state->translation);
        }
    }

    void Booth::SuspendCamera() {
        std::lock_guard lock{lock_};
        if (!sceneActive_ || !framingAvailable_) {
            return;
        }
        presented_ = false;
        mouseTracking_ = false;
        RestoreCamera();
    }

    void Booth::ResumeCamera() {
        std::lock_guard lock{lock_};
        if (!sceneActive_ || !framingAvailable_ || !cameraBackup_ || !copy_) {
            return;
        }
        auto* camera = RE::PlayerCamera::GetSingleton();
        if (!camera) {
            return;
        }
        if (cameraBackup_->switched && !camera->IsInFreeCameraMode()) {
            ToggleFreeCamera(camera);
        }
        lastEase_ = std::chrono::steady_clock::now();
        Present(true);
    }

    void Booth::RestoreCamera() {
        auto* camera = RE::PlayerCamera::GetSingleton();
        if (!cameraBackup_ || !camera) {
            return;
        }
        const auto& backup = *cameraBackup_;
        if (backup.switched) {
            if (camera->IsInFreeCameraMode()) {
                ToggleFreeCamera(camera);
            }
        } else if (auto* state = GetActiveFreeCameraState(camera)) {
            state->translation = backup.translation;
            state->rotation = backup.rotation;
        }

        if (backup.switched && backup.thirdPerson) {
            const auto third = *backup.thirdPerson;
            const auto restore = [](auto&& self, ThirdPersonBackup tp, int triesLeft) -> void {
                auto* cam = RE::PlayerCamera::GetSingleton();
                if (!cam) {
                    return;
                }
                cam->Update();
                auto* state = GetActiveThirdPersonState(cam);
                if (state && cam->currentState->id == tp.state) {
                    state->freeRotation = tp.freeRotation;
                    state->freeRotationEnabled = tp.freeRotationEnabled;
                    cam->Update();
                    return;
                }
                if (triesLeft > 0) {
                    SKSE::GetTaskInterface()->AddTask([self, tp, triesLeft] { self(self, tp, triesLeft - 1); });
                }
            };
            SKSE::GetTaskInterface()->AddTask([restore, third] { restore(restore, third, 5); });
        } else {
            SKSE::GetTaskInterface()->AddTask([] {
                if (auto* playerCamera = RE::PlayerCamera::GetSingleton()) {
                    playerCamera->Update();
                }
            });
        }
    }

    bool Booth::EaseView() {
        const auto now = std::chrono::steady_clock::now();
        const float seconds = (std::min)(std::chrono::duration<float>(now - lastEase_).count(), 0.1F);
        lastEase_ = now;
        const float blend = 1.0F - std::exp(-kEaseRate * seconds);
        bool moved = false;
        const auto ease = [&](float& current, float target, float close) {
            const float left = target - current;
            if (std::abs(left) <= close) {
                moved = moved || left != 0.0F;
                current = target;
                return;
            }
            current += left * blend;
            moved = true;
        };

        const float orbitLeft = std::remainder(targetView_.orbit - view_.orbit, 2.0F * kPi);
        float orbit = 0.0F;
        ease(orbit, orbitLeft, 0.001F);
        view_.orbit = std::remainder(view_.orbit + orbit, 2.0F * kPi);
        ease(view_.pitch, targetView_.pitch, 0.001F);
        ease(view_.zoom, targetView_.zoom, 0.001F);
        ease(view_.panRight, targetView_.panRight, 0.05F);
        ease(view_.panUp, targetView_.panUp, 0.05F);
        return moved;
    }

    void Booth::Orbit(float across, float down) {
        std::lock_guard lock{lock_};
        if (!presented_) {
            return;
        }
        targetView_.orbit = std::remainder(targetView_.orbit + across * kOrbitPerScreen, 2.0F * kPi);
        targetView_.pitch = std::clamp(targetView_.pitch + down * kPitchPerScreen, kMinPitch, kMaxPitch);
    }

    void Booth::Pan(float across, float down) {
        std::lock_guard lock{lock_};
        if (!presented_ || !copy_) {
            return;
        }
        const auto framing = ComputeFraming(targetView_);
        const float perScreen = 2.0F * framing.distance * FieldOfView().tanHalfHeight;
        const float height = ActorHeight(copy_.get());
        targetView_.panRight = std::clamp(targetView_.panRight - across * perScreen, -height, height);
        targetView_.panUp = std::clamp(targetView_.panUp + down * perScreen, -0.55F * height, 0.55F * height);
    }

    void Booth::Height(float down) {
        std::lock_guard lock{lock_};
        if (!presented_ || !copy_) {
            return;
        }
        const auto framing = ComputeFraming(targetView_);
        const float perScreen = 2.0F * framing.distance * FieldOfView().tanHalfHeight;
        const float height = ActorHeight(copy_.get());
        // Drag up → raise look-at (camera aims higher).
        targetView_.panUp = std::clamp(targetView_.panUp - down * perScreen, -0.55F * height, 0.55F * height);
    }

    void Booth::Zoom(float steps) {
        std::lock_guard lock{lock_};
        if (!presented_) {
            return;
        }
        targetView_.zoom = std::clamp(targetView_.zoom - steps * kZoomStep, kMinZoom, kMaxZoom);
    }

    void Booth::ResetView() {
        std::lock_guard lock{lock_};
        if (!presented_) {
            return;
        }
        targetView_ = defaultView_;
    }

    void Booth::Update() {
        std::lock_guard lock{lock_};
        DeleteDisabledCopies(false);

        if (!copy_) {
            return;
        }
        if (copy_->IsDeleted()) {
            FailCopy("copy was deleted");
            return;
        }

        if (!copyReady_) {
            if (EnsureCopy3D()) {
                OnCopyReady();
            } else if (std::chrono::steady_clock::now() - copyRequestedAt_ > kCopy3DTimeout) {
                FailCopy("copy 3D never loaded (menu pause); falling back");
            }
            return;
        }

        auto* root = copy_->Get3D(false);
        if (!copy_->Is3DLoaded() || !root) {
            // Transient unload — wait again rather than killing the session.
            copyReady_ = false;
            presented_ = false;
            logger::warn("Booth: copy 3D unloaded; waiting to reattach");
            return;
        }
        root_ = RE::NiPointer<RE::NiAVObject>{root};

        // Catch OBody assigning a random preset to the temp FormID after our earlier sync.
        if (!bodyResynced_ && std::chrono::steady_clock::now() - copyReadyAt_ >= kBodyResyncDelay) {
            bodyResynced_ = true;
            if (auto* target = target_.get()) {
                SyncCloneBody(target, copy_.get());
            }
        }

        if (framingAvailable_) {
            if (!presented_) {
                Present();
            } else if (EaseView()) {
                ApplyFraming();
            } else {
                QueueCameraUpdate();
            }
        }
    }
}
