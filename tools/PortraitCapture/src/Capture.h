#pragma once

namespace nffa_portrait {
    struct Job {
        std::string name;   // display name, for HUD messages
        std::wstring slug;  // file stem: 8 lowercase hex digits of the actor FormID
    };

    // Hides the menus, waits a few presented frames, copies the back buffer, and hands it to the writer.
    class Capture {
    public:
        static Capture& Get();

        bool InstallHook();
        bool Hooked() const { return hooked_; }
        bool Busy() const { return state_.load() != State::kIdle; }

        // Game thread. False when a capture is already running.
        bool Request(Job job);
        // Game thread: puts the menus back if a capture never reached Present.
        void AbandonIfStuck();

        void OnPresent(IDXGISwapChain* swapChain, UINT flags);

    private:
        enum class State { kIdle, kHiding, kRestoring };

        void RestoreMenus();

        bool hooked_ = false;
        std::atomic<State> state_{ State::kIdle };
        int framesSeen_ = 0;
        bool menusWereShown_ = true;
        std::chrono::steady_clock::time_point requestedAt_;
        Job job_;
    };
}
