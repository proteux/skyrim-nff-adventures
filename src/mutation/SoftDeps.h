#pragma once

namespace nffa::mutation {
    struct SoftDeps {
        bool skee = false;
        bool obody = false;
        bool raceMenu = false;
        bool sacrosanct = false;
        bool betterVampires = false;
        bool growl = false;
        bool moonlightTales = false;

        bool VampireOverhaul() const { return sacrosanct || betterVampires; }
        bool WereOverhaul() const { return growl || moonlightTales; }
    };

    SoftDeps& Deps();
    void ProbeSoftDeps();  // call on data loaded / post post load
    void LogSoftDeps();
}
