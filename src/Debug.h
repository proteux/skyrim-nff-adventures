#pragma once

#ifdef NFFADVENTURES_DEBUG
#    define NFFA_DEBUG(...) logger::debug(__VA_ARGS__)
#else
#    define NFFA_DEBUG(...) ((void)0)
#endif

namespace nffa {
    // Skyrim's HUD font has no em/en-dash glyphs (they show as empty boxes).
    inline void SanitizeHudText(std::string& s) {
        for (std::size_t i = 0; i + 2 < s.size();) {
            const auto c0 = static_cast<unsigned char>(s[i]);
            const auto c1 = static_cast<unsigned char>(s[i + 1]);
            const auto c2 = static_cast<unsigned char>(s[i + 2]);
            // U+2013 en-dash / U+2014 em-dash → ASCII hyphen
            if (c0 == 0xE2 && c1 == 0x80 && (c2 == 0x93 || c2 == 0x94)) {
                s.replace(i, 3, "-");
                continue;
            }
            ++i;
        }
    }

    // Always marshals onto the SKSE game thread — safe from Present / writer threads.
    inline void Notify(const char* msg) {
        if (!msg || !msg[0]) {
            return;
        }
        std::string copy(msg);
        SanitizeHudText(copy);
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
