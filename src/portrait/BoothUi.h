#pragma once

namespace nffa::portrait {
    // Magelight crop-guide overlay (with Capture button) + post-shot Retake/Accept review.
    bool InitBoothUi();
    void ShowGuides();
    void HideGuides();
    void ShowReview(const std::string& stem, const std::string& name);
    void HideReview();  // ExitUIMode only if the review was open
    bool ReviewOpen();
    void Retake();  // delete pending PNGs, stay in booth with guides
    void ResetBoothUi();  // game load: hide guides + review, clear review state
}
