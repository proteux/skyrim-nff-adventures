#pragma once

#include "portrait/Capture.h"

namespace nffa::portrait {
    // Worker thread: crops, resizes and writes portraits\<stem>.pending.png (+ dossier twin).
    // Invokes Capture completion callback on the game thread when finished.
    void SaveImages(const Job& job, DirectX::ScratchImage& frame);

    // The roster card (History.h) for the latest dossier, or empty. When it is missing it is made
    // on a worker thread, and the board is sent its state again once the queue is done.
    std::string RosterCard(const std::filesystem::path& root, std::string_view stem);

    // Delete latest Accepted pair (not history / pending).
    void DeletePortraitFiles(const std::wstring& formIdHexStem);
}
