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
        bool wetFunction = false;
        bool ksHairdos = false;
        bool faceFix = false;
        bool sfoTextures = false;
        bool wpTextures = false;
        bool co2Textures = false;
        bool lyruTextures = false;

        bool VampireOverhaul() const { return sacrosanct || betterVampires; }
        bool WereOverhaul() const { return growl || moonlightTales; }
        bool OverlayTexturesOk() const { return sfoTextures || wpTextures || co2Textures || lyruTextures; }
    };

    SoftDeps& Deps();

    // Face Discoloration Fix (FaceGenFixes.dll), a requirement. A head rebuilt while the game runs (new hair
    // or eyes, a booth remesh) comes out dark without it, on any game version, so those changes wait for it.
    bool FaceRebuildSafe();
    void ProbeSoftDeps();  // call on data loaded / post post load
    void LogSoftDeps();

    // Board Config tab payload (plugins + overlay pack readiness).
    nlohmann::json ConfigStatusJson();
}
