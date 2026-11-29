#pragma once

#include "Capture.h"

namespace nffa_portrait {
    // Worker thread: crops, resizes and writes portraits\<formid>.png and dossiers\<formid>.png.
    void SaveImages(const Job& job, DirectX::ScratchImage& frame);

    // Any thread: shows a corner notification on the game thread.
    void Notify(std::string message);
}
