#pragma once

#include <nlohmann/json.hpp>

namespace nffa::mutation {
    struct SoftDeps {
        bool nff = false;
        bool magelight = false;
        bool raceMenu = false;
        bool skeeOverride = false;
        bool obody = false;
        bool lotd = false;
        bool sacrosanct = false;
        bool betterVampires = false;
        bool growl = false;
        bool moonlightTales = false;
        bool sfoTextures = false;
        bool wpTextures = false;
        bool tcTextures = false;
        // skee64.ini [Overlays] bPlayerOnly: -1 missing/unreadable, 0 NPC overlays on, 1 player-only
        int skeePlayerOnly = -1;

        bool VampireOverhaul() const { return sacrosanct || betterVampires; }
        bool WereOverhaul() const { return growl || moonlightTales; }
        bool OverlayTexturesOk() const { return sfoTextures || wpTextures || tcTextures; }
        // Scripted NiOverride.AddOverlays works with bPlayerOnly=1; do not require 0.
        bool NpcOverlaysEnabled() const { return skeeOverride; }
    };

    SoftDeps& Deps();
    void ProbeSoftDeps();  // call on data loaded / post post load
    void LogSoftDeps();

    // Board Config tab payload (plugins + RaceMenu overlay readiness).
    nlohmann::json ConfigStatusJson();
}
