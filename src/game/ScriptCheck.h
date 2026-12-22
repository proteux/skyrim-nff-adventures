#pragma once

namespace nffa::game {
    // True if a script is installed and has this global function. Check it before DispatchStaticCall on another
    // mod's script: with an older version that lacks the function, the game crashes instead of failing the call.
    bool HasGlobalFunction(const char* script, const char* function);
}
