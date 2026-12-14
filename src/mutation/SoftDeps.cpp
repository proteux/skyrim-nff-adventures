#include "mutation/SoftDeps.h"

#include "Debug.h"
#include "game/Nff.h"
#include "mutation/OverlayApply.h"
#include "portrait/Settings.h"

#include <filesystem>

namespace nffa::mutation {
    namespace {
        bool ModPresent(const char* name) {
            auto* data = RE::TESDataHandler::GetSingleton();
            return data && data->LookupModByName(name) != nullptr;
        }

        bool TextureExists(std::string_view forwardRel) {
            const auto full = portrait::GameDir() / "Data" / "Textures" / std::string(forwardRel);
            std::error_code ec;
            return std::filesystem::is_regular_file(full, ec);
        }

        nlohmann::json PluginRow(const char* id, const char* label, bool ok, const char* role, const char* note = "") {
            nlohmann::json j{ { "id", id }, { "label", label }, { "ok", ok }, { "role", role } };
            if (note && note[0]) {
                j["note"] = note;
            }
            return j;
        }
    }

    SoftDeps& Deps() {
        static SoftDeps d;
        return d;
    }

    void ProbeSoftDeps() {
        auto& d = Deps();
        d.nff = game::NffPresent();
        d.magelight = GetModuleHandleA("Magelight.dll") != nullptr || GetModuleHandleA("Magelight1.dll") != nullptr;
        d.raceMenu = ModPresent("RaceMenu.esp") || ModPresent("RaceMenuPlugin.esp");
        d.skeeOverride = OverrideReady();
        d.obody = ModPresent("OBody.esp") || ModPresent("OBody NG.esp");
        d.lotd = ModPresent("LegacyoftheDragonborn.esm");
        d.sacrosanct = ModPresent("Sacrosanct - Vampires of Skyrim.esp");
        d.betterVampires = ModPresent("Better Vampires.esp");
        d.growl = ModPresent("Growl - Werebeasts of Skyrim.esp");
        d.moonlightTales = ModPresent("Moonlight Tales Special Edition.esp") || ModPresent("MoonlightTalesEssentials.esp");
        d.wetFunction = ModPresent("WetFunction.esp");

        d.sfoTextures = TextureExists("Actors/Character/overlays/SFO/Face/Face Scar Slashed Cheek.dds") ||
                        TextureExists("Actors/Character/overlays/SFO/Face/Face Scar Eye.dds");
        d.wpTextures = TextureExists("Actors/Character/overlays/WP/013_TribalRavager_femalebody.dds") ||
                       TextureExists("Actors/Character/overlays/WP/006_Bonesy_femalebody.dds");
        d.tcTextures = TextureExists("Actors/Character/overlays/TC/NA/001_Mourning_femalehead.dds");
    }

    void LogSoftDeps() {
        ProbeSoftDeps();
        const auto& d = Deps();
        logger::info(
            "Soft-deps: NFF={} Magelight={} RaceMenu={} Override={} OBody={} LotD={} "
            "SFO={} WP={} TC={} Sacrosanct={} BetterVampires={} Growl={} Moonlight={} WetFunction={}",
            d.nff, d.magelight, d.raceMenu, d.skeeOverride, d.obody, d.lotd, d.sfoTextures, d.wpTextures, d.tcTextures,
            d.sacrosanct, d.betterVampires, d.growl, d.moonlightTales, d.wetFunction);
    }

    nlohmann::json ConfigStatusJson() {
        ProbeSoftDeps();
        const auto& d = Deps();

        nlohmann::json plugins = nlohmann::json::array();
        plugins.push_back(PluginRow("nff", "Nether's Follower Framework", d.nff, "required",
            d.nff ? "" : "Board missions need NFF followers"));
        plugins.push_back(PluginRow("magelight", "Magelight UI", d.magelight, "required",
            d.magelight ? "0.16.0+" : "Board / portrait review unavailable"));
        plugins.push_back(PluginRow("racemenu", "RaceMenu", d.raceMenu, "soft",
            "Body morphs and overlay nodes"));
        plugins.push_back(PluginRow("override", "SKEE Override", d.skeeOverride, "soft",
            d.skeeOverride ? "Overlay writes ready" : "Adventure scars/paints disabled"));
        plugins.push_back(PluginRow("obody", "OBody NG", d.obody, "soft", "Portrait booth body sync"));
        plugins.push_back(PluginRow("lotd", "Legacy of the Dragonborn", d.lotd, "soft", "Gold bonus on success"));
        plugins.push_back(PluginRow("sacrosanct", "Sacrosanct", d.sacrosanct, "soft",
            "VampireReal hemomancy ladder (nightlife/undead successes)"));
        plugins.push_back(PluginRow("betterVampires", "Better Vampires", d.betterVampires, "soft",
            "VampireReal cosmetics only (no disease)"));
        plugins.push_back(PluginRow("growl", "Growl", d.growl, "soft",
            "WereReal Beastblood ladder (wilderness successes) + temp Beast Form"));
        plugins.push_back(PluginRow("moonlight", "Moonlight Tales", d.moonlightTales, "soft",
            d.growl ? "Growl present — NFFA Beast Form armed" : "WereReal cosmetics only (no transform)"));
        plugins.push_back(PluginRow("wetFunction", "Wet Function Redux", d.wetFunction, "soft",
            "Sweaty skin for hangovers and withdrawal"));

        nlohmann::json packs = nlohmann::json::array();
        packs.push_back(PluginRow("sfo", "SFO Skin Feature Overlays", d.sfoTextures, "overlay", "Scar textures"));
        packs.push_back(PluginRow("wp", "WP war paints", d.wpTextures, "overlay", "Brand / ritual / marks"));
        packs.push_back(PluginRow("tc", "TC/NA paints", d.tcTextures, "overlay", "Pale / vamp cosmetics"));

        nlohmann::json overlays{
            { "overrideReady", d.skeeOverride },
            { "anyPack", d.OverlayTexturesOk() },
        };
        if (!d.skeeOverride) {
            overlays["hint"] = "SKEE Override missing — adventure scars/paints disabled.";
        } else if (!d.OverlayTexturesOk()) {
            overlays["hint"] = "No SFO/WP/TC overlay textures found — talk reveals still work.";
        } else {
            overlays["hint"] = "Override ready — scars paint via AddOverlays when a pack maps.";
        }

        return nlohmann::json{
            { "plugins", std::move(plugins) },
            { "packs", std::move(packs) },
            { "overlays", std::move(overlays) },
        };
    }
}
