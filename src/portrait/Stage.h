#pragma once

namespace nffa::portrait {
    // Standing idle presets on the clone only (no Magelight required).
    enum class Pose : std::uint8_t {
        IdleStand = 0,
        IdleWarmHands,
        IdleStudy,
        IdleExamine,
        IdleGetAttention,
        IdleNervous,
        IdleNoteRead,
        Count
    };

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

    // Clone-at-player portrait session: AI-off copy, first-person (no free-cam),
    // time frozen for the booth (OBody-style — clone can't walk). Subject is placed
    // in front of the player and turned to face the camera; player look is left alone
    // so they can pick the background. Hold Space = live (UpdateAnimation settle for
    // pose/expression). Enter/Photograph = Take, Esc = Quit. Magelight is review-only.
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
        [[nodiscard]] bool Live() const { return live_; }
        [[nodiscard]] RE::FormID TargetId() const { return targetId_; }
        [[nodiscard]] RE::FormID LastTargetId() const { return lastTargetId_; }

        bool Take();  // Capture::Request for the real actor stem
        void Quit();  // End + notify

        void SetPose(Pose pose);
        void SetExpression(Expression expression);
        void CyclePose(int delta);
        void CycleExpression(int delta);
        void SetLive(bool live);  // hold-Space: settle anim while frozen

        [[nodiscard]] Pose CurrentPose() const { return pose_; }
        [[nodiscard]] Expression CurrentExpression() const { return expression_; }

        [[nodiscard]] static const char* PoseName(Pose pose);
        [[nodiscard]] static const char* ExpressionName(Expression expression);

        [[nodiscard]] std::string TargetDisplayName() const;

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
        void ApplyExpression();
        void SettleAnim();          // UpdateAnimation steps while time is frozen
        void QueueBoothTick();      // keep subject framed; settle while live
        void FreezePoseAndReframe();
        void FaceSubject();         // place clone in view + turn them to camera (don't rotate player)
        void EnterScene();
        void LeaveScene();
        void HideOthers();
        void ShowHidden();
        void LockControls(bool on);
        void QueuePump();
        void RefreshHints();

        bool active_ = false;
        bool copyReady_ = false;
        bool controlsLocked_ = false;
        bool wasFirstPerson_ = false;
        bool frozeTime_ = false;
        bool live_ = false;
        Pose pose_ = Pose::IdleStand;
        Expression expression_ = Expression::Neutral;

        RE::FormID targetId_ = 0;
        RE::FormID lastTargetId_ = 0;
        RE::FormID copyId_ = 0;

        RE::NiPointer<RE::Actor> target_;
        RE::NiPointer<RE::Actor> copy_;
        std::vector<RE::NiPointer<RE::NiAVObject>> hidden_;
        std::vector<RE::NiPointer<RE::Actor>> disabledCopies_;

        std::chrono::steady_clock::time_point copyRequestedAt_{};
        std::uint32_t pumpGen_ = 0;
        std::uint32_t boothGen_ = 0;
    };
}
