#pragma once

#include "magelight/MagelightUI_API.h"

#include <functional>

namespace nffa::game {
    // Queue work onto SKSE's game-thread task queue (safe from Papyrus / ActivateSink).
    void RunOnGame(std::function<void()> fn);

    // From a Magelight JS/render callback: PostGameTask when available, else a detached
    // thread that then RunOnGame (never call AddTask directly from the callback).
    void PostFromMagelight(const MAGELIGHT_API::MagelightApi4* api, std::function<void()> fn);
}
