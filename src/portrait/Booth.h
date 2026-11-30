#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

namespace nffa::portrait {
    // Temporary clone at the player + free-camera orbit stage for outfit preview.
    // Commit paths always use the real target FormID; the copy is presentation only.
    class Booth {
    public:
        static Booth& Get();

        // Spawns a copy of a_target at the player and enters the free-cam scene.
        // Returns false with error when space/spawn fails (no live-NPC fallback).
        bool Begin(RE::Actor* a_target, std::string& error);
        void End();  // leave scene, disable+delete copy
        void Abandon();  // load-safe: drop refs without restoring camera mid-load when possible
        void OnSave();  // delete any lingering disabled copies before save

        void Update();  // call each UI frame while active (waits for copy 3D)

        [[nodiscard]] bool active() const;
        [[nodiscard]] bool presented() const;
        [[nodiscard]] bool ready() const;  // copy 3D loaded and shown (or waiting still counts as active)
        [[nodiscard]] bool failed() const { return failed_; }
        [[nodiscard]] RE::FormID copyId() const { return copyId_.load(); }
        [[nodiscard]] RE::FormID targetId() const { return targetId_.load(); }
        [[nodiscard]] RE::Actor* CopyActor() const;

        [[nodiscard]] bool IsCopy(RE::FormID id) const;
        [[nodiscard]] bool IsAnyCopy(const RE::Actor* actor) const;
        // Same cell/worldspace, not mounted — used for Roster Capture enablement.
        [[nodiscard]] bool CanBringToPlayer(const RE::Actor* target) const;

        void Orbit(float across, float down);
        void Pan(float across, float down);
        void Height(float down);  // raise/lower the look-at point
        void Zoom(float steps);
        void ResetView();

        void HandleCameraInput();  // poll mouse while presented

        // MagelightFocus + free-cam + HDT-SMP deadlocks Present. Leave free-cam before any
        // Magelight UI mode (review); re-enter on Retake.
        void SuspendCamera();
        void ResumeCamera();

    private:
        void AttachFaceLight();
        void RemoveFaceLight();

        struct ThirdPersonBackup {
            RE::CameraState state{};
            RE::NiPoint2 freeRotation;
            bool freeRotationEnabled = false;
        };

        struct CameraBackup {
            bool switched = false;
            RE::NiPoint3 translation;
            RE::BSTPoint2<float> rotation;
            std::optional<ThirdPersonBackup> thirdPerson;
        };

        struct View {
            float orbit = std::numbers::pi_v<float>;
            float pitch = 0.3F;
            float zoom = 1.0F;
            float panRight = 0.0F;
            float panUp = 0.0F;
        };

        struct Framing {
            float distance = 0.0F;
            RE::NiPoint3 offset;
        };

        Booth() = default;

        bool SpawnCopy(RE::Actor* target, std::string& error);
        void PlaceCopyAtPlayer(RE::Actor* copy);
        void ForceFadeVisible(RE::Actor* copy);
        bool EnsureCopy3D();
        void OnCopyReady();
        void FailCopy(const char* reason);
        void DeleteCopy();
        void DeleteDisabledCopies(bool all);
        void FlushDisabledCopies();  // Disable may still be in-flight; purge on next task
        void ResetCopyState();
        static void MarkClone(RE::Actor* copy);
        static void UnmarkClone(RE::Actor* copy);
        // Load/save: disable + delete any clone still in the in-memory marked set (FormID -> base FormID).
        // Nothing is persisted on the ref; the set only lives for the session.
        void SweepMarkedClones();

        void EnterScene();
        void LeaveScene();
        void RestoreBlur();
        void RestoreHUD();
        void Present(bool keepView = false);
        void ChooseView();
        [[nodiscard]] Framing ComputeFraming(const View& view) const;
        [[nodiscard]] float CameraYaw(const View& view) const;
        [[nodiscard]] RE::NiPoint3 CameraPosition(const View& view) const;
        void ApplyFraming();
        void QueueCameraUpdate();
        void UpdateCamera();
        void RestoreCamera();
        bool EaseView();

        void HideOtherActors();
        void UpdateOccluders(const RE::NiPoint3& cameraPosition);
        static void ShowAll(std::vector<RE::NiPointer<RE::NiAVObject>>& hidden);

        mutable std::recursive_mutex lock_;

        std::atomic<RE::FormID> targetId_{0};
        std::atomic<RE::FormID> copyId_{0};
        std::atomic<RE::FormID> deletedCopyId_{0};
        std::atomic<std::int64_t> deletedCopyAt_{0};

        RE::NiPointer<RE::Actor> target_;
        RE::NiPointer<RE::Actor> copy_;
        RE::NiPointer<RE::NiAVObject> root_;

        std::uint32_t copyRequest_ = 0;
        std::vector<std::pair<RE::NiPointer<RE::Actor>, std::int64_t>> disabledCopies_;
        std::chrono::steady_clock::time_point copyRequestedAt_{};
        std::chrono::steady_clock::time_point copyReadyAt_{};
        bool copyReady_ = false;
        bool bodyResynced_ = false;  // late SyncCloneBody after OBody may have touched the temp FormID
        bool failed_ = false;

        bool sceneActive_ = false;
        bool frozeTime_ = false;
        bool removedBlur_ = false;
        RE::GPtr<RE::IMenu> hiddenHUD_;

        bool framingAvailable_ = false;
        bool presented_ = false;
        std::optional<CameraBackup> cameraBackup_;
        std::atomic_bool cameraUpdateQueued_{false};

        View view_;
        View targetView_;
        View defaultView_;
        float screenPosition_ = 0.3F;
        std::chrono::steady_clock::time_point lastEase_;

        std::vector<RE::NiPointer<RE::NiAVObject>> hiddenActors_;
        std::vector<RE::NiPointer<RE::NiAVObject>> hiddenOccluders_;
        bool occludersDirty_ = false;

        RE::NiPointer<RE::TESObjectREFR> faceLight_;
        bool mouseTracking_ = false;
        int lastMouseX_ = 0;
        int lastMouseY_ = 0;
    };
}
