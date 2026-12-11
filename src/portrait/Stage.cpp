#include "portrait/Stage.h"

#include "Debug.h"
#include "game/Park.h"
#include "mutation/HairTintApply.h"
#include "portrait/BodySync.h"
#include "portrait/BoothUi.h"
#include "portrait/Capture.h"
#include "portrait/SmpPhysics.h"
#include "portrait/Stem.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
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
        constexpr auto kCopy3DTimeout = 5s;
        // Audio thread still tracks NiAVObject followers after cull; 500ms alone was not
        // enough (Neisa / Adventurer AV at SkyrimSE+0CB5C5E / +0CB5C61).
        constexpr auto kCopyDeleteDelay = 1500ms;   // after StopMovingSound + cull
        constexpr auto kCopySetDeleteDelay = 500ms; // after Disable, before SetDelete
        constexpr auto kDisabledCopyStale = 5s;     // orphan pump force-finishes past this
        constexpr const char* kEsp = "NFFAdventures.esp";
        constexpr RE::FormID kPortraitCloneFac = 0x876;

        RE::TESFaction* PortraitCloneFaction() {
            auto* data = RE::TESDataHandler::GetSingleton();
            return data ? data->LookupForm<RE::TESFaction>(kPortraitCloneFac, kEsp) : nullptr;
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
        constexpr int kSettleBurstSteps = 12;    // brief AI-on settle when not holding Space
        constexpr int kRemeshSettleSteps = 90;   // after DoReset3D the graph needs real settle
        constexpr int kRemeshRecoverTicks = 180; // ~3s Present ticks with AI on before freeze
        constexpr int kLiveAnimSteps = 1;        // ~realtime while Space held
        constexpr float kSettleStep = 1.0F / 60.0F;
        constexpr int kSmpRebindEvery = 12;

        // #region agent log
        constexpr const char* kAgentLogPath =
            R"(m:\Repositories\personal (github)\skyrim-outfit-cannon\.cursor\debug-cacf31.log)";

        const char* IdleEditorId(RE::Actor* actor) {
            if (!actor) {
                return "null-actor";
            }
            auto* process = actor->GetActorRuntimeData().currentProcess;
            if (!process) {
                return "no-process";
            }
            if (!process->high) {
                return "no-high";
            }
            auto* idle = process->high->currentProcessIdle;
            if (!idle) {
                return "null-idle";
            }
            const char* edid = idle->GetFormEditorID();
            return edid && *edid ? edid : "idle-no-edid";
        }

        bool SampleLeftHand(RE::Actor* actor, float& outLat, float& outDz) {
            outLat = outDz = 0.0F;
            if (!actor || !actor->Is3DLoaded()) {
                return false;
            }
            auto* hand = actor->GetNodeByName(RE::BSFixedString("NPC L Hand [LHand]"));
            if (!hand) {
                return false;
            }
            const auto handPos = hand->world.translate;
            const auto origin = actor->GetPosition();
            const float dx = handPos.x - origin.x;
            const float dy = handPos.y - origin.y;
            outLat = std::sqrt(dx * dx + dy * dy);
            outDz = handPos.z - origin.z;
            return true;
        }

        void AgentPoseLog(const char* hypothesisId, const char* location, const char* message, const char* dataJson) {
            try {
                std::ofstream out(kAgentLogPath, std::ios::app);
                if (out) {
                    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                                        std::chrono::system_clock::now().time_since_epoch())
                                        .count();
                    out << "{\"sessionId\":\"cacf31\",\"runId\":\"nffa-h2\",\"hypothesisId\":\"" << hypothesisId
                        << "\",\"location\":\"" << location << "\",\"message\":\"" << message << "\",\"data\":"
                        << dataJson << ",\"timestamp\":" << ms << "}\n";
                }
            } catch (...) {
            }
            logger::info("pose-debug [{}] {} {}", hypothesisId, message, dataJson);
        }
        // #endregion

        using UEFlag = RE::UserEvents::USER_EVENT_FLAG;
        using FaceExpr = RE::BSFaceGenKeyframeMultiple::Expression;

        struct PoseDef {
            Pose pose;
            const char* editorId;  // TESIdleForm editor ID (always PlayIdle — never stop-only)
        };

        // IdleStand: IdleStop_Loose PlayIdle always failed (0.34.27 logs). Use a real
        // standing idle that PlayIdle accepts. Soft SMP rebind after pose — full
        // DynamicHDT reload was wiping bones right after PlayIdle.
        constexpr PoseDef kPoses[] = {
            { Pose::IdleStand, "IdleWarmHands" },
            { Pose::IdleWarmHands, "IdleWarmHands" },
            { Pose::IdleStudy, "IdleStudy" },
            { Pose::IdleExamine, "IdleExamine" },
            { Pose::IdleGetAttention, "IdleGetAttention" },
            { Pose::IdleNervous, "IdleNervous" },
            { Pose::IdleNoteRead, "IdleNoteRead" },
        };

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
        expression_ = Expression::Neutral;
        live_ = false;
        faceGenReady_ = false;
        cloneAppearanceSettled_ = false;
        cloneAppearanceWaitTicks_ = 0;
        cloneFaceRepairDone_ = false;
        faceRemeshed_ = false;
        poseRecoverTicks_ = 0;
        doNothingPinned_ = false;
        liveTicksSinceSmp_ = 0;
        boothTickPending_ = false;
        RestoreSkinHeadSlots();
        ++boothGen_;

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
        DeleteCopy();
        FlushDisabledCopies();
        target_.reset();
        targetId_ = 0;
        active_ = false;
        copyReady_ = false;
        live_ = false;
        faceGenReady_ = false;
        cloneAppearanceSettled_ = false;
        cloneAppearanceWaitTicks_ = 0;
        cloneFaceRepairDone_ = false;
        faceRemeshed_ = false;
        poseRecoverTicks_ = 0;
        doNothingPinned_ = false;
        liveTicksSinceSmp_ = 0;
        expression_ = Expression::Neutral;
        pose_ = Pose::IdleStand;
        ForceUnlockControls();
    }

    void Stage::Abandon() {
        End();
        FlushDisabledCopies();
        lastTargetId_ = 0;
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
            if (!copy || copy->IsDeleted()) {
                continue;
            }
            SilenceCloneAudio(copy.get());
            if (!copy->IsDisabled()) {
                copy->Disable();
            }
            copy->SetDelete(true);
            UnmarkCloneFaction(copy.get());
            ForgetClone(copy.get());
            logger::info("Portrait stage: save-path deleted copy {:08X}", copy->GetFormID());
        }
        SweepFactionClones();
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

        // #region agent log
        {
            const auto* st = target->AsActorState();
            float lat = 0, dz = 0;
            const bool hand = SampleLeftHand(target, lat, dz);
            char data[640];
            std::snprintf(data, sizeof(data),
                "{\"stage\":\"target-pre-place\",\"formId\":\"%08X\",\"idle\":\"%s\",\"moving\":%s,\"combat\":%s,"
                "\"drawn\":%s,\"teammate\":%s,\"parked\":%s,\"handOk\":%s,\"handLat\":%.2f,\"handDz\":%.2f}",
                target->GetFormID(), IdleEditorId(target), target->IsMoving() ? "true" : "false",
                target->IsInCombat() ? "true" : "false", st && st->IsWeaponDrawn() ? "true" : "false",
                target->IsPlayerTeammate() ? "true" : "false",
                game::IsParked(target->GetFormID()) ? "true" : "false", hand ? "true" : "false", lat, dz);
            AgentPoseLog("A,F", "Stage.cpp:SpawnCopy:pre", "anim-snapshot", data);
        }
        // #endregion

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
        MarkCloneFaction(copy);
        TrackClone(copy);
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
            // One repair pass only — do not spin FaceGen remeshes (hurts shared ActorBase).
            if (CloneHeadIncomplete(CountHeadLikeGeoms(copy), subjectGeoms) && !cloneFaceRepairDone_) {
                return;
            }
        }
        // Morphs/MTF mirror + ApplyBoothAppearance even if clone head stayed incomplete.
        SyncCloneBody(target, copy, /*mirrorOBody=*/false);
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
                if ((mask & static_cast<std::uint32_t>(Slot::kHead)) != 0) {
                    armor->RemoveSlotFromMask(Slot::kHead);
                }
                if ((mask & static_cast<std::uint32_t>(Slot::kHair)) != 0) {
                    armor->RemoveSlotFromMask(Slot::kHair);
                }
                if ((mask & static_cast<std::uint32_t>(Slot::kLongHair)) != 0) {
                    armor->RemoveSlotFromMask(Slot::kLongHair);
                }
                skinHeadRestores_.push_back({ armor, mask });
                changed = true;
                logger::info("Portrait stage: cleared face slots on skin-like {:08X} (was {:08X}) for clone {:08X}",
                    armor->GetFormID(), mask, copy->GetFormID());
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
            // #region agent log
            {
                char data[256];
                std::snprintf(data, sizeof(data),
                    "{\"stage\":\"face-repair-skip\",\"formId\":\"%08X\",\"headGeoms\":%u,\"subjectGeoms\":%u,"
                    "\"didReset3D\":false}",
                    copy->GetFormID(), headGeomsBefore, subjectGeoms);
                AgentPoseLog("C", "Stage.cpp:EnsureCloneFaceHead:skip", "face-repair", data);
            }
            // #endregion
            return false;
        }

        // H2: clear blocking slots then soft Update3DModel first. DoReset3D kills the
        // behavior graph (T-pose); only remesh if the soft path still lacks FaceGen.
        // #region agent log
        {
            float lat = 0, dz = 0;
            const bool hand = SampleLeftHand(copy, lat, dz);
            char data[320];
            std::snprintf(data, sizeof(data),
                "{\"stage\":\"face-repair-before-soft\",\"formId\":\"%08X\",\"handOk\":%s,\"handLat\":%.2f,"
                "\"handDz\":%.2f,\"idle\":\"%s\"}",
                copy->GetFormID(), hand ? "true" : "false", lat, dz, IdleEditorId(copy));
            AgentPoseLog("H2", "Stage.cpp:EnsureCloneFaceHead:pre-soft", "face-repair", data);
        }
        // #endregion
        copy->Update3DModel();
        if (!copy->Is3DLoaded()) {
            copy->Load3D(false);
        }
        ForceFadeVisible(copy);

        const auto softGeoms = CountHeadLikeGeoms(copy);
        const bool softOk = !CloneHeadIncomplete(softGeoms, subjectGeoms);
        logger::info("Portrait stage: EnsureCloneFaceHead soft {:08X} headGeoms={} ok={}", copy->GetFormID(), softGeoms,
            softOk);
        // #region agent log
        {
            float lat = 0, dz = 0;
            const bool hand = SampleLeftHand(copy, lat, dz);
            char data[360];
            std::snprintf(data, sizeof(data),
                "{\"stage\":\"face-repair-after-soft\",\"formId\":\"%08X\",\"headGeoms\":%u,\"ok\":%s,"
                "\"didReset3D\":false,\"handOk\":%s,\"handLat\":%.2f,\"handDz\":%.2f,\"idle\":\"%s\"}",
                copy->GetFormID(), softGeoms, softOk ? "true" : "false", hand ? "true" : "false", lat, dz,
                IdleEditorId(copy));
            AgentPoseLog("H2", "Stage.cpp:EnsureCloneFaceHead:post-soft", "face-repair", data);
        }
        // #endregion
        if (softOk) {
            faceRemeshed_ = false;
            return true;
        }

        // Soft path left FaceGen incomplete — FaceGen ON remesh loads facegeom nif.
        // #region agent log
        {
            char data[200];
            std::snprintf(data, sizeof(data),
                "{\"stage\":\"face-repair-soft-fallback\",\"formId\":\"%08X\",\"softGeoms\":%u,\"subjectGeoms\":%u}",
                copy->GetFormID(), softGeoms, subjectGeoms);
            AgentPoseLog("H2", "Stage.cpp:EnsureCloneFaceHead:soft-fallback", "face-repair", data);
        }
        // #endregion
        copy->DoReset3D(false);
        copy->Update3DModel();
        if (!copy->Is3DLoaded()) {
            copy->Load3D(false);
        }
        ForceFadeVisible(copy);
        faceRemeshed_ = true;
        // Remesh kills the behavior graph mid-bind/T-pose. Re-seed default idle before ApplyPose.
        copy->EnableAI(true);
        PinDoNothing();
        copy->NotifyAnimationGraph("IdleForceDefaultState");
        SettleAnim(kSettleBurstSteps);

        const auto headGeoms = CountHeadLikeGeoms(copy);
        const bool ok = !CloneHeadIncomplete(headGeoms, subjectGeoms);
        logger::info("Portrait stage: EnsureCloneFaceHead remesh {:08X} -> headGeoms={} ok={} (anim reseeded)",
            copy->GetFormID(), headGeoms, ok);
        // #region agent log
        {
            float lat = 0, dz = 0;
            const bool hand = SampleLeftHand(copy, lat, dz);
            char data[360];
            std::snprintf(data, sizeof(data),
                "{\"stage\":\"face-repair-after-reset\",\"formId\":\"%08X\",\"headGeoms\":%u,\"ok\":%s,"
                "\"didReset3D\":true,\"reseeded\":true,\"handOk\":%s,\"handLat\":%.2f,\"handDz\":%.2f,\"idle\":\"%s\"}",
                copy->GetFormID(), headGeoms, ok ? "true" : "false", hand ? "true" : "false", lat, dz,
                IdleEditorId(copy));
            AgentPoseLog("H2,C,D,G", "Stage.cpp:EnsureCloneFaceHead:post-reset", "face-repair", data);
        }
        // #endregion
        return ok;
    }

    const char* Stage::PoseName(Pose pose) {
        switch (pose) {
        case Pose::IdleStand:
            return "IdleStand";
        case Pose::IdleWarmHands:
            return "IdleWarmHands";
        case Pose::IdleStudy:
            return "IdleStudy";
        case Pose::IdleExamine:
            return "IdleExamine";
        case Pose::IdleGetAttention:
            return "IdleGetAttention";
        case Pose::IdleNervous:
            return "IdleNervous";
        case Pose::IdleNoteRead:
            return "IdleNoteRead";
        default:
            return "IdleStand";
        }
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
        ShowHints(TargetDisplayName(), ExpressionName(expression_), PoseName(pose_), live_);
    }

    void Stage::SetPose(Pose pose) {
        pose_ = pose;
        if (copyReady_) {
            ApplyPose();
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
        SetPose(CycleEnum(pose_, delta, static_cast<std::uint8_t>(Pose::Count)));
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
        const char* editorId = nullptr;
        for (const auto& def : kPoses) {
            if (def.pose == pose_) {
                editorId = def.editorId;
                break;
            }
        }
        if (!editorId) {
            return nullptr;
        }
        return RE::TESForm::LookupByEditorID<RE::TESIdleForm>(editorId);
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
                PoseName(pose_));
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

        const char* editorId = nullptr;
        for (const auto& def : kPoses) {
            if (def.pose == pose_) {
                editorId = def.editorId;
                break;
            }
        }

        // Sheathe so idles aren't fighting a combat-ready graph (current followers often drawn).
        copy->DrawWeaponMagicHands(false);

        // #region agent log
        {
            const auto* st = copy->AsActorState();
            auto* target = target_.get();
            float lat = 0, dz = 0;
            const bool hand = SampleLeftHand(copy, lat, dz);
            char data[640];
            std::snprintf(data, sizeof(data),
                "{\"stage\":\"apply-pose-before\",\"formId\":\"%08X\",\"pose\":\"%s\",\"editorId\":\"%s\","
                "\"idle\":\"%s\",\"ai\":%s,\"cloneDrawn\":%s,\"targetTeammate\":%s,\"targetParked\":%s,"
                "\"handOk\":%s,\"handLat\":%.2f,\"handDz\":%.2f,\"faceRepairDone\":%s}",
                copy->GetFormID(), PoseName(pose_), editorId ? editorId : "(none)", IdleEditorId(copy),
                copy->IsAIEnabled() ? "true" : "false", st && st->IsWeaponDrawn() ? "true" : "false",
                target && target->IsPlayerTeammate() ? "true" : "false",
                target && game::IsParked(target->GetFormID()) ? "true" : "false", hand ? "true" : "false", lat, dz,
                cloneFaceRepairDone_ ? "true" : "false");
            AgentPoseLog("B,C,D,E,F", "Stage.cpp:ApplyPose:before", "apply-pose", data);
        }
        // #endregion

        WakeCloneAi();

        auto* process = copy->GetActorRuntimeData().currentProcess;
        if (!editorId) {
            if (process) {
                process->StopCurrentIdle(copy, true);
            }
            if (!live_) {
                SettleAnim(kSettleBurstSteps);
                FreezeClone();
                RebindPhysics(copy, false);  // soft — full wipe kills the settled pose
            } else {
                copy->StopMoving(0.0F);
            }
            // #region agent log
            {
                float lat = 0, dz = 0;
                const bool hand = SampleLeftHand(copy, lat, dz);
                char data[400];
                std::snprintf(data, sizeof(data),
                    "{\"stage\":\"apply-pose-after\",\"path\":\"stop-idle\",\"formId\":\"%08X\",\"pose\":\"%s\","
                    "\"idle\":\"%s\",\"handOk\":%s,\"handLat\":%.2f,\"handDz\":%.2f}",
                    copy->GetFormID(), PoseName(pose_), IdleEditorId(copy), hand ? "true" : "false", lat, dz);
                AgentPoseLog("B,D,E", "Stage.cpp:ApplyPose:after-stop", "apply-pose", data);
            }
            // #endregion
            return;
        }

        auto* idle = RE::TESForm::LookupByEditorID<RE::TESIdleForm>(editorId);
        if (!idle || !process) {
            logger::warn("Portrait pose {}: idle form missing or no AI process", editorId);
            if (process) {
                process->StopCurrentIdle(copy, true);
            }
            if (!live_) {
                SettleAnim(kSettleBurstSteps);
                FreezeClone();
                RebindPhysics(copy, false);
            }
            // #region agent log
            {
                char data[256];
                std::snprintf(data, sizeof(data),
                    "{\"stage\":\"apply-pose-after\",\"path\":\"missing-idle\",\"formId\":\"%08X\",\"pose\":\"%s\","
                    "\"editorId\":\"%s\",\"hasProcess\":%s}",
                    copy->GetFormID(), PoseName(pose_), editorId, process ? "true" : "false");
                AgentPoseLog("B,E", "Stage.cpp:ApplyPose:missing", "apply-pose", data);
            }
            // #endregion
            return;
        }

        bool played = process->PlayIdle(copy, idle, nullptr);
        const char* playPath = "PlayIdle";
        if (!played && !idle->animEventName.empty()) {
            played = copy->NotifyAnimationGraph(idle->animEventName);
            playPath = "NotifyAnimationGraph";
            logger::warn("Portrait pose {}: PlayIdle failed, NotifyAnimationGraph({}) -> {}", editorId,
                idle->animEventName.c_str(), played);
        } else if (!played) {
            logger::warn("Portrait pose {}: PlayIdle failed (no anim event)", editorId);
            playPath = "failed";
        } else {
            NFFA_DEBUG("Portrait pose {}: PlayIdle ok", editorId);
        }

        const int settleSteps = faceRemeshed_ ? kRemeshSettleSteps : kSettleBurstSteps;
        const char* freezePath = "frozen";
        if (!live_) {
            SettleAnim(settleSteps);
            if (faceRemeshed_) {
                // Keep AI on so Present/BoothTick can drive the graph out of bind/T.
                poseRecoverTicks_ = kRemeshRecoverTicks;
                freezePath = "recovering";
                PinDoNothing();
                copy->StopMoving(0.0F);
            } else {
                poseRecoverTicks_ = 0;
                FreezeClone();
                RebindPhysics(copy, false);
            }
        } else {
            copy->StopMoving(0.0F);
            freezePath = "live";
        }
        // #region agent log
        {
            const auto* st = copy->AsActorState();
            float lat = 0, dz = 0;
            const bool hand = SampleLeftHand(copy, lat, dz);
            char data[640];
            std::snprintf(data, sizeof(data),
                "{\"stage\":\"apply-pose-after\",\"path\":\"%s\",\"played\":%s,\"formId\":\"%08X\",\"pose\":\"%s\","
                "\"editorId\":\"%s\",\"idle\":\"%s\",\"cloneDrawn\":%s,\"faceRemeshed\":%s,\"settle\":%d,"
                "\"freeze\":\"%s\",\"recoverTicks\":%d,\"handOk\":%s,\"handLat\":%.2f,\"handDz\":%.2f}",
                playPath, played ? "true" : "false", copy->GetFormID(), PoseName(pose_), editorId, IdleEditorId(copy),
                st && st->IsWeaponDrawn() ? "true" : "false", faceRemeshed_ ? "true" : "false", settleSteps, freezePath,
                poseRecoverTicks_, hand ? "true" : "false", lat, dz);
            AgentPoseLog("B,D,E,F,G", "Stage.cpp:ApplyPose:after-play", "apply-pose", data);
        }
        // #endregion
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
        // After face DoReset3D, keep AI briefly so PlayIdle can leave bind/T-pose.
        // H5: freeze early once a real idle sticks; otherwise log mid-recover samples.
        if (!live_ && poseRecoverTicks_ > 0) {
            WakeCloneAi();
            EnsurePoseHeld();
            SettleAnim(kLiveAnimSteps);
            auto* copy = copy_.get();
            if (copy) {
                copy->StopMoving(0.0F);
            }
            const char* idleId = copy ? IdleEditorId(copy) : "null";
            const bool idleStuck =
                !copy || std::strcmp(idleId, "null-idle") == 0 || std::strcmp(idleId, "no-process") == 0 ||
                std::strcmp(idleId, "no-high") == 0 || std::strcmp(idleId, "null-actor") == 0;
            --poseRecoverTicks_;
            const bool timedOut = poseRecoverTicks_ == 0;
            const bool idleReady = !idleStuck;
            if (timedOut || idleReady || poseRecoverTicks_ % 30 == 0) {
                // #region agent log
                {
                    float lat = 0, dz = 0;
                    const bool hand = copy && SampleLeftHand(copy, lat, dz);
                    char data[400];
                    std::snprintf(data, sizeof(data),
                        "{\"stage\":\"pose-recover-tick\",\"formId\":\"%08X\",\"idle\":\"%s\",\"ticksLeft\":%d,"
                        "\"idleReady\":%s,\"timedOut\":%s,\"handOk\":%s,\"handLat\":%.2f,\"handDz\":%.2f}",
                        copy ? copy->GetFormID() : 0u, idleId, poseRecoverTicks_, idleReady ? "true" : "false",
                        timedOut ? "true" : "false", hand ? "true" : "false", lat, dz);
                    AgentPoseLog("H5,G", "Stage.cpp:BoothTick:recover-tick", "pose-recover", data);
                }
                // #endregion
            }
            if (timedOut || idleReady) {
                poseRecoverTicks_ = 0;
                FreezeClone();
                RebindPhysics(copy_.get(), false);
                // #region agent log
                {
                    float lat = 0, dz = 0;
                    const bool hand = copy && SampleLeftHand(copy, lat, dz);
                    char data[360];
                    std::snprintf(data, sizeof(data),
                        "{\"stage\":\"pose-recover-done\",\"formId\":\"%08X\",\"idle\":\"%s\",\"reason\":\"%s\","
                        "\"handOk\":%s,\"handLat\":%.2f,\"handDz\":%.2f}",
                        copy ? copy->GetFormID() : 0u, idleId, idleReady ? "idle-ready" : "timeout",
                        hand ? "true" : "false", lat, dz);
                    AgentPoseLog("H5,G", "Stage.cpp:BoothTick:recover-done", "pose-recover", data);
                }
                // #endregion
            }
        } else if (live_) {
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

    void Stage::ForgetClone(RE::Actor* copy) {
        std::lock_guard lock{copyMx_};
        std::erase_if(trackedClones_, [copy](const auto& p) {
            return !p || p->IsDeleted() || (copy && p.get() == copy);
        });
        std::erase_if(disabledCopies_, [copy](const auto& entry) {
            const auto& p = entry.first;
            return !p || p->IsDeleted() || (copy && p.get() == copy);
        });
    }

    void Stage::MarkCloneFaction(RE::Actor* copy) {
        auto* fac = PortraitCloneFaction();
        if (!copy || !fac || copy->IsInFaction(fac)) {
            return;
        }
        copy->AddToFaction(fac, 0);
    }

    void Stage::UnmarkCloneFaction(RE::Actor* copy) {
        auto* fac = PortraitCloneFaction();
        if (!copy || !fac || !copy->IsInFaction(fac)) {
            return;
        }
        copy->RemoveFromFaction(fac);
    }

    void Stage::QueueHardDelete(RE::NiPointer<RE::Actor> copy) {
        if (!copy || copy->IsDeleted()) {
            ForgetClone(copy.get());
            return;
        }
        SilenceCloneAudio(copy.get());
        if (auto* object = copy->Get3D()) {
            object->SetAppCulled(true);
        }
        if (!copy->IsDisabled()) {
            copy->Disable();
            logger::info("Portrait stage: disabled copy {:08X}", copy->GetFormID());
        }
        const auto id = copy->GetFormID();
        auto* tasks = SKSE::GetTaskInterface();
        if (!tasks) {
            return;
        }
        tasks->AddTask([this, copy = std::move(copy), id]() mutable {
            if (!copy || copy->IsDeleted()) {
                ForgetClone(copy.get());
                return;
            }
            copy->SetDelete(true);
            UnmarkCloneFaction(copy.get());
            ForgetClone(copy.get());
            logger::info("Portrait stage: deleted copy {:08X}", id);
        });
    }

    bool Stage::IsPortraitClone(const RE::Actor* actor) const {
        if (!actor || actor->IsPlayerRef()) {
            return false;
        }
        if (auto* fac = PortraitCloneFaction(); fac && actor->IsInFaction(fac)) {
            return true;
        }
        std::lock_guard lock{copyMx_};
        if (copyId_ != 0 && actor->GetFormID() == copyId_) {
            return true;
        }
        if (std::ranges::any_of(trackedClones_, [actor](const auto& p) { return p.get() == actor; })) {
            return true;
        }
        return std::ranges::any_of(disabledCopies_,
                                   [actor](const auto& entry) { return entry.first.get() == actor; });
    }

    void Stage::SweepFactionClones() {
        auto* fac = PortraitCloneFaction();
        auto* lists = RE::ProcessLists::GetSingleton();
        if (!fac || !lists) {
            return;
        }
        const auto liveId = copyId_;
        lists->ForAllActors([this, fac, liveId](RE::Actor* actor) {
            if (!actor || actor->IsPlayerRef() || actor->IsDeleted() || !actor->IsInFaction(fac)) {
                return RE::BSContainer::ForEachResult::kContinue;
            }
            if (liveId != 0 && actor->GetFormID() == liveId) {
                return RE::BSContainer::ForEachResult::kContinue;
            }
            if (active_ && copy_.get() == actor) {
                return RE::BSContainer::ForEachResult::kContinue;
            }
            logger::info("Portrait stage: sweeping faction orphan clone {:08X}", actor->GetFormID());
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
                QueueHardDelete(std::move(copy));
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
            logger::info("Portrait stage: sweeping tracked orphan clone {:08X}", copy->GetFormID());
            QueueHardDelete(std::move(copy));
        }
        SweepFactionClones();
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
        {
            std::lock_guard lock{copyMx_};
            disabledCopies_.emplace_back(copy, std::chrono::steady_clock::now());
        }
        logger::info("Portrait stage: silenced+hidden copy {:08X}, disable in {}ms", id,
                     std::chrono::duration_cast<std::chrono::milliseconds>(kCopyDeleteDelay).count());
        std::thread([this, copy = std::move(copy)]() mutable {
            std::this_thread::sleep_for(kCopyDeleteDelay);
            auto* tasks = SKSE::GetTaskInterface();
            if (!tasks) {
                return;
            }
            tasks->AddTask([this, copy = std::move(copy)]() mutable {
                if (!copy || copy->IsDeleted()) {
                    ForgetClone(copy.get());
                    return;
                }
                SilenceCloneAudio(copy.get());
                const auto id = copy->GetFormID();
                // Keep faction mark until SetDelete so orphans stay findable.
                copy->Disable();
                logger::info("Portrait stage: disabled copy {:08X}, delete in {}ms", id,
                             std::chrono::duration_cast<std::chrono::milliseconds>(kCopySetDeleteDelay).count());
                std::thread([this, copy = std::move(copy), id]() mutable {
                    std::this_thread::sleep_for(kCopySetDeleteDelay);
                    auto* tasks2 = SKSE::GetTaskInterface();
                    if (!tasks2) {
                        return;
                    }
                    tasks2->AddTask([this, copy = std::move(copy), id]() mutable {
                        if (!copy || copy->IsDeleted()) {
                            ForgetClone(copy.get());
                            return;
                        }
                        copy->SetDelete(true);
                        UnmarkCloneFaction(copy.get());
                        ForgetClone(copy.get());
                        logger::info("Portrait stage: deleted copy {:08X}", id);
                    });
                }).detach();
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
        tasks->AddTask([this, pending = std::move(pending)]() mutable {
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
