#pragma once

namespace nffa::game {
    // Call nffa_MainQuest methods from the game thread after board/start/claim advances.
    void NotifyMainQuest(const char* functionName);
}
