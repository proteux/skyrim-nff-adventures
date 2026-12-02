#include "mutation/SoftDeps.h"

#include "Debug.h"
#include "game/Nff.h"
#include "mutation/OverlayApply.h"
#include "portrait/Settings.h"

#include <SimpleIni.h>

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

        int ReadSkeePlayerOnly() {
            const auto path = portrait::GameDir() / "Data" / "SKSE" / "Plugins" / "skee64.ini";
            CSimpleIniW ini;
            ini.SetUnicode();
            if (ini.LoadFile(path.c_str()) < 0) {
                return -1;
            }
            // Default in RaceMenu's sample INI is 1 (player-only).
            return static_cast<int>(ini.GetLongValue(L"Overlays", L"bPlayerOnly", 1));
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

        d.sfoTextures = TextureExists("Actors/Character/overlays/SFO/Face/Face Scar Slashed Cheek.dds") ||
                        TextureExists("Actors/Character/overlays/SFO/Face/Face Scar Eye.dds");
        d.wpTextures = TextureExists("Actors/Character/overlays/WP/013_TribalRavager_femalebody.dds") ||
                       TextureExists("Actors/Character/overlays/WP/006_Bonesy_femalebody.dds");
        d.tcTextures = TextureExists("Actors/Character/overlays/TC/NA/001_Mourning_femalehead.dds");

        d.skeePlayerOnly = ReadSkeePlayerOnly();
    }

    void LogSoftDeps() {
        ProbeSoftDeps();
        const auto& d = Deps();
        logger::info(
            "Soft-deps: NFF={} Magelight={} RaceMenu={} Override={} OBody={} LotD={} "
            "SFO={} WP={} TC={} bPlayerOnly={} Sacrosanct={} BetterVampires={} Growl={} Moonlight={}",
            d.nff, d.magelight, d.raceMenu, d.skeeOverride, d.obody, d.lotd, d.sfoTextures, d.wpTextures, d.tcTextures,
            d.skeePlayerOnly, d.sacrosanct, d.betterVampires, d.growl, d.moonlightTales);
        if (d.skeeOverride && d.skeePlayerOnly == 1) {
            logger::info(
                "RaceMenu bPlayerOnly=1 (default) — OK; NFFA applies overlays per follower via NiOverride.AddOverlays. "
                "Do not set bPlayerOnly=0 (RaceMenu warns it and it can hang loads).");
        }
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
            "VampireReal bails to cosmetic"));
        plugins.push_back(PluginRow("betterVampires", "Better Vampires", d.betterVampires, "soft",
            "VampireReal bails to cosmetic"));
        plugins.push_back(PluginRow("growl", "Growl", d.growl, "soft", "WereReal stays cosmetic"));
        plugins.push_back(PluginRow("moonlight", "Moonlight Tales", d.moonlightTales, "soft",
            "WereReal stays cosmetic"));

        nlohmann::json packs = nlohmann::json::array();
        packs.push_back(PluginRow("sfo", "SFO Skin Feature Overlays", d.sfoTextures, "overlay",
            "Scar textures"));
        packs.push_back(PluginRow("wp", "WP war paints", d.wpTextures, "overlay", "Brand / ritual / marks"));
        packs.push_back(PluginRow("tc", "TC/NA paints", d.tcTextures, "overlay", "Pale / vamp cosmetics"));

        nlohmann::json overlays{
            { "playerOnly", d.skeePlayerOnly },
            { "npcOverlaysOk", d.NpcOverlaysEnabled() },
            { "overrideReady", d.skeeOverride },
            { "anyPack", d.OverlayTexturesOk() },
        };
        if (d.skeePlayerOnly < 0) {
            overlays["hint"] = "Could not read Data/SKSE/Plugins/skee64.ini";
        } else if (d.skeePlayerOnly == 1) {
            overlays["hint"] =
                "bPlayerOnly=1 (recommended). Per-follower AddOverlays still paints adventure scars; leave this at 1.";
        } else {
            overlays["hint"] =
                "bPlayerOnly=0 enables global NPC overlays (RaceMenu: not recommended; can hang loads). Prefer 1.";
        }

        return nlohmann::json{
            { "plugins", std::move(plugins) },
            { "packs", std::move(packs) },
            { "overlays", std::move(overlays) },
        };
    }
}
