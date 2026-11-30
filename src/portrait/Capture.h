#pragma once

namespace nffa::portrait {
    struct Job {
        std::string name;
        std::wstring slug;    // model::FormRef stem of the *real* actor (plugin_sanitized_000abc)
        std::string legacy;   // old 8-hex runtime-FormID stem; renamed to slug when writing
        bool fromBooth = false;
    };

    class Capture {
    public:
        static Capture& Get();

        bool InstallHook();
        bool Hooked() const { return hooked_; }
        bool Busy() const { return state_.load() != State::kIdle; }

        bool Request(Job job);
        void AbandonIfStuck();
        void OnPresent(IDXGISwapChain* swapChain, UINT flags);
        void OnSaveComplete(bool ok, const Job& job);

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
