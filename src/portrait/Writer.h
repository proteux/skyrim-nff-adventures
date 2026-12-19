#pragma once

#include "portrait/Capture.h"

namespace nffa::portrait {
    // Worker thread: crops, resizes and writes portraits\<stem>.pending.png (+ dossier twin).
    // Invokes Capture completion callback on the game thread when finished.
    void SaveImages(const Job& job, DirectX::ScratchImage& frame);

    // Delete latest Accepted pair (not history / pending).
    void DeletePortraitFiles(const std::wstring& formIdHexStem);
}
