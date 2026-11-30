#pragma once

namespace nffa::portrait {
    // Future pose presets apply idle/anims on the clone only (no Magelight required).
    enum class Pose : std::uint8_t {
        IdleStand = 0,
    };

    // Clone-at-player portrait session: AI-off copy, first-person face frame (no free-cam),
    // Enter/Photograph = Take, Esc = Quit. Magelight is review-only after the grab.
    class Stage {
    public:
        static Stage& Get();

        bool Begin(RE::Actor* real, std::string& error);
        void End();       // leave scene + delete clone (keeps lastTargetId for Retake)
        void Abandon();   // load-safe teardown + clear lastTargetId
        void OnSave();    // drop temps before save

        void Pump();  // poll clone 3D; chained from Begin

        [[nodiscard]] bool Active() const { return active_; }
        [[nodiscard]] bool Ready() const { return active_ && copyReady_; }
        [[nodiscard]] RE::FormID TargetId() const { return targetId_; }
        [[nodiscard]] RE::FormID LastTargetId() const { return lastTargetId_; }

        bool Take();  // Capture::Request for the real actor stem
        void Quit();  // End + notify

        void SetPose(Pose pose);
        [[nodiscard]] Pose CurrentPose() const { return pose_; }

    private:
        Stage() = default;

        bool SpawnCopy(RE::Actor* target, std::string& error);
        void PlaceCopyInFront(RE::Actor* copy);
        void ForceFadeVisible(RE::Actor* copy);
        bool EnsureCopy3D();
        void OnCopyReady();
        void FailCopy(const char* reason);
        void DeleteCopy();
        void FlushDisabledCopies();
        void CopyWornArmor(RE::Actor* from, RE::Actor* to);
        void ApplyPose();
        void FrameFace();
        void EnterScene();
        void LeaveScene();
        void HideOthers();
        void ShowHidden();
        void LockControls(bool on);
        void QueuePump();

        bool active_ = false;
        bool copyReady_ = false;
        bool controlsLocked_ = false;
        bool wasFirstPerson_ = false;
        Pose pose_ = Pose::IdleStand;

        RE::FormID targetId_ = 0;
        RE::FormID lastTargetId_ = 0;
        RE::FormID copyId_ = 0;

        RE::NiPointer<RE::Actor> target_;
        RE::NiPointer<RE::Actor> copy_;
        std::vector<RE::NiPointer<RE::NiAVObject>> hidden_;
        std::vector<RE::NiPointer<RE::Actor>> disabledCopies_;

        std::chrono::steady_clock::time_point copyRequestedAt_{};
        std::uint32_t pumpGen_ = 0;
    };
}
