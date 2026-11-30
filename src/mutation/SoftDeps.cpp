#include "mutation/SoftDeps.h"

#include "Debug.h"

namespace nffa::mutation {
    SoftDeps& Deps() {
        static SoftDeps d;
        return d;
    }

    void ProbeSoftDeps() {
        auto* data = RE::TESDataHandler::GetSingleton();
        auto& d = Deps();
        if (!data) {
            return;
        }
        d.skee = data->LookupModByName("RaceMenu.esp") != nullptr || data->LookupModByName("skee64.dll") != nullptr ||
                 data->LookupModByName("RaceMenuPlugin.esp") != nullptr;
        // RaceMenu.esp is the usual marker; SKEE DLL is not a "mod" in the plugin list — BodySync already
        // probes the interface. SoftDeps.skee here means RaceMenu/overlay assets likely present.
        d.raceMenu = data->LookupModByName("RaceMenu.esp") != nullptr;
        d.obody = data->LookupModByName("OBody.esp") != nullptr || data->LookupModByName("OBody NG.esp") != nullptr;
        d.sacrosanct = data->LookupModByName("Sacrosanct - Vampires of Skyrim.esp") != nullptr;
        d.betterVampires = data->LookupModByName("Better Vampires.esp") != nullptr;
        d.growl = data->LookupModByName("Growl - Werebeasts of Skyrim.esp") != nullptr;
        d.moonlightTales = data->LookupModByName("Moonlight Tales Special Edition.esp") != nullptr ||
                           data->LookupModByName("MoonlightTalesEssentials.esp") != nullptr;
    }

    void LogSoftDeps() {
        const auto& d = Deps();
        logger::info(
            "Mutation soft-deps: RaceMenu/overlays={} OBody={} Sacrosanct={} BetterVampires={} Growl={} Moonlight={}",
            d.raceMenu || d.skee, d.obody, d.sacrosanct, d.betterVampires, d.growl, d.moonlightTales);
    }
}
