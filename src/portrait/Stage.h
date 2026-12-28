#pragma once

#include "portrait/CopyLedger.h"
#include "portrait/PoseConfig.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <span>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace nffa::portrait {
    // The player's pose choices, written by the board's Config tab.
    std::filesystem::path PoseConfigPath();

    // FaceGen Mood* overrides on the clone.
    enum class Expression : std::uint8_t {
        Neutral = 0,
        Happy,
        Anger,
        Fear,
        Sad,
        Surprise,
        Puzzled,
        Disgusted,
        Count
    };

    // Clone-at-player portrait session: AI-off copy, first-person (no free-cam).
    // Subject faces the camera; player look picks the background. World time stays
    // running (FaceGen KeyframesUpdate needs dt). Hold Space = live AI + UpdateAnimation
    // settle + reassert expression; DoNothing package (no AI reset) blocks pathing.
    // Release = AI off. Enter/Photograph = Take, Q = Quit. Magelight is review-only.
    class Stage {
    public:
        static Stage& Get();

        bool Begin(RE::Actor* real, std::string& error, bool retake = false);  // retake: keep the last shot's pose and expression
        void End();       // leave scene + delete clone (keeps lastTargetId for Retake)
        void Abandon();   // load-safe teardown + clear lastTargetId
        void OnSave();    // drop temps before save

        void Pump();  // poll clone 3D; chained from Begin

        // Present-thread safe: schedule at most one game-thread tick (reframe / live settle).
        void ScheduleBoothTick();

        // Idle orphan sweep (TickEngine): drain stuck deletes + faction-tagged leftovers.
        void SweepOrphans();

        // Copies made in this playthrough, kept in the cosave (src/mission/Serialize.cpp).
        [[nodiscard]] std::vector<std::uint32_t> LedgerWords() const;
        void LoadLedger(std::span<const std::uint32_t> words);
        void Revert();  // the world is being thrown away: forget every copy in it

        // Leftover copies standing in loaded areas, for the board's Config tab.
        struct StuckCopy {
            RE::FormID id = 0;
            std::string name;
        };
        [[nodiscard]] std::vector<StuckCopy> FindStuckCopies() const;
        // Removes those of ids that FindStuckCopies still finds; returns how many.
        std::size_t RemoveStuckCopies(std::span<const RE::FormID> ids);

        [[nodiscard]] bool Active() const { return active_; }
        [[nodiscard]] bool Ready() const { return active_ && copyReady_; }
        [[nodiscard]] bool Live() const { return live_; }
        [[nodiscard]] RE::FormID TargetId() const { return targetId_; }
        [[nodiscard]] RE::FormID LastTargetId() const { return lastTargetId_; }
        [[nodiscard]] RE::FormID CopyId() const { return copyId_; }

        // True for this mod's portrait clones (faction tag or tracked/disabled pointer).
        [[nodiscard]] bool IsPortraitClone(const RE::Actor* actor) const;

        bool Take();  // Capture::Request for the real actor stem
        void Quit();  // End + clear reopen + notify
        // Re-enable Movement/Activate/Fighting even if End's early-return skipped LeaveScene.
        void ForceUnlockControls();

        void SetPose(std::size_t index);
        void SetExpression(Expression expression);
        void CyclePose(int delta);
        void CycleExpression(int delta);
        void SetLive(bool live);  // hold-Space: AI on + settle while world time runs

        [[nodiscard]] const BoothPose& CurrentPose() const;
        // The last photo taken used an imported pose. Outlives End, for the review.
        [[nodiscard]] bool ShotUsedImportedPose() const { return shotImportedPose_; }
        [[nodiscard]] Expression CurrentExpression() const { return expression_; }

        [[nodiscard]] static const char* ExpressionName(Expression expression);

        [[nodiscard]] std::string TargetDisplayName() const;

    private:
        Stage() = default;

        bool SpawnCopy(RE::Actor* target, std::string& error);
        void RespawnCopy();     // swap in a fresh copy; pose and expression carry over
        void ResetCopyState();  // everything that belongs to one copy
        void PlaceCopyInFront(RE::Actor* copy);
        void ForceFadeVisible(RE::Actor* copy);
        bool EnsureCopy3D();
        bool ReloadDeadCopy();  // graph has no body: swap in a fresh copy; false = out of tries
        void OnCopyReady();
        // Early body-ready passes; BoothTick finishes tint once FaceGen head exists.
        void ScheduleCloneAppearanceResync();
        void TrySettleCloneAppearance();
        void FailCopy(const char* reason);
        void DeleteCopy();          // silence+cull, delay Disable, delay SetDelete
        void FlushDisabledCopies(); // force-finish pending delayed deletes (save/load/End)
        void TrackClone(RE::Actor* copy);
        void ForgetClone(RE::Actor* copy);
        // Disable now, SetDelete after kCopySetDeleteDelay. Skips a clone already being torn down unless force.
        void QueueHardDelete(RE::NiPointer<RE::Actor> copy, bool force = false);
        // SetDelete after kCopySetDeleteDelay, and only once the engine has stopped processing the clone.
        void QueueSetDelete(RE::NiPointer<RE::Actor> copy, RE::FormID id, int waits);
        bool BeginTeardown(RE::FormID id);  // false if already tearing down
        void SweepRecorded();     // copies in the ledger that came back with a save
        void RemoveLeftover(RE::Actor* copy);
        void KeepDeletedInSave();  // see OnSave
        // Looks at a deleted copy a few times over the next seconds: logs whether the save would still know it is
        // deleted, and marks it again if not.
        void QueueMarkCheck(RE::FormID id, RE::FormID base, int check);
        [[nodiscard]] CopyFacts FactsOf(RE::Actor* actor, const std::unordered_set<RE::FormID>& roster,
            const std::unordered_set<RE::FormID>& followerBases) const;
        void CleanLegacyCloneFaction();  // the old faction tag, off bases (once per load) and refs
        void CopyWornArmor(RE::Actor* from, RE::Actor* to);
        // SkinNaked that incorrectly claims the head slot (MinMin etc.) leaves PlaceAtMe
        // clones headless. Clear that bit for the booth session / strip helmets, soft
        // Update3DModel only — DoReset3D does not raise headGeoms and kills the anim graph.
        // Never FaceGen-off remesh — shared ActorBase + INI flip wrecks the live NPC.
        [[nodiscard]] bool EnsureCloneFaceHead(RE::Actor* copy);
        void RestoreSkinHeadSlots();
        void HealSubjectFace();
        void ApplyPose();
        void ApplyExpression();
        [[nodiscard]] bool WriteExpression();
        void WakeCloneAi();
        void FreezeClone();  // AI off only — does not freeze world time
        void PinDoNothing();  // stop package pathing without EvaluatePackage(reset)
        bool PlayHoldPose(RE::TESIdleForm* idle);
        void PlayIdlePose(RE::TESIdleForm* idle);
        void PlayEventPose();
        [[nodiscard]] const char* PoseNote() const;  // extra hint line; empty = none
        [[nodiscard]] RE::TESIdleForm* CurrentPoseIdle() const;  // null for events and Stand
        void EnsurePoseHeld();  // re-PlayIdle only if a different idle stole the slot
        bool StopPlayedEvent();  // imported pose back to standing; false = this copy is stuck in it
        void StopPlayedPose();  // back to standing + settle, if we played a vanilla idle
        void SettleAnim(int steps);
        void BoothTick();
        void FaceSubject(bool forcePlace);
        void EnsureFirstPerson();
        void ClearTimeFrozen();  // safety: never leave Main::freezeTime on after booth
        void EnterScene();
        void LeaveScene();
        void HideOthers();
        void ShowHidden();
        void LockControls(bool on);
        void QueuePump();
        void RefreshHints();

        mutable std::recursive_mutex copyMx_;

        bool active_ = false;
        bool copyReady_ = false;
        bool controlsLocked_ = false;
        bool wasFirstPerson_ = false;
        bool live_ = false;
        bool faceGenReady_ = false;
        bool cloneAppearanceSettled_ = false;
        bool cloneFaceRepairDone_ = false;
        bool doNothingPinned_ = false;
        std::atomic<bool> boothTickPending_{ false };
        std::vector<BoothPose> poses_;  // from booth-poses.json, read on Begin
        bool hideShield_ = false;       // same file
        std::size_t poseIndex_ = 0;
        bool poseFailed_ = false;
        int reloads_ = 0;          // clones of this follower replaced for a dead animation graph
        int boundChecks_ = 0;
        bool copy3DSeen_ = false;  // this copy's 3D is up; copy3DSeenAt_ says since when
        bool copyPosed_ = false;  // this copy has had its first ApplyPose
        bool shotImportedPose_ = false;
        BoothPose shotPose_;  // of the last photo, for Retake
        Expression shotExpression_ = Expression::Neutral;
        // What this clone is playing: an idle form, an animation event, or neither.
        RE::TESIdleForm* playedIdle_ = nullptr;
        bool playedHolds_ = false;  // playedIdle_ is a BuiltinPose that holds
        std::string playedStop_;    // event that ends playedIdle_
        std::string playedEvent_;
        Expression expression_ = Expression::Neutral;
        float lastPlaceYaw_ = 0.0F;
        int liveTicksSinceSmp_ = 0;
        int faceTintTicks_ = 0;
        int cloneAppearanceWaitTicks_ = 0;

        RE::FormID targetId_ = 0;
        RE::FormID lastTargetId_ = 0;
        RE::FormID copyId_ = 0;

        RE::NiPointer<RE::Actor> target_;
        RE::NiPointer<RE::Actor> copy_;
        std::vector<RE::NiPointer<RE::NiAVObject>> hidden_;
        std::vector<std::pair<RE::NiPointer<RE::Actor>, std::chrono::steady_clock::time_point>> disabledCopies_;
        std::vector<RE::NiPointer<RE::Actor>> trackedClones_;
        CopyLedger ledger_;               // copyMx_
        std::atomic<std::uint32_t> worldGen_{ 0 };  // up on Revert: a delayed delete from before it must not run
        bool legacyBasesPending_ = true;  // CleanLegacyCloneFaction scans every NPC base after a load
        std::unordered_set<RE::FormID> tearingDown_;  // clones with a delete on the way (copyMx_)
        // Skin forms whose head biped bit we cleared for the booth; restored on End.
        std::vector<std::pair<RE::TESObjectARMO*, std::uint32_t>> skinHeadRestores_;

        std::chrono::steady_clock::time_point firstCopyDue_{};  // see kOpenPause
        std::chrono::steady_clock::time_point copyRequestedAt_{};
        std::chrono::steady_clock::time_point copy3DSeenAt_{};
        std::uint32_t pumpGen_ = 0;
        std::uint32_t boothGen_ = 0;
    };
}
