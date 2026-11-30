#pragma once

#ifdef NFFADVENTURES_DEBUG
#    define NFFA_DEBUG(...) logger::debug(__VA_ARGS__)
#else
#    define NFFA_DEBUG(...) ((void)0)
#endif

namespace nffa {
    // Always marshals onto the SKSE game thread — safe from Present / writer threads.
    inline void Notify(const char* msg) {
        if (!msg || !msg[0]) {
            return;
        }
        std::string copy(msg);
        auto* task = SKSE::GetTaskInterface();
        if (!task) {
            return;
        }
        task->AddTask([copy = std::move(copy)] {
            RE::SendHUDMessage::ShowHUDMessage(copy.c_str());
        });
    }

    inline void Notify(const std::string& msg) { Notify(msg.c_str()); }
}
