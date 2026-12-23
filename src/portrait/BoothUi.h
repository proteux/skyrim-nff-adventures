#pragma once

namespace nffa::portrait {
    // Magelight: click-through booth hints + Retake/Accept review after save.
    bool InitBoothUi();
    // Framing overlay (no UI mode). Pass expression/pose labels for the banner; poseCount is "3 / 12"; note is an extra line, or empty.
    void ShowHints(const std::string& name, const std::string& expression, const std::string& pose,
        const std::string& poseCount, const std::string& note, bool live);
    void HideHints();
    void ShowReview(const std::string& stem, const std::string& name);
    void HideReview();
    bool ReviewOpen();
    void Retake();         // delete pending PNGs and reopen booth
    void CancelReview();   // discard pending, leave review, restore controls (Q / Magelight Esc)
    void OnBoothCancelled();  // Quit booth without Accept — drop board-reopen flag
    void ResetBoothUi();   // game load: hide review/hints, clear state
    // Roster Photograph closes the board first; Accept reopens it with fresh portraits.
    void RequestReopenBoardAfterReview();
}
