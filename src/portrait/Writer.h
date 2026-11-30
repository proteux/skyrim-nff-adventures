#pragma once

#include "portrait/Capture.h"

namespace nffa::portrait {
    // Worker thread: crops, resizes and writes portraits\<stem>.png and dossiers\<stem>.png.
    // Invokes Capture completion callback on the game thread when finished.
    void SaveImages(const Job& job, DirectX::ScratchImage& frame);

    void DeletePortraitFiles(const std::wstring& formIdHexStem);
}
