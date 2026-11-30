#pragma once

namespace nffa::portrait {
    // Magelight Retake/Accept review after a portrait save.
    bool InitBoothUi();
    void ShowReview(const std::string& stem, const std::string& name);
    void HideReview();
    bool ReviewOpen();
    void Retake();        // delete pending PNGs and close review
    void ResetBoothUi();  // game load: hide review, clear state
    // Roster Photograph closes the board first; Accept reopens it with fresh portraits.
    void RequestReopenBoardAfterReview();
}
