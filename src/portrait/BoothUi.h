#pragma once

namespace nffa::portrait {
    // Magelight: click-through booth hints + Retake/Accept review after save.
    bool InitBoothUi();
    void ShowHints(const std::string& name);  // framing overlay (no UI mode)
    void HideHints();
    void ShowReview(const std::string& stem, const std::string& name);
    void HideReview();
    bool ReviewOpen();
    void Retake();        // delete pending PNGs and close review
    void ResetBoothUi();  // game load: hide review/hints, clear state
    // Roster Photograph closes the board first; Accept reopens it with fresh portraits.
    void RequestReopenBoardAfterReview();
}
