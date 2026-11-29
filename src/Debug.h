#pragma once

#ifdef NFFADVENTURES_DEBUG
#    define NFFA_DEBUG(...) logger::info("[debug] " __VA_ARGS__)
#else
#    define NFFA_DEBUG(...) ((void)0)
#endif

namespace nffa {
    inline void Notify(const char* msg) {
        if (msg && msg[0]) {
            RE::SendHUDMessage::ShowHUDMessage(msg);
        }
    }

    inline void Notify(const std::string& msg) { Notify(msg.c_str()); }
}
