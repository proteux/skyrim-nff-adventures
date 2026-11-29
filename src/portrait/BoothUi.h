#pragma once

namespace nffa::portrait {
    // Magelight crop-guide overlay + post-shot Retake/Accept review.
    bool InitBoothUi();
    void ShowGuides();
    void HideGuides();
    void ShowReview(const std::string& formIdHex, const std::string& name);
    void HideReview();
    bool ReviewOpen();
    void Retake();  // delete pending PNGs, stay in booth with guides
}
