#include "portrait/Stage.h"

#include "Debug.h"
#include "game/Nff.h"
#include "mission/Engine.h"
#include "mutation/HairTintApply.h"
#include "portrait/BodySync.h"
#include "portrait/BoothUi.h"
#include "portrait/Capture.h"
#include "portrait/Settings.h"
#include "portrait/SmpPhysics.h"
#include "portrait/Stem.h"

#include <cmath>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_set>
#include <utility>
#include <vector>

namespace nffa::portrait {
    namespace {
        constexpr float kPi = std::numbers::pi_v<float>;
        constexpr float kHeadFill = 0.22F;       // head height as fraction of screen height
        constexpr float kHeadOfBody = 0.12F;     // approximate head size vs actor height
        constexpr float kMinDistance = 48.0F;
        constexpr float kMaxDistance = 280.0F;
        constexpr float kExtraDistance = 22.0F;  // ~1 ft farther from the camera
        // Between the booth opening and its first copy. Meant to keep the opening (camera, controls, the board closing)
        // out of the way of the copy's load. First copies with a dead graph on 24 Dec 2026: 4 of 4 without it, 4 of 9
        // with it, so it may help but doesn't cure it.
        constexpr auto kOpenPause = 300ms;
        constexpr auto kCopy3DTimeout = 5s;
        constexpr auto kGraphBindGrace = 100ms;   // a good graph has its bones at once; a dead one never gets them
        constexpr int kMaxReloads = 8;            // in a row; 9 of 12 of Sera's clones came up with a dead graph
        constexpr int kBoundCheckTicks = 120;     // and keep checking this long after it is ready
        constexpr int kMaxDeleteWaits = 20;       // x kCopySetDeleteDelay
        // Audio thread still tracks NiAVObject followers after cull; 500ms alone was not
        // enough (Neisa / Adventurer AV at SkyrimSE+0CB5C5E / +0CB5C61).
        constexpr auto kCopyDeleteDelay = 1500ms;   // after StopMovingSound + cull
        constexpr auto kCopySetDeleteDelay = 500ms; // after Disable, before SetDelete
        constexpr auto kDisabledCopyStale = 5s;     // orphan pump force-finishes past this
        constexpr auto kMarkCheckEvery = 1s;        // after SetDelete
        constexpr int kMarkChecks = 5;
        constexpr const char* kEsp = "NFFAdventures.esp";
        // Clones used to be tagged with this faction. On 1.7 the tag lands on the NPC's base record, which
        // the real follower shares, so clones are now tracked in memory only and the faction is cleaned off.
        constexpr RE::FormID kPortraitCloneFac = 0x876;

        RE::TESFaction* PortraitCloneFaction() {
            auto* data = RE::TESDataHandler::GetSingleton();
            return data ? data->LookupForm<RE::TESFaction>(kPortraitCloneFac, kEsp) : nullptr;
        }

        // Whether the save will write this form's flags, deleted and disabled among them.
        bool FlagsMarked(RE::Actor* actor) {
            auto* saves = RE::BGSSaveLoadGame::GetSingleton();
            return saves && actor && saves->GetChange(actor, RE::TESForm::ChangeFlags::kFlags);
        }

        std::string SaveState(RE::Actor* actor) {
            return std::format("flags={:08X} deleted={} disabled={} persistent={} marked={}", actor->GetFormFlags(),
                actor->IsDeleted(), actor->IsDisabled(),
                (actor->GetFormFlags() & RE::TESObjectREFR::RecordFlags::kPersistent) != 0, FlagsMarked(actor));
        }

        // SetDelete on a runtime-made reference that isn't persistent throws away what the save knows about it, and
        // AddChange then refuses to mark a deleted one, for the same reason (both read in the 1.7.104 code). The
        // game can still save such a copy, now without its deleted flag, and it comes back alive. So the copy is
        // persistent while either runs, and only then: left on, the game might never drop it.
        template <class Fn>
        void WhilePersistent(RE::Actor* actor, Fn&& fn) {
            constexpr std::uint32_t kPersistent = RE::TESObjectREFR::RecordFlags::kPersistent;
            const bool was = (actor->formFlags & kPersistent) != 0;
            actor->formFlags |= kPersistent;
            fn();
            if (!was) {
                actor->formFlags &= ~kPersistent;
            }
        }

        void DeleteMarked(RE::Actor* copy) {
            logger::info("Portrait stage: deleting copy {:08X}: {}", copy->GetFormID(), SaveState(copy));
            WhilePersistent(copy, [copy] { copy->SetDelete(true); });
        }

        // True if the mark took.
        bool MarkAgain(RE::Actor* copy) {
            WhilePersistent(copy, [copy] { copy->AddChange(RE::TESForm::ChangeFlags::kFlags); });
            return FlagsMarked(copy);
        }

        // False = T-pose for good: the graph takes every event but drives no bones (seen on Sera's clones).
        bool AnimGraphBound(RE::Actor* actor) {
            auto* root = actor ? actor->Get3D(false) : nullptr;
            RE::BSTSmartPointer<RE::BSAnimationGraphManager> manager;
            if (!root || !actor->GetAnimationGraphManager(manager) || !manager) {
                return false;
            }
            RE::BSSpinLockGuard lock(manager->GetRuntimeData().updateLock);
            for (const auto& graph : manager->graphs) {
                if (graph && !graph->boneNodes.empty() && static_cast<const void*>(graph->rootNode) == root) {
                    return true;
                }
            }
            return false;
        }

        // Deleting an actor the engine still moves crashes in MovementControllerNPC (+0783642 on 1.6.1170).
        bool StillProcessed(const RE::Actor* actor) {
            auto* lists = RE::ProcessLists::GetSingleton();
            if (!actor || !lists) {
                return false;
            }
            const auto holds = [actor](const RE::BSTArray<RE::ActorHandle>& handles) {
                return std::ranges::any_of(handles, [actor](const auto& h) { return h.get().get() == actor; });
            };
            return holds(lists->highActorHandles) || holds(lists->middleHighActorHandles);
        }

        // Log only: tells a pose that plays from one the graph took and ignored.
        RE::NiMatrix3 UpperArmRotation(RE::Actor* actor) {
            auto* root = actor ? actor->Get3D(false) : nullptr;
            auto* bone = root ? root->GetObjectByName("NPC R UpperArm [RUar]") : nullptr;
            return bone ? bone->local.rotate : RE::NiMatrix3{};
        }

        float DegreesBetween(const RE::NiMatrix3& a, const RE::NiMatrix3& b) {
            float trace = 0.0F;
            for (int row = 0; row < 3; ++row) {
                for (int col = 0; col < 3; ++col) {
                    trace += a.entry[row][col] * b.entry[row][col];
                }
            }
            return std::acos(std::clamp((trace - 1.0F) * 0.5F, -1.0F, 1.0F)) * 180.0F / kPi;
        }

        std::uint32_t CountHeadLikeGeoms(RE::Actor* actor) {
            auto* root = actor ? actor->Get3D(false) : nullptr;
            if (!root) {
                return 0;
            }
            std::uint32_t n = 0;
            RE::BSVisit::TraverseScenegraphGeometries(root, [&](RE::BSGeometry* geom) {
                const char* name = geom && geom->name.c_str() ? geom->name.c_str() : nullptr;
                if (!name || !*name) {
                    return RE::BSVisit::BSVisitControl::kContinue;
                }
                std::string lower(name);
                for (char& c : lower) {
                    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                }
                // FaceGen / HPH / hair — anything that means a head is actually drawn.
                if (lower.find("head") != std::string::npos || lower.find("face") != std::string::npos ||
                    lower.find("hair") != std::string::npos || lower.find("brow") != std::string::npos ||
                    lower.find("eyes") != std::string::npos) {
                    ++n;
                }
                return RE::BSVisit::BSVisitControl::kContinue;
            });
            return n;
        }

        // Helmet/veil geoms can match the name filter while FaceGen is missing (Neria: 2 vs 13).
        bool CloneHeadIncomplete(std::uint32_t cloneGeoms, std::uint32_t subjectGeoms) {
            if (cloneGeoms == 0) {
                return true;
            }
            if (subjectGeoms >= 6 && cloneGeoms < 4) {
                return true;
            }
            if (subjectGeoms >= 6 && cloneGeoms * 2 < subjectGeoms) {
                return true;
            }
            return false;
        }

        constexpr std::uint32_t kSkinFaceBlockMask =
            static_cast<std::uint32_t>(RE::BGSBipedObjectForm::BipedObjectSlot::kHead) |
            static_cast<std::uint32_t>(RE::BGSBipedObjectForm::BipedObjectSlot::kHair) |
            static_cast<std::uint32_t>(RE::BGSBipedObjectForm::BipedObjectSlot::kLongHair);

        void SilenceCloneAudio(RE::Actor* copy) {
            if (!copy) {
                return;
            }
            copy->StopCurrentDialogue();
            copy->UpdateSoundCallBack(true);
            if (auto* process = copy->GetActorRuntimeData().currentProcess; process && process->high) {
                for (auto& handle : process->high->soundHandles) {
                    if (handle.IsValid()) {
                        handle.FadeOutAndRelease(50);
                    }
                }
            }
            // Detach positional emitters before 3D goes away (SOUND_MSG::StopMovingSoundOnTarget).
            if (auto* audio = RE::BSAudioManager::GetSingleton()) {
                if (auto* object = copy->Get3D(false)) {
                    audio->ComposeMessage(RE::SOUND_MSG::StopMovingSoundOnTarget, 0, 0, nullptr,
                                          RE::NiPointer{ object });
                }
                if (auto* fp = copy->Get3D(true); fp && fp != copy->Get3D(false)) {
                    audio->ComposeMessage(RE::SOUND_MSG::StopMovingSoundOnTarget, 0, 0, nullptr,
                                          RE::NiPointer{ fp });
                }
            }
        }
        constexpr int kSettleBurstSteps = 12;  // brief AI-on settle when not holding Space
        constexpr int kLiveAnimSteps = 1;      // ~realtime while Space held
        constexpr int kStopIdleSteps = 45;     // ~0.75 s: Warm Hands exits slowly, next idle is dropped
        constexpr int kEventSettleSteps = 60;  // FNIS states blend in over 0.6 s; don't freeze mid-blend
        // Stances that hold: up to 1 s to blend in (Arms Crossed), and Hands Behind Back ignores its stop
        // event during its 0.67 s entry. Out again: 1 s of exit clip or blend, then back to standing.
        constexpr int kHoldSettleSteps = 90;
        constexpr int kHoldStopSteps = 100;
        constexpr float kSettleStep = 1.0F / 60.0F;
        constexpr int kSmpRebindEvery = 12;
        constexpr int kFaceTintEvery = 10;

        using UEFlag = RE::UserEvents::USER_EVENT_FLAG;
        using FaceExpr = RE::BSFaceGenKeyframeMultiple::Expression;

        struct ExpressionDef {
            Expression expression;
            // FaceGen Mood index; Neutral clears override.
            std::int32_t faceIdx;
        };

        constexpr ExpressionDef kExpressions[] = {
            { Expression::Neutral, -1 },
            { Expression::Happy, static_cast<std::int32_t>(FaceExpr::MoodHappy) },
            { Expression::Anger, static_cast<std::int32_t>(FaceExpr::MoodAnger) },
            { Expression::Fear, static_cast<std::int32_t>(FaceExpr::MoodFear) },
            { Expression::Sad, static_cast<std::int32_t>(FaceExpr::MoodSad) },
            { Expression::Surprise, static_cast<std::int32_t>(FaceExpr::MoodSurprise) },
            { Expression::Puzzled, static_cast<std::int32_t>(FaceExpr::MoodPuzzled) },
            { Expression::Disgusted, static_cast<std::int32_t>(FaceExpr::MoodDisgusted) },
        };

        template <typename E>
        E CycleEnum(E current, int delta, std::uint8_t count) {
            const int n = static_cast<int>(count);
            int i = (static_cast<int>(current) + delta) % n;
            if (i < 0) {
                i += n;
            }
            return static_cast<E>(i);
        }
        // Keep looking (fine-aim) and Menu (Magelight review needs a cursor). Q cancels (InputSink).
        constexpr auto kLockFlags = static_cast<RE::ControlMap::UEFlag>(
            static_cast<std::uint32_t>(UEFlag::kMovement) | static_cast<std::uint32_t>(UEFlag::kActivate) |
            static_cast<std::uint32_t>(UEFlag::kFighting));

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

    bool Stage::Begin(RE::Actor* real, std::string& error, bool retake) {
        if (!real) {
            error = "No follower selected";
            return false;
        }
        if (!real->GetActorBase()) {
            error = "Target has no actor base";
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
        std::string poseError;
        const auto poseConfig = LoadPoseConfig(PoseConfigPath(), &poseError);
        poses_ = BoothPoseList(poseConfig);
        hideShield_ = poseConfig.hideShield;
        if (!poseError.empty()) {
            logger::warn("booth-poses.json unreadable ({}); using the built-in poses", poseError);
        }
        poseIndex_ = 0;
        expression_ = Expression::Neutral;
        if (retake) {
            // OnCopyReady applies both to the new clone.
            const auto it = std::ranges::find_if(poses_, [this](const BoothPose& pose) {
                return pose.ref == shotPose_.ref && pose.isEvent == shotPose_.isEvent;
            });
            poseIndex_ = it != poses_.end() ? static_cast<std::size_t>(it - poses_.begin()) : 0;
            expression_ = shotExpression_;
        }
        reloads_ = 0;
        ResetCopyState();
        RestoreSkinHeadSlots();
        ++boothGen_;

        active_ = true;
        EnterScene();
        firstCopyDue_ = std::chrono::steady_clock::now() + kOpenPause;
        ++pumpGen_;
        QueuePump();  // makes the copy when it is due
        logger::info("Portrait stage begin target={:08X}, first copy in {}ms", targetId_,
            std::chrono::duration_cast<std::chrono::milliseconds>(kOpenPause).count());
        return true;
    }

    void Stage::End() {
        ++pumpGen_;
        ++boothGen_;
        if (!active_ && !copy_) {
            RestoreSkinHeadSlots();
            FlushDisabledCopies();
            // Still drop Fighting/Movement if a prior teardown skipped LeaveScene.
            ForceUnlockControls();
            return;
        }
        // Shared skin bits first, uncull, FaceGen-ON heal live NPC (never FaceGen-off).
        RestoreSkinHeadSlots();
        LeaveScene();
        HealSubjectFace();
        // Older leftovers first: flushing after DeleteCopy would hard-delete this clone in the frame it
        // is disabled, while the AI thread still moves it (crash in MovementControllerNPC on 1.7).
        FlushDisabledCopies();
        DeleteCopy();
        target_.reset();
        targetId_ = 0;
        active_ = false;
        ResetCopyState();
        expression_ = Expression::Neutral;
        poseIndex_ = 0;
        ForceUnlockControls();
    }

    void Stage::ResetCopyState() {
        copyReady_ = false;
        copyPosed_ = false;
        copy3DSeen_ = false;
        boundChecks_ = 0;
        live_ = false;
        poseFailed_ = false;
        playedIdle_ = nullptr;
        playedHolds_ = false;
        playedStop_.clear();
        playedEvent_.clear();
        faceGenReady_ = false;
        cloneAppearanceSettled_ = false;
        cloneAppearanceWaitTicks_ = 0;
        cloneFaceRepairDone_ = false;
        doNothingPinned_ = false;
        liveTicksSinceSmp_ = 0;
        boothTickPending_ = false;
    }

    void Stage::RespawnCopy() {
        const auto target = target_;
        if (!active_ || !target) {
            return;
        }
        const auto oldId = copyId_;
        // Same order as closing and reopening the booth, minus the scene and the subject's heal.
        ++pumpGen_;
        ++boothGen_;
        FreezeClone();
        RestoreSkinHeadSlots();
        DeleteCopy();
        // Also drops live: a Space release while the new copy loads would be missed.
        ResetCopyState();
        std::string error;
        if (!SpawnCopy(target.get(), error)) {
            FailCopy(error.c_str());
            return;
        }
        QueuePump();  // OnCopyReady applies the chosen pose and expression
        logger::info("Portrait stage: fresh copy {:08X} replaces {:08X} for pose {}", copyId_, oldId,
            CurrentPose().label);
    }

    void Stage::Abandon() {
        End();
        FlushDisabledCopies();
        lastTargetId_ = 0;
        legacyBasesPending_ = true;  // the loaded save may carry the old clone tag on its NPCs
    }

    void Stage::OnSave() {
        End();
        // Prefer immediate teardown so the cell write does not serialize the temp ref.
        // End already FlushDisabledCopies via AddTask; also wipe tracked leftovers now.
        std::vector<RE::NiPointer<RE::Actor>> pending;
        {
            std::lock_guard lock{copyMx_};
            for (auto& entry : disabledCopies_) {
                if (entry.first && !entry.first->IsDeleted()) {
                    pending.push_back(entry.first);
                }
            }
            disabledCopies_.clear();
            for (auto& tracked : trackedClones_) {
                if (tracked && !tracked->IsDeleted()) {
                    pending.push_back(tracked);
                }
            }
        }
        for (auto& copy : pending) {
            if (!copy || copy->IsDeleted() || !copy->IsDynamicForm()) {
                continue;
            }
            SilenceCloneAudio(copy.get());
            if (!copy->IsDisabled()) {
                copy->Disable();
            }
            DeleteMarked(copy.get());
            ForgetClone(copy.get());
            logger::info("Portrait stage: save-path deleted copy {:08X}", copy->GetFormID());
        }
        KeepDeletedInSave();
        CleanLegacyCloneFaction();
    }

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
        const auto now = std::chrono::steady_clock::now();
        if (!copy_) {
            if (now < firstCopyDue_) {
                return;
            }
            const auto target = target_;
            std::string error;
            if (!target || target->IsDeleted()) {
                FailCopy("the follower is gone");
            } else if (!SpawnCopy(target.get(), error)) {
                FailCopy(error.c_str());
            } else {
                logger::info("Portrait stage: first copy {:08X} of {:08X}", copyId_, targetId_);
            }
            return;
        }
        if (EnsureCopy3D()) {
            if (!copy3DSeen_) {
                copy3DSeen_ = true;
                copy3DSeenAt_ = now;
            }
            if (!AnimGraphBound(copy_.get())) {
                if (now - copy3DSeenAt_ < kGraphBindGrace) {
                    return;
                }
                if (ReloadDeadCopy()) {
                    return;
                }
                logger::error("Portrait stage: animation graph of {:08X} has no body; it stays in T-pose", copyId_);
            }
            logger::info("Portrait stage: copy {:08X} 3D up after {} ms, bound after {} ms more ({} reloads)", copyId_,
                std::chrono::duration_cast<std::chrono::milliseconds>(copy3DSeenAt_ - copyRequestedAt_).count(),
                std::chrono::duration_cast<std::chrono::milliseconds>(now - copy3DSeenAt_).count(), reloads_);
            OnCopyReady();
            return;
        }
        if (now - copyRequestedAt_ > kCopy3DTimeout) {
            FailCopy("clone 3D timed out");
        }
    }

    bool Stage::ReloadDeadCopy() {
        if (reloads_ >= kMaxReloads) {
            return false;
        }
        ++reloads_;
        logger::warn("Portrait stage: animation graph of {:08X} has no body; reload {}", copyId_, reloads_);
        RespawnCopy();
        return true;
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
        {
            std::lock_guard lock{copyMx_};
            ledger_.Add(copyId_, base->GetFormID());
        }
        copyRequestedAt_ = std::chrono::steady_clock::now();
        copyReady_ = false;

        ForceFadeVisible(copy);
        copy->EnableAI(false);
        copy->SetCollision(false);
        copy->SetScale(static_cast<float>(target->GetReferenceRuntimeData().refScale) / 100.0F);
        TrackClone(copy);
        PlaceCopyInFront(copy);
        // Load now, before the engine's own background load of this clone gets going. When both run, the
        // animation graph can end up on the other body: T-pose for good. So nothing slow (morphs, gear)
        // may come before this; OnCopyReady does those. Leaving it to the engine doesn't work either: its
        // load wasn't done after 1.5 s.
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
        SyncCloneBody(target, copy, /*mirrorOBody=*/true, /*allowRebuild=*/false);
        CopyWornArmor(target, copy);
        // Some follower skins claim the head biped slot with no head ARMA (MinMin SkinNaked).
        // Equip then kills FaceGen on PlaceAtMe clones — repair before settle/tint.
        static_cast<void>(EnsureCloneFaceHead(copy));
        PlaceCopyInFront(copy);
        lastPlaceYaw_ = RE::PlayerCharacter::GetSingleton() ? RE::PlayerCharacter::GetSingleton()->GetAngleZ() : 0.0F;
        ApplyPose();
        ApplyExpression();
        HideOthers();
        FaceSubject(true);
        copyReady_ = true;
        cloneAppearanceSettled_ = false;
        cloneAppearanceWaitTicks_ = 0;
        boothTickPending_ = false;
        ++boothGen_;
        RefreshHints();
        // Do not QueueNiNodeUpdate / FaceGen-off remesh here — that replaces custom FaceGen
        // hair styles. Soft tint/eyes wait for a real face node in TrySettleCloneAppearance.
        ScheduleCloneAppearanceResync();
        TrySettleCloneAppearance();
        logger::info("Portrait stage: copy {:08X} ready", copyId_);
    }

    void Stage::ScheduleCloneAppearanceResync() {
        // A few early passes; BoothTick keeps polling until FaceGen head attaches.
        const auto gen = boothGen_;
        auto* tasks = SKSE::GetTaskInterface();
        if (!tasks) {
            return;
        }
        constexpr int kResyncPasses = 3;
        auto pass = std::make_shared<int>(1);
        auto tick = std::make_shared<std::function<void()>>();
        *tick = [this, gen, pass, tick]() {
            if (gen != boothGen_ || !active_ || !copyReady_) {
                return;
            }
            TrySettleCloneAppearance();
            logger::info("Portrait stage: appearance resync {} on clone {:08X} settled={}", *pass, copyId_,
                cloneAppearanceSettled_);
            if (!cloneAppearanceSettled_ && *pass < kResyncPasses) {
                ++(*pass);
                if (auto* t = SKSE::GetTaskInterface()) {
                    t->AddTask(*tick);
                }
            }
        };
        tasks->AddTask(*tick);
    }

    void Stage::TrySettleCloneAppearance() {
        if (cloneAppearanceSettled_ || !copyReady_) {
            return;
        }
        auto* target = target_.get();
        auto* copy = copy_.get();
        if (!target || !copy) {
            return;
        }
        // FaceGen NiNode / a couple helmet geoms are false positives (MinMin / Neria skins).
        const auto cloneGeoms = CountHeadLikeGeoms(copy);
        const auto subjectGeoms = CountHeadLikeGeoms(target);
        if (CloneHeadIncomplete(cloneGeoms, subjectGeoms)) {
            if (!cloneFaceRepairDone_) {
                static_cast<void>(EnsureCloneFaceHead(copy));
            }
            // DoReset3D does not raise headGeoms and kills anim. Wait for async FaceGen
            // after slot clear; give up after ~3s Present ticks.
            constexpr int kFaceWaitTicks = 180;
            if (CloneHeadIncomplete(CountHeadLikeGeoms(copy), subjectGeoms) &&
                cloneAppearanceWaitTicks_ < kFaceWaitTicks) {
                return;
            }
        }
        // Morphs/MTF mirror + ApplyBoothAppearance even if clone head stayed incomplete.
        SyncCloneBody(target, copy, /*mirrorOBody=*/false, /*allowRebuild=*/true);
        cloneAppearanceSettled_ = true;
        logger::info("Portrait stage: FaceGen head ready — muts reapplied on {:08X} headGeoms={}", copyId_,
            CountHeadLikeGeoms(copy));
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

        // PlaceAtMe clones spawn in the ActorBase default outfit. EquipObject on an
        // occupied slot often leaves that piece on — subject's worn kit never shows,
        // and Strip/unequip later only sees the leftover default. Clear first.
        {
            std::unordered_set<RE::FormID> stripSeen;
            std::uint32_t stripped = 0;
            for (std::uint32_t bit = 0; bit < 32; ++bit) {
                const auto slot = static_cast<Slot>(1u << bit);
                auto* armor = to->GetWornArmor(slot);
                if (!armor || !stripSeen.insert(armor->GetFormID()).second) {
                    continue;
                }
                mgr->UnequipObject(to, armor, nullptr, 1, nullptr, false, true, false, true);
                ++stripped;
            }
            if (stripped > 0) {
                logger::info("Portrait stage: stripped {} default outfit piece(s) on clone {:08X}", stripped,
                    to->GetFormID());
            }
        }

        std::unordered_set<RE::FormID> seen;
        std::uint32_t equipped = 0;
        for (std::uint32_t bit = 0; bit < 32; ++bit) {
            const auto slot = static_cast<Slot>(1u << bit);
            auto* armor = from->GetWornArmor(slot);
            if (!armor || !seen.insert(armor->GetFormID()).second) {
                continue;
            }
            // Some outfits claim the shield slot too: never drop anything that covers the body.
            if (hideShield_ && armor->IsShield() && !armor->HasPartOf(Slot::kBody)) {
                logger::info("Portrait stage: left shield {:08X} off clone {:08X}", armor->GetFormID(), to->GetFormID());
                continue;
            }
            const auto counts = to->GetInventoryCounts();
            if (const auto it = counts.find(armor); it == counts.end() || it->second < 1) {
                to->AddObjectToContainer(armor, nullptr, 1, nullptr);
            }
            mgr->EquipObject(to, armor, nullptr, 1, nullptr, false, true, false, true);
            ++equipped;
        }
        logger::info("Portrait stage: copied {} worn armor piece(s) {:08X} -> {:08X}", equipped, from->GetFormID(),
            to->GetFormID());
    }

    void Stage::RestoreSkinHeadSlots() {
        using Slot = RE::BGSBipedObjectForm::BipedObjectSlot;
        for (const auto& [armor, mask] : skinHeadRestores_) {
            if (armor) {
                armor->SetSlotMask(static_cast<Slot>(mask));
                logger::info("Portrait stage: restored head slot mask {:08X} -> {:08X}", armor->GetFormID(), mask);
            }
        }
        skinHeadRestores_.clear();
    }

    void Stage::HealSubjectFace() {
        auto* subject = target_.get();
        if (!subject) {
            return;
        }
        // FaceGen must stay ON — off remesh is what smeared Clarynthe's warpaint.
        if (auto* setting = RE::GetINISetting("bUseFaceGenPreprocessedHeads:General");
            setting && setting->GetType() == RE::Setting::Type::kBool && !setting->GetBool()) {
            setting->data.b = true;
            logger::warn("Portrait stage: re-enabled bUseFaceGenPreprocessedHeads before subject heal");
        }
        if (!subject->Is3DLoaded()) {
            subject->Load3D(false);
        }
        subject->DoReset3D(false);
        subject->Update3DModel();
        logger::info("Portrait stage: healed subject face {:08X} headGeoms={}", subject->GetFormID(),
            CountHeadLikeGeoms(subject));
    }

    bool Stage::EnsureCloneFaceHead(RE::Actor* copy) {
        if (!copy || !copy->Is3DLoaded()) {
            return false;
        }
        if (cloneFaceRepairDone_) {
            return !CloneHeadIncomplete(CountHeadLikeGeoms(copy), CountHeadLikeGeoms(target_.get()));
        }
        cloneFaceRepairDone_ = true;

        using Slot = RE::BGSBipedObjectForm::BipedObjectSlot;
        auto* mgr = RE::ActorEquipManager::GetSingleton();
        const auto headGeomsBefore = CountHeadLikeGeoms(copy);
        auto* target = target_.get();
        const auto subjectGeoms = CountHeadLikeGeoms(target);
        logger::info(
            "Portrait stage: EnsureCloneFaceHead {:08X} headGeoms={} subjectGeoms={} faceNode={} facePart={}",
            copy->GetFormID(), headGeomsBefore, subjectGeoms,
            copy->GetFaceNodeSkinned() != nullptr || copy->GetFaceNode() != nullptr,
            copy->GetHeadPartObject(RE::BGSHeadPart::HeadPartType::kFace) != nullptr);

        if (!CloneHeadIncomplete(headGeomsBefore, subjectGeoms)) {
            return true;
        }

        std::unordered_set<RE::FormID> seen;
        bool changed = false;

        const auto consider = [&](RE::TESObjectARMO* armor) {
            if (!armor || !seen.insert(armor->GetFormID()).second) {
                return;
            }
            const auto mask = static_cast<std::uint32_t>(armor->GetSlotMask().get());
            const bool blocksFace = (mask & kSkinFaceBlockMask) != 0;
            if (!blocksFace) {
                return;
            }
            // Body + head/hair = SkinNaked claiming face slots with no head ARMA
            // (MinMin, Neria SkinNakedMiki). Keep bits cleared for the whole booth.
            if ((mask & static_cast<std::uint32_t>(Slot::kBody)) != 0) {
                // Leave slots the skin draws something into: some skins carry the hair
                // itself as an addon (Sanguine's Trade Brenna). Clearing that bit drops it.
                std::uint32_t drawn = 0;
                auto* race = copy->GetRace();
                for (auto* addon : armor->armorAddons) {
                    if (addon && (!race || addon->IsValidRace(race))) {
                        drawn |= static_cast<std::uint32_t>(addon->GetSlotMask().get());
                    }
                }
                const std::uint32_t clear = mask & kSkinFaceBlockMask & ~drawn;
                if (clear == 0) {
                    logger::info("Portrait stage: skin-like {:08X} (mask {:08X}) draws into its face slots; left as is",
                        armor->GetFormID(), mask);
                    return;
                }
                for (const auto slot : { Slot::kHead, Slot::kHair, Slot::kLongHair }) {
                    if ((clear & static_cast<std::uint32_t>(slot)) != 0) {
                        armor->RemoveSlotFromMask(slot);
                    }
                }
                skinHeadRestores_.push_back({ armor, mask });
                changed = true;
                logger::info(
                    "Portrait stage: cleared face slots {:08X} on skin-like {:08X} (was {:08X}, addons {:08X}) for clone {:08X}",
                    clear, armor->GetFormID(), mask, drawn, copy->GetFormID());
                return;
            }
            // Pure head/hair gear (helmet, hood) — unequip so FaceGen can show.
            if (mgr) {
                mgr->UnequipObject(copy, armor, nullptr, 1, nullptr, false, true, false, true);
                changed = true;
                logger::info("Portrait stage: unequipped headgear {:08X} on clone {:08X}", armor->GetFormID(),
                    copy->GetFormID());
            }
        };

        consider(copy->GetSkin());
        consider(copy->GetSkin(Slot::kHead));
        consider(copy->GetSkin(Slot::kHair));
        for (std::uint32_t bit = 0; bit < 32; ++bit) {
            consider(copy->GetWornArmor(static_cast<Slot>(1u << bit)));
        }

        if (!changed) {
            // No safe fix — do NOT FaceGen-off remesh (shared ActorBase / INI flip ruins live NPC).
            logger::warn(
                "Portrait stage: incomplete head on clone {:08X} ({} vs subject {}) — leaving FaceGen alone",
                copy->GetFormID(), headGeomsBefore, subjectGeoms);
            return false;
        }

        // Clear slots + soft refresh only. DoReset3D does not raise headGeoms and kills the
        // behavior graph; TrySettle waits for async FaceGen after this.
        copy->Update3DModel();
        if (!copy->Is3DLoaded()) {
            copy->Load3D(false);
        }
        ForceFadeVisible(copy);

        const auto softGeoms = CountHeadLikeGeoms(copy);
        const bool softOk = !CloneHeadIncomplete(softGeoms, subjectGeoms);
        logger::info("Portrait stage: EnsureCloneFaceHead soft-only {:08X} headGeoms={} ok={} (no remesh)",
            copy->GetFormID(), softGeoms, softOk);
        return softOk;
    }

    std::filesystem::path PoseConfigPath() {
        return GameDir() / "Data" / "SKSE" / "Plugins" / "NFFAdventures" / "booth-poses.json";
    }

    const BoothPose& Stage::CurrentPose() const {
        static const BoothPose stand{ .label = kBuiltinPoses[0].label };
        return poseIndex_ < poses_.size() ? poses_[poseIndex_] : stand;
    }

    const char* Stage::PoseNote() const {
        if (poseFailed_) {
            return "This pose didn't play. Run Pandora, Nemesis or FNIS again";
        }
        return CurrentPose().once ? "Plays once: hold Space to play it, release to freeze" : "";
    }

    const char* Stage::ExpressionName(Expression expression) {
        switch (expression) {
        case Expression::Neutral:
            return "Neutral";
        case Expression::Happy:
            return "Happy";
        case Expression::Anger:
            return "Anger";
        case Expression::Fear:
            return "Fear";
        case Expression::Sad:
            return "Sad";
        case Expression::Surprise:
            return "Surprise";
        case Expression::Puzzled:
            return "Puzzled";
        case Expression::Disgusted:
            return "Disgusted";
        default:
            return "Neutral";
        }
    }

    std::string Stage::TargetDisplayName() const {
        auto* target = target_.get();
        const char* rawName = target ? target->GetDisplayFullName() : nullptr;
        return rawName && rawName[0] ? rawName : "";
    }

    void Stage::RefreshHints() {
        if (!Ready()) {
            return;
        }
        ShowHints(TargetDisplayName(), ExpressionName(expression_), CurrentPose().label,
            std::format("{} / {}", poseIndex_ + 1, poses_.size()), PoseNote(), live_);
    }

    void Stage::SetPose(std::size_t index) {
        poseIndex_ = index;
        if (copyReady_) {
            ApplyPose();
            if (!copyReady_) {
                return;  // a fresh copy is loading; OnCopyReady finishes the job
            }
            static_cast<void>(WriteExpression());
            RefreshHints();
        }
    }

    void Stage::SetExpression(Expression expression) {
        expression_ = expression;
        if (copyReady_) {
            ApplyExpression();
            RefreshHints();
        }
    }

    void Stage::CyclePose(int delta) {
        if (!Ready()) {
            return;
        }
        const int n = static_cast<int>(poses_.size());
        SetPose(static_cast<std::size_t>(((static_cast<int>(poseIndex_) + delta) % n + n) % n));
    }

    void Stage::CycleExpression(int delta) {
        if (!Ready()) {
            return;
        }
        SetExpression(CycleEnum(expression_, delta, static_cast<std::uint8_t>(Expression::Count)));
    }

    void Stage::SetLive(bool live) {
        if (!Ready() || live_ == live) {
            return;
        }
        live_ = live;
        if (live_) {
            liveTicksSinceSmp_ = 0;
            WakeCloneAi();
            ApplyPose();
            static_cast<void>(WriteExpression());
            SettleAnim(kSettleBurstSteps);
            RebindPhysics(copy_.get());
        } else {
            FreezeClone();
            RebindPhysics(copy_.get());
        }
        RefreshHints();
    }

    void Stage::WakeCloneAi() {
        auto* copy = copy_.get();
        if (!copy) {
            return;
        }
        // PlayIdle / FaceGen KeyframesUpdate need AI on and world time running (no freezeTime).
        copy->EnableAI(true);
        PinDoNothing();
        copy->StopMoving(0.0F);
    }

    void Stage::FreezeClone() {
        auto* copy = copy_.get();
        if (!copy) {
            return;
        }
        copy->EnableAI(false);
        copy->StopMoving(0.0F);
    }

    void Stage::PinDoNothing() {
        auto* copy = copy_.get();
        if (!copy) {
            return;
        }
        // Replace sandbox/default packages so live AI cannot path away. Do NOT call
        // EvaluatePackage(..., resetAI=true) — that froze everyone last time.
        copy->InitiateDoNothingPackage();
        if (!doNothingPinned_) {
            doNothingPinned_ = true;
            NFFA_DEBUG("Portrait: DoNothing pinned on clone {:08X}", copyId_);
        }
    }

    RE::TESIdleForm* Stage::CurrentPoseIdle() const {
        const auto& pose = CurrentPose();
        if (pose.isEvent || pose.ref.empty()) {
            return nullptr;
        }
        return RE::TESForm::LookupByEditorID<RE::TESIdleForm>(pose.ref);
    }

    void Stage::EnsurePoseHeld() {
        auto* copy = copy_.get();
        auto* want = CurrentPoseIdle();
        if (!copy || !want) {
            return;
        }
        auto* process = copy->GetActorRuntimeData().currentProcess;
        const auto* have = process && process->high ? process->high->currentProcessIdle : nullptr;
        // Re-PlayIdle only when another idle stole the slot. Same-idle replay stops loops (CK).
        if (have && have != want) {
            NFFA_DEBUG("Portrait: pose drifted (have={} want={}), reapplying", have->GetFormEditorID(),
                CurrentPose().label);
            playedIdle_ = nullptr;  // it has already ended
            ApplyPose();
        }
    }

    bool Stage::WriteExpression() {
        auto* copy = copy_.get();
        if (!copy) {
            return false;
        }
        auto* face = copy->GetFaceGenAnimationData();
        if (!face) {
            if (faceGenReady_) {
                faceGenReady_ = false;
                logger::warn("Portrait expression: FaceGen disappeared on clone {:08X}", copyId_);
            } else {
                NFFA_DEBUG("Portrait expression: waiting for FaceGen on clone {:08X}", copyId_);
            }
            return false;
        }
        if (!faceGenReady_) {
            faceGenReady_ = true;
            logger::info("Portrait expression: FaceGen ready on clone {:08X}", copyId_);
        }

        std::int32_t faceIdx = -1;
        for (const auto& def : kExpressions) {
            if (def.expression == expression_) {
                faceIdx = def.faceIdx;
                break;
            }
        }

        // Match mfgfix: SetExpressionOverride only rewrites while exprOverride is false;
        // then pin so dialogue/AI cannot clear it.
        {
            RE::BSSpinLockGuard lock(face->lock);
            if (faceIdx < 0) {
                if (face->exprOverride) {
                    face->ClearExpressionOverride();
                    face->Reset(0.0F, true, false, false, false);
                }
            } else {
                face->exprOverride = false;
                face->SetExpressionOverride(static_cast<std::uint32_t>(faceIdx), 1.0F);
                face->exprOverride = true;
            }
        }
        return true;
    }

    void Stage::ApplyExpression() {
        if (!WriteExpression()) {
            return;
        }
        // World time stays running so FaceGen KeyframesUpdate can push morphs (tattoo path).
        if (!live_) {
            WakeCloneAi();
            SettleAnim(kSettleBurstSteps);
            FreezeClone();
        }
    }

    void Stage::ApplyPose() {
        auto* copy = copy_.get();
        if (!copy) {
            return;
        }

        const auto& pose = CurrentPose();
        auto* idle = CurrentPoseIdle();
        poseFailed_ = false;

        // Sheathe so idles aren't fighting a combat-ready graph (current followers often drawn).
        copy->DrawWeaponMagicHands(false);

        WakeCloneAi();
        if (!copyPosed_) {
            copyPosed_ = true;
            SettleAnim(kSettleBurstSteps);  // let a new graph reach its stance before the first pose
        }

        // Another event can follow an FNIS state directly; a vanilla idle or Stand needs it to end first.
        const bool wantsEvent = !idle && pose.imported && !pose.ref.empty();
        if (!wantsEvent && !StopPlayedEvent()) {
            RespawnCopy();
            return;
        }

        int settle = kSettleBurstSteps;
        if (pose.ref.empty()) {
            StopPlayedPose();
        } else if (idle) {
            PlayIdlePose(idle);
        } else if (pose.imported) {
            // Added by name and not an idle form counts as an event too.
            PlayEventPose();
            settle = kEventSettleSteps;
        } else {
            logger::warn("Portrait pose {}: idle form missing", pose.ref);
            StopPlayedPose();
        }

        if (!live_) {
            SettleAnim(settle);
            FreezeClone();
            RebindPhysics(copy, false);  // soft: a full wipe kills the settled pose
        } else {
            copy->StopMoving(0.0F);
        }
    }

    bool Stage::PlayHoldPose(RE::TESIdleForm* idle) {
        auto* copy = copy_.get();
        // Straight to the graph: PlayIdle says true even when the pose never starts (Arms Crossed, Bow Head).
        std::int32_t leftHand = 0;
        copy->GetGraphVariableInt("iLeftHandType", leftHand);
        // Arms Crossed is refused from 10 up (shield, torch). Only this copy is changed.
        const bool blocked = leftHand >= 10;
        if (blocked) {
            copy->SetGraphVariableInt("iLeftHandType", 0);
        }
        [[maybe_unused]] const auto before = UpperArmRotation(copy);
        const bool played = copy->NotifyAnimationGraph(idle->animEventName);
        SettleAnim(kHoldSettleSteps);
        if (blocked) {
            copy->SetGraphVariableInt("iLeftHandType", leftHand);
        }
        std::int32_t state = -1;
        bool carrying = false;
        copy->GetGraphVariableInt("iState", state);
        copy->GetGraphVariableBool("isCarryItem", carrying);
        logger::info("Portrait pose {}: {} -> {}, arm turned {:.0f} deg (iLeftHandType={} isCarryItem={} iState={})",
            CurrentPose().label, idle->animEventName.c_str(), played, DegreesBetween(before, UpperArmRotation(copy)),
            leftHand, carrying, state);
        return played;
    }

    void Stage::PlayIdlePose(RE::TESIdleForm* idle) {
        auto* copy = copy_.get();
        const auto& name = CurrentPose().ref;
        // The graph drops most idle events while another idle is playing (PlayIdle still returns
        // true), so the clone kept its old pose. Stop the old one first. Never the same idle:
        // replaying it would restart the loop.
        if (playedIdle_ != idle) {
            StopPlayedPose();
        } else if (CurrentPose().holds) {
            return;  // going live: it carries on
        }

        auto* process = copy->GetActorRuntimeData().currentProcess;
        bool played = false;
        if (CurrentPose().holds) {
            played = PlayHoldPose(idle);
        } else if (played = process && process->PlayIdle(copy, idle, nullptr); played) {
            NFFA_DEBUG("Portrait pose {}: PlayIdle ok", name);
        } else if (!idle->animEventName.empty()) {
            played = copy->NotifyAnimationGraph(idle->animEventName);
            logger::warn("Portrait pose {}: PlayIdle failed, NotifyAnimationGraph({}) -> {}", name,
                idle->animEventName.c_str(), played);
        } else {
            logger::warn("Portrait pose {}: PlayIdle failed (no anim event)", name);
        }
        if (played) {
            playedIdle_ = idle;
            playedHolds_ = CurrentPose().holds;
            playedStop_ = CurrentPose().stop;
        }
        poseFailed_ = !played;
    }

    void Stage::PlayEventPose() {
        auto* copy = copy_.get();
        const auto& pose = CurrentPose();
        // Going live applies the pose again. A loop carries on. A one-shot is sent again in case it has
        // ended, but the graph refuses an event for the state it is still in: then it carries on too.
        if (playedEvent_ == pose.ref) {
            if (pose.once) {
                const bool replayed = copy->NotifyAnimationGraph(pose.ref);
                NFFA_DEBUG("Portrait pose {}: {}", pose.ref, replayed ? "replayed" : "still playing, left alone");
            }
            return;
        }
        // FNIS states can follow each other directly, so only a vanilla idle has to end first.
        if (playedIdle_) {
            StopPlayedPose();
        }
        bool sent = copy->NotifyAnimationGraph(pose.ref);
        if (!sent && !playedEvent_.empty() && StopPlayedEvent()) {
            sent = copy->NotifyAnimationGraph(pose.ref);  // from standing this time
        }
        if (sent) {
            NFFA_DEBUG("Portrait pose {}: event sent", pose.ref);
            playedEvent_ = pose.ref;
            return;
        }
        logger::warn("Portrait pose {}: the behavior graph refused the event (behaviors not rebuilt?)", pose.ref);
        poseFailed_ = true;
    }

    bool Stage::StopPlayedEvent() {
        auto* copy = copy_.get();
        if (!copy || playedEvent_.empty()) {
            return true;
        }
        // Back to standing the way animation mods do it. Never swap the clone for this: a fresh one often
        // comes up with a dead graph.
        const bool sent = copy->NotifyAnimationGraph("IdleForceDefaultState");
        SettleAnim(kEventSettleSteps);
        const bool bound = AnimGraphBound(copy);
        NFFA_DEBUG("Portrait pose {}: IdleForceDefaultState after {} -> {}, graph bound={}", CurrentPose().label,
            playedEvent_, sent, bound);
        if (sent && bound) {
            playedEvent_.clear();
            return true;
        }
        return false;
    }

    void Stage::StopPlayedPose() {
        auto* copy = copy_.get();
        if (!copy || !playedIdle_) {
            return;
        }
        // Vanilla idles: plain IdleStop, as Papyrus mods use. Not StopCurrentIdle: the engine never
        // records the clone's idle (currentProcessIdle stays empty), and forced stops can reset the graph.
        // FNIS states ignore it: see StopPlayedEvent.
        // An offset idle (Arms Crossed) only ends on its own event.
        const bool sent = copy->NotifyAnimationGraph(playedStop_);
        SettleAnim(playedHolds_ ? kHoldStopSteps : kStopIdleSteps);
        NFFA_DEBUG("Portrait pose {}: {} after {} -> {}", CurrentPose().label, playedStop_,
            playedIdle_->GetFormEditorID(), sent);
        playedIdle_ = nullptr;
    }

    void Stage::SettleAnim(int steps) {
        auto* copy = copy_.get();
        if (!copy || steps <= 0) {
            return;
        }
        auto* root = copy->Get3D(false);
        for (int i = 0; i < steps; ++i) {
            copy->UpdateAnimation(kSettleStep);
        }
        if (root) {
            RE::NiUpdateData updateData;
            updateData.time = kSettleStep * static_cast<float>(steps);
            root->Update(updateData);
        }
    }

    void Stage::ScheduleBoothTick() {
        if (!Ready() || boothTickPending_.exchange(true)) {
            return;
        }
        const auto gen = boothGen_;
        SKSE::GetTaskInterface()->AddTask([this, gen] {
            boothTickPending_ = false;
            if (gen != boothGen_ || !active_ || !copyReady_) {
                return;
            }
            BoothTick();
        });
    }

    void Stage::BoothTick() {
        // Retake reopens the booth before Magelight finishes leaving the review's UI mode, and that
        // exit turns the stored controls back on: Space jumps instead of going live. Lock again.
        if (controlsLocked_) {
            if (auto* map = RE::ControlMap::GetSingleton(); map && map->IsMovementControlsEnabled()) {
                map->ToggleControls(kLockFlags, false, true);
                logger::info("Portrait stage: controls came back on during the booth; locked again");
            }
        }
        // The engine's own load may finish late and take the graph away again.
        if (boundChecks_ < kBoundCheckTicks) {
            ++boundChecks_;
            if (!AnimGraphBound(copy_.get())) {
                boundChecks_ = kBoundCheckTicks;
                if (ReloadDeadCopy()) {
                    return;
                }
            } else if (boundChecks_ == kBoundCheckTicks) {
                reloads_ = 0;  // healthy: a later clone gets its own tries. Any earlier could reload forever
            }
        }
        // Keep the subject in the player's current look so mouse aim picks the background.
        FaceSubject(false);
        if (!faceGenReady_) {
            ApplyExpression();
        }
        if (!cloneAppearanceSettled_) {
            ++cloneAppearanceWaitTicks_;
            TrySettleCloneAppearance();
            if (!cloneAppearanceSettled_ &&
                (cloneAppearanceWaitTicks_ == 1 || cloneAppearanceWaitTicks_ % 120 == 0)) {
                logger::info("Portrait stage: waiting FaceGen head on {:08X} ticks={}", copyId_,
                    cloneAppearanceWaitTicks_);
            }
        }
        // The head may still be rebuilding when its look settles, so keep checking.
        if (cloneAppearanceSettled_ && ++faceTintTicks_ >= kFaceTintEvery) {
            faceTintTicks_ = 0;
            mission::Engine::Get().SyncCloneFaceTint(target_.get(), copy_.get());
        }
        if (live_) {
            if (auto* copy = copy_.get()) {
                copy->StopMoving(0.0F);
            }
            EnsurePoseHeld();
            SettleAnim(kLiveAnimSteps);
            static_cast<void>(WriteExpression());
            if (++liveTicksSinceSmp_ >= kSmpRebindEvery) {
                liveTicksSinceSmp_ = 0;
                RebindPhysics(copy_.get());
            }
        } else if (expression_ != Expression::Neutral) {
            if (auto* copy = copy_.get()) {
                if (auto* face = copy->GetFaceGenAnimationData(); face && !face->exprOverride) {
                    ApplyExpression();
                }
            }
        }
    }

    void Stage::EnsureFirstPerson() {
        auto* camera = RE::PlayerCamera::GetSingleton();
        if (!camera) {
            return;
        }
        if (!camera->IsInFirstPerson()) {
            wasFirstPerson_ = false;
            camera->ForceFirstPerson();
        } else {
            wasFirstPerson_ = true;
        }
    }

    void Stage::FaceSubject(bool forcePlace) {
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* copy = copy_.get();
        if (!player || !copy) {
            return;
        }
        EnsureFirstPerson();

        const float yaw = player->GetAngleZ();
        constexpr float kYawEps = 0.01F;
        if (!forcePlace && std::abs(std::remainder(yaw - lastPlaceYaw_, 2.0F * kPi)) < kYawEps) {
            return;
        }
        lastPlaceYaw_ = yaw;
        // Place the clone in the player's current view and turn *them* to face the camera.
        // Do not rotate the player — they keep their look / background.
        PlaceCopyInFront(copy);
    }

    void Stage::ClearTimeFrozen() {
        // Booth never sets freezeTime (FaceGen needs KeyframesUpdate dt). Clear leftover if any.
        auto* main = RE::Main::GetSingleton();
        if (!main) {
            return;
        }
        main->GetRuntimeData().freezeTime = false;
    }

    void Stage::EnterScene() {
        LockControls(true);
        EnsureFirstPerson();
        ClearTimeFrozen();
        if (auto* ui = RE::UI::GetSingleton()) {
            if (auto hud = ui->GetMenu(RE::HUDMenu::MENU_NAME); hud && hud->uiMovie && hud->uiMovie->GetVisible()) {
                hud->uiMovie->SetVisible(false);
            }
        }
    }

    void Stage::LeaveScene() {
        ++boothGen_;
        boothTickPending_ = false;
        live_ = false;
        liveTicksSinceSmp_ = 0;
        HideHints();
        ShowHidden();
        LockControls(false);
        ClearTimeFrozen();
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
        // Third arg is alterPOV — keep it identical on lock/unlock so the disable count matches.
        if (on && !controlsLocked_) {
            map->ToggleControls(kLockFlags, false, true);
            controlsLocked_ = true;
        } else if (!on && controlsLocked_) {
            map->ToggleControls(kLockFlags, true, true);
            controlsLocked_ = false;
        }
    }

    void Stage::ForceUnlockControls() {
        LockControls(false);
    }

    void Stage::TrackClone(RE::Actor* copy) {
        if (!copy) {
            return;
        }
        std::lock_guard lock{copyMx_};
        const auto already =
            std::ranges::any_of(trackedClones_, [copy](const auto& p) { return p.get() == copy; });
        if (!already) {
            trackedClones_.emplace_back(copy);
        }
    }

    bool Stage::BeginTeardown(RE::FormID id) {
        std::lock_guard lock{copyMx_};
        return tearingDown_.insert(id).second;
    }

    void Stage::ForgetClone(RE::Actor* copy) {
        std::lock_guard lock{copyMx_};
        if (copy) {
            tearingDown_.erase(copy->GetFormID());
        }
        std::erase_if(trackedClones_, [copy](const auto& p) {
            return !p || p->IsDeleted() || (copy && p.get() == copy);
        });
        std::erase_if(disabledCopies_, [copy](const auto& entry) {
            const auto& p = entry.first;
            return !p || p->IsDeleted() || (copy && p.get() == copy);
        });
    }

    void Stage::QueueHardDelete(RE::NiPointer<RE::Actor> copy, bool force) {
        if (!copy || copy->IsDeleted()) {
            ForgetClone(copy.get());
            return;
        }
        // Clones are PlaceAtMe refs (FF......). Never delete anything else, whatever marks it.
        if (!copy->IsDynamicForm()) {
            logger::error("Portrait stage: refusing to delete {:08X}, not a portrait clone", copy->GetFormID());
            ForgetClone(copy.get());
            return;
        }
        // A clone already on its way out is left to that teardown: a second pass would silence a
        // disabled actor, whose sound data is gone (crash in the engine's dialogue stop on 1.7).
        if (!BeginTeardown(copy->GetFormID()) && !force) {
            return;
        }
        if (!copy->IsDisabled()) {
            SilenceCloneAudio(copy.get());
            if (auto* object = copy->Get3D()) {
                object->SetAppCulled(true);
            }
            copy->Disable();
            logger::info("Portrait stage: disabled copy {:08X}: {}", copy->GetFormID(), SaveState(copy.get()));
        }
        const auto id = copy->GetFormID();
        // Give the engine time to drop a disabled actor from processing before deleting it.
        QueueSetDelete(std::move(copy), id, 0);
    }

    void Stage::QueueSetDelete(RE::NiPointer<RE::Actor> copy, RE::FormID id, int waits) {
        std::thread([this, copy = std::move(copy), id, waits, world = worldGen_.load()]() mutable {
            std::this_thread::sleep_for(kCopySetDeleteDelay);
            auto* tasks = SKSE::GetTaskInterface();
            if (!tasks) {
                return;
            }
            tasks->AddTask([this, copy = std::move(copy), id, waits, world]() mutable {
                if (world != worldGen_) {
                    return;
                }
                if (!copy || copy->IsDeleted()) {
                    ForgetClone(copy.get());
                    return;
                }
                if (StillProcessed(copy.get())) {
                    if (waits == 0) {
                        logger::info("Portrait stage: copy {:08X} is still being processed; delete waits", id);
                    }
                    if (waits < kMaxDeleteWaits) {
                        QueueSetDelete(std::move(copy), id, waits + 1);
                    } else {
                        // Stays tracked and disabled; OnSave removes it.
                        logger::warn("Portrait stage: copy {:08X} never left processing; left disabled", id);
                    }
                    return;
                }
                DeleteMarked(copy.get());
                ForgetClone(copy.get());
                logger::info("Portrait stage: deleted copy {:08X} after {} extra waits: {}", id, waits,
                    SaveState(copy.get()));
                if (const auto* base = copy->GetActorBase()) {
                    QueueMarkCheck(id, base->GetFormID(), 1);
                }
            });
        }).detach();
    }

    void Stage::QueueMarkCheck(RE::FormID id, RE::FormID base, int check) {
        // By ID, not by pointer: holding on to the copy would keep the engine from dropping it.
        std::thread([this, id, base, check, world = worldGen_.load()] {
            std::this_thread::sleep_for(kMarkCheckEvery);
            auto* tasks = SKSE::GetTaskInterface();
            if (!tasks) {
                return;
            }
            tasks->AddTask([this, id, base, check, world] {
                if (world != worldGen_) {
                    return;
                }
                auto* copy = RE::TESForm::LookupByID<RE::Actor>(id);
                const auto* now = copy ? copy->GetActorBase() : nullptr;
                if (!now || now->GetFormID() != base || !copy->IsDeleted()) {
                    NFFA_DEBUG("Portrait stage: copy {:08X} is gone, check {}", id, check);
                    return;
                }
                if (!FlagsMarked(copy)) {
                    const auto before = SaveState(copy);
                    const bool took = MarkAgain(copy);
                    logger::warn("Portrait stage: copy {:08X} lost its deleted mark by check {} ({}); marked again: {}",
                        id, check, before, took);
                } else {
                    NFFA_DEBUG("Portrait stage: copy {:08X} check {}: {}", id, check, SaveState(copy));
                }
                if (check < kMarkChecks) {
                    QueueMarkCheck(id, base, check + 1);
                }
            });
        }).detach();
    }

    bool Stage::IsPortraitClone(const RE::Actor* actor) const {
        if (!actor || actor->IsPlayerRef() || !actor->IsDynamicForm()) {
            return false;
        }
        std::lock_guard lock{copyMx_};
        if (copyId_ != 0 && actor->GetFormID() == copyId_) {
            return true;
        }
        if (std::ranges::any_of(trackedClones_, [actor](const auto& p) { return p.get() == actor; })) {
            return true;
        }
        if (const auto* base = actor->GetActorBase(); base && ledger_.Has(actor->GetFormID(), base->GetFormID())) {
            return true;
        }
        return std::ranges::any_of(disabledCopies_,
                                   [actor](const auto& entry) { return entry.first.get() == actor; });
    }

    std::vector<std::uint32_t> Stage::LedgerWords() const {
        std::lock_guard lock{copyMx_};
        return ledger_.ToWords();
    }

    void Stage::LoadLedger(std::span<const std::uint32_t> words) {
        std::lock_guard lock{copyMx_};
        ledger_.FromWords(words);
        logger::info("Portrait stage: {} booth copies on record in this save", ledger_.Records().size());
    }

    void Stage::Revert() {
        ++worldGen_;
        std::lock_guard lock{copyMx_};
        ledger_.Clear();
        // IDs come back with the next save, so none of these may outlive this one.
        trackedClones_.clear();
        disabledCopies_.clear();
        tearingDown_.clear();
    }

    namespace {
        // The roster's own references, and the NPCs of those placed by a plugin. An NPC whose follower was
        // itself made at runtime is left out: there is no telling which one is real.
        void ReadRoster(std::unordered_set<RE::FormID>& refs, std::unordered_set<RE::FormID>& bases) {
            constexpr RE::FormID kSeraRef = 0x821;
            auto followers = game::EnumerateStoredFollowers();
            if (auto* data = RE::TESDataHandler::GetSingleton()) {
                if (auto* sera = data->LookupForm<RE::Actor>(kSeraRef, kEsp)) {
                    followers.push_back(sera);
                }
            }
            std::unordered_set<RE::FormID> unsure;
            for (auto* actor : followers) {
                const auto* base = actor->GetActorBase();
                if (!base) {
                    continue;
                }
                refs.insert(actor->GetFormID());
                (actor->IsDynamicForm() ? unsure : bases).insert(base->GetFormID());
            }
            for (const auto id : unsure) {
                bases.erase(id);
            }
        }
    }

    CopyFacts Stage::FactsOf(RE::Actor* actor, const std::unordered_set<RE::FormID>& roster,
        const std::unordered_set<RE::FormID>& followerBases) const {
        CopyFacts facts;
        const auto* base = actor ? actor->GetActorBase() : nullptr;
        if (!base || actor->IsPlayerRef()) {
            return facts;  // nothing set: never a leftover
        }
        const auto id = actor->GetFormID();
        facts.runtimeMade = actor->IsDynamicForm();
        facts.deleted = actor->IsDeleted();
        facts.disabled = actor->IsDisabled();
        facts.teammate = actor->IsPlayerTeammate();
        facts.onRoster = roster.contains(id);
        facts.sharesFollower = followerBases.contains(base->GetFormID());
        facts.commanded = actor->IsCommandedActor() || actor->IsSummoned();
        facts.inQuest = actor->extraList.HasType(RE::ExtraDataType::kAliasInstanceArray);
        std::lock_guard lock{copyMx_};
        facts.inBooth = copyId_ != 0 && id == copyId_;
        facts.recorded = ledger_.Has(id, base->GetFormID());
        return facts;
    }

    void Stage::RemoveLeftover(RE::Actor* copy) {
        TrackClone(copy);
        QueueHardDelete(RE::NiPointer<RE::Actor>{ copy });
    }

    void Stage::SweepRecorded() {
        std::vector<CopyRecord> records;
        {
            std::lock_guard lock{copyMx_};
            records = ledger_.Records();
        }
        std::vector<RE::Actor*> back;
        for (const auto& record : records) {
            auto* form = RE::TESForm::LookupByID(record.ref);
            if (!form) {
                continue;  // gone, or its cell isn't loaded: no telling which
            }
            auto* actor = form->As<RE::Actor>();
            const auto* base = actor ? actor->GetActorBase() : nullptr;
            std::lock_guard lock{copyMx_};
            if (!base || base->GetFormID() != record.base) {
                ledger_.Drop(record.ref);  // the ID belongs to something else now
            } else if (!actor->IsDeleted() && !tearingDown_.contains(record.ref)) {
                back.push_back(actor);
            }
        }
        if (back.empty()) {
            return;
        }
        std::unordered_set<RE::FormID> roster;
        std::unordered_set<RE::FormID> bases;
        ReadRoster(roster, bases);
        for (auto* actor : back) {
            if (IsRecordedLeftover(FactsOf(actor, roster, bases))) {
                logger::info("Portrait stage: copy {:08X} ({}) came back with the save (flags {:08X}); removing it",
                    actor->GetFormID(), actor->GetName(), actor->GetFormFlags());
                RemoveLeftover(actor);
            }
        }
    }

    // Last chance before the save is written: the engine writes the deleted and disabled flags only for a form
    // marked as changed, and a copy saved without them comes back alive. See WhilePersistent.
    void Stage::KeepDeletedInSave() {
        std::vector<CopyRecord> records;
        {
            std::lock_guard lock{copyMx_};
            records = ledger_.Records();
        }
        std::size_t present = 0;
        std::size_t remarked = 0;
        std::size_t refused = 0;
        std::size_t alive = 0;
        for (const auto& record : records) {
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(record.ref);
            const auto* base = actor ? actor->GetActorBase() : nullptr;
            if (!base || base->GetFormID() != record.base || !actor->IsDynamicForm()) {
                continue;
            }
            ++present;
            logger::debug("Portrait stage: saving with copy {:08X} ({}): {} 3d={} processed={}", record.ref,
                actor->GetName(), SaveState(actor), actor->Is3DLoaded(), StillProcessed(actor));
            if (!actor->IsDeleted()) {
                ++alive;
            } else if (!FlagsMarked(actor)) {
                ++remarked;
                if (!MarkAgain(actor)) {
                    ++refused;
                    logger::warn("Portrait stage: copy {:08X} can't be marked deleted; it may come back with this save",
                        record.ref);
                }
            }
        }
        if (present > 0) {
            logger::info("Portrait stage: saving with {} booth copies in memory: {} not deleted, {} had lost their "
                         "deleted mark, {} of those still have",
                present, alive, remarked, refused);
        }
    }

    std::vector<Stage::StuckCopy> Stage::FindStuckCopies() const {
        std::unordered_set<RE::FormID> roster;
        std::unordered_set<RE::FormID> bases;
        ReadRoster(roster, bases);
        std::vector<RE::Actor*> made;
        {
            const auto& [forms, formsLock] = RE::TESForm::GetAllForms();
            const RE::BSReadLockGuard guard{ formsLock };
            if (forms) {
                for (const auto& [id, form] : *forms) {
                    if (id >= 0xFF000000 && form) {
                        if (auto* actor = form->As<RE::Actor>()) {
                            made.push_back(actor);
                        }
                    }
                }
            }
        }
        std::vector<StuckCopy> stuck;
        for (auto* actor : made) {
            const auto facts = FactsOf(actor, roster, bases);
            const bool leftover = IsLikelyLeftover(facts);
            if (leftover) {
                stuck.push_back({ actor->GetFormID(), actor->GetName() });
            }
            if (facts.recorded || facts.sharesFollower) {
                logger::info("Portrait stage: {} {:08X} ({}): recorded={} deleted={} disabled={} teammate={} roster={} "
                             "summoned={} quest={}",
                    leftover ? "stuck copy" : "not a stuck copy", actor->GetFormID(), actor->GetName(), facts.recorded,
                    facts.deleted, facts.disabled, facts.teammate, facts.onRoster, facts.commanded, facts.inQuest);
            }
        }
        std::ranges::sort(stuck, {}, &StuckCopy::name);
        return stuck;
    }

    std::size_t Stage::RemoveStuckCopies(std::span<const RE::FormID> ids) {
        std::size_t removed = 0;
        for (const auto& copy : FindStuckCopies()) {
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(copy.id);
            const auto* base = actor ? actor->GetActorBase() : nullptr;
            if (!base || std::ranges::find(ids, copy.id) == ids.end()) {
                continue;
            }
            {
                // If this one comes back too, the sweep now knows it.
                std::lock_guard lock{copyMx_};
                ledger_.Add(copy.id, base->GetFormID());
            }
            logger::info("Portrait stage: removing stuck copy {:08X} ({})", copy.id, copy.name);
            RemoveLeftover(actor);
            ++removed;
        }
        return removed;
    }

    void Stage::CleanLegacyCloneFaction() {
        auto* fac = PortraitCloneFaction();
        auto* lists = RE::ProcessLists::GetSingleton();
        if (!fac || !lists) {
            return;
        }

        // Base records first, once per load: every follower photographed on 1.7 carries the tag there.
        // The change flag makes the save keep the cleaned list.
        const auto cleanBase = [fac](RE::TESNPC* npc) {
            if (!npc) {
                return;
            }
            auto& factions = npc->factions;
            bool removed = false;
            for (std::uint32_t i = factions.size(); i-- > 0;) {
                if (factions[i].faction == fac) {
                    factions.erase(factions.begin() + i);
                    removed = true;
                }
            }
            if (removed) {
                npc->AddChange(RE::TESNPC::ChangeFlags::kFactions);
                logger::info("Portrait stage: removed the old clone faction from {} ({:08X})",
                    npc->GetName(), npc->GetFormID());
            }
        };
        if (legacyBasesPending_) {
            legacyBasesPending_ = false;
            if (auto* data = RE::TESDataHandler::GetSingleton()) {
                for (auto* npc : data->GetFormArray<RE::TESNPC>()) {
                    cleanBase(npc);
                }
            }
        }

        const auto liveId = copyId_;
        lists->ForAllActors([this, fac, liveId, &cleanBase](RE::Actor* actor) {
            if (!actor || actor->IsPlayerRef() || actor->IsDeleted()) {
                return RE::BSContainer::ForEachResult::kContinue;
            }
            cleanBase(actor->GetActorBase());  // runtime-made bases are not in the form array
            if (!actor->IsInFaction(fac)) {
                return RE::BSContainer::ForEachResult::kContinue;
            }
            // Still tagged with every base clean: the tag is on the reference, as on an old clone.
            if (!actor->IsDynamicForm()) {
                actor->RemoveFromFaction(fac);
                logger::info("Portrait stage: removed the old clone faction from {:08X}", actor->GetFormID());
                return RE::BSContainer::ForEachResult::kContinue;
            }
            if ((liveId != 0 && actor->GetFormID() == liveId) || (active_ && copy_.get() == actor)) {
                return RE::BSContainer::ForEachResult::kContinue;
            }
            logger::info("Portrait stage: sweeping old tagged clone {:08X}", actor->GetFormID());
            TrackClone(actor);
            {
                std::lock_guard lock{copyMx_};
                disabledCopies_.emplace_back(actor, std::chrono::steady_clock::now());
            }
            QueueHardDelete(RE::NiPointer<RE::Actor>{actor});
            return RE::BSContainer::ForEachResult::kContinue;
        });
    }

    void Stage::SweepOrphans() {
        if (active_) {
            // Age out delayed deletes that never finished while a new booth is open.
            std::vector<RE::NiPointer<RE::Actor>> stale;
            {
                std::lock_guard lock{copyMx_};
                const auto now = std::chrono::steady_clock::now();
                std::erase_if(disabledCopies_, [&](const auto& entry) {
                    if (!entry.first || entry.first->IsDeleted()) {
                        return true;
                    }
                    if (now - entry.second < kDisabledCopyStale) {
                        return false;
                    }
                    stale.push_back(entry.first);
                    return true;
                });
            }
            for (auto& copy : stale) {
                logger::info("Portrait stage: force-finishing stale delete {:08X}", copy->GetFormID());
                QueueHardDelete(std::move(copy), /*force=*/true);
            }
            return;
        }

        std::vector<RE::NiPointer<RE::Actor>> pending;
        {
            std::lock_guard lock{copyMx_};
            for (auto& entry : disabledCopies_) {
                if (entry.first && !entry.first->IsDeleted()) {
                    pending.push_back(entry.first);
                }
            }
            disabledCopies_.clear();
            for (auto& tracked : trackedClones_) {
                if (!tracked || tracked->IsDeleted()) {
                    continue;
                }
                if (copyId_ != 0 && tracked->GetFormID() == copyId_) {
                    continue;
                }
                pending.push_back(tracked);
            }
            std::erase_if(trackedClones_, [](const auto& p) { return !p || p->IsDeleted(); });
        }
        for (auto& copy : pending) {
            {
                std::lock_guard lock{copyMx_};
                if (tearingDown_.contains(copy->GetFormID())) {
                    continue;
                }
            }
            logger::info("Portrait stage: sweeping tracked orphan clone {:08X}", copy->GetFormID());
            QueueHardDelete(std::move(copy));
        }
        SweepRecorded();
        CleanLegacyCloneFaction();
    }

    void Stage::DeleteCopy() {
        auto copy = std::move(copy_);
        copyId_ = 0;
        copyReady_ = false;
        if (!copy) {
            return;
        }
        copy->ClearExpressionOverride();
        SilenceCloneAudio(copy.get());
        // Cull so the grab is gone; keep 3D alive until audio drops moving emitters.
        if (auto* object = copy->Get3D()) {
            object->SetAppCulled(true);
        }
        const auto id = copy->GetFormID();
        BeginTeardown(id);
        {
            std::lock_guard lock{copyMx_};
            disabledCopies_.emplace_back(copy, std::chrono::steady_clock::now());
        }
        logger::info("Portrait stage: silenced+hidden copy {:08X}, disable in {}ms", id,
                     std::chrono::duration_cast<std::chrono::milliseconds>(kCopyDeleteDelay).count());
        std::thread([this, copy = std::move(copy), world = worldGen_.load()]() mutable {
            std::this_thread::sleep_for(kCopyDeleteDelay);
            auto* tasks = SKSE::GetTaskInterface();
            if (!tasks) {
                return;
            }
            tasks->AddTask([this, copy = std::move(copy), world]() mutable {
                if (world != worldGen_) {
                    return;
                }
                if (!copy || copy->IsDeleted()) {
                    ForgetClone(copy.get());
                    return;
                }
                SilenceCloneAudio(copy.get());
                const auto id = copy->GetFormID();
                // Keep faction mark until SetDelete so orphans stay findable.
                copy->Disable();
                logger::info("Portrait stage: disabled copy {:08X}, delete in {}ms: {}", id,
                             std::chrono::duration_cast<std::chrono::milliseconds>(kCopySetDeleteDelay).count(),
                             SaveState(copy.get()));
                QueueSetDelete(std::move(copy), id, 0);
            });
        }).detach();
    }

    void Stage::FlushDisabledCopies() {
        // End/save/load: tear down any still-pending delayed deletes now (two-step).
        std::vector<RE::NiPointer<RE::Actor>> pending;
        {
            std::lock_guard lock{copyMx_};
            for (auto& entry : disabledCopies_) {
                if (entry.first && !entry.first->IsDeleted()) {
                    pending.push_back(entry.first);
                }
            }
            disabledCopies_.clear();
        }
        if (pending.empty()) {
            return;
        }
        auto* tasks = SKSE::GetTaskInterface();
        if (!tasks) {
            return;
        }
        tasks->AddTask([this, pending = std::move(pending), world = worldGen_.load()]() mutable {
            if (world != worldGen_) {
                return;
            }
            for (auto& copy : pending) {
                QueueHardDelete(std::move(copy));
            }
        });
    }

    bool Stage::Take() {
        if (!Ready()) {
            if (active_) {
                Notify("Portrait clone is still loading");
            }
            return false;
        }
        if (live_) {
            SetLive(false);
        } else {
            FreezeClone();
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
        shotImportedPose_ = CurrentPose().imported && !poseFailed_;
        shotPose_ = CurrentPose();
        shotExpression_ = expression_;
        return true;
    }

    void Stage::Quit() {
        if (!active_) {
            ForceUnlockControls();
            return;
        }
        End();
        OnBoothCancelled();
        Notify("Portrait cancelled");
    }
}
