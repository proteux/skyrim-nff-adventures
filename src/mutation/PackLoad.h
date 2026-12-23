#pragma once

namespace nffa::mutation {
    // Reads the packs folder and [Packs] AuthorMode, on top of the built-ins, and logs what came of it. Needs the
    // game's plugins loaded. Call again to pick up edits.
    void LoadInstalledPacks();

    // Whether the board shows the odds, Solo, Give and Reload packs: debug builds, or [Packs] AuthorMode=1.
    bool AuthorControls();
}
