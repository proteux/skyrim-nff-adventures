#include "mutation/SoftDeps.h"

#include "Debug.h"
#include "game/Nff.h"
#include "mutation/OverlayApply.h"
#include "mutation/UserMutations.h"

namespace nffa::mutation {
    namespace {
        bool ModPresent(const char* name) {
            auto* data = RE::TESDataHandler::GetSingleton();
            return data && data->LookupModByName(name) != nullptr;
        }

        nlohmann::json PluginRow(const char* id, const char* label, bool ok, const char* role, const char* note = "") {
            nlohmann::json j{ { "id", id }, { "label", label }, { "ok", ok }, { "role", role } };
            if (note && note[0]) {
                j["note"] = note;
            }
            return j;
        }

        // So a typo in mutations.user.json shows up on the board, not only in the log.
        nlohmann::json UserMutationsRow(const UserMutations& user) {
            std::string note = user.error;
            if (note.empty()) {
                note = std::format("{} turned off", user.off.size());
                if (!user.changed.empty()) {
                    note += std::format(", {} with other odds", user.changed.size());
                }
                if (!user.warnings.empty()) {
                    note += std::format(". Skipped: {}", user.warnings.front());
                    if (user.warnings.size() > 1) {
                        note += std::format(" (and {} more, see the log)", user.warnings.size() - 1);
                    }
                }
            } else {
                note += ". The file was ignored";
            }
            auto row = PluginRow("userMutations", "Your mutations.user.json", user.error.empty(), "settings", note.c_str());
            row["warn"] = !user.error.empty() || !user.warnings.empty();
            return row;
        }
    }

    SoftDeps& Deps() {
        static SoftDeps d;
        return d;
    }

    bool FaceRebuildSafe() {
        static const bool loaded = GetModuleHandleA("FaceGenFixes.dll") != nullptr;
        return loaded;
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
        d.ksHairdos = ModPresent("KS Hairdo's.esp");
        d.faceFix = FaceRebuildSafe();

        d.sfoTextures = OverlayTextureExists("Actors/Character/overlays/SFO/Face/Face Scar Slashed Cheek.dds") ||
                        OverlayTextureExists("Actors/Character/overlays/SFO/Face/Face Scar Eye.dds");
        d.wpTextures = OverlayTextureExists("Actors/Character/overlays/WP/013_TribalRavager_femalebody.dds") ||
                       OverlayTextureExists("Actors/Character/overlays/WP/006_Bonesy_femalebody.dds");
        d.co2Textures = OverlayTextureExists("Actors/Character/Overlays/Community Overlays/CO 2/31 Body F.dds");
        d.lyruTextures =
            OverlayTextureExists("Actors/Character/Character Assets/Overlays/LyruTattooPack/EsdeathTattoo.dds");
    }

    void LogSoftDeps() {
        ProbeSoftDeps();
        const auto& d = Deps();
        logger::info(
            "Soft-deps: NFF={} Magelight={} RaceMenu={} Override={} OBody={} LotD={} "
            "SFO={} WP={} CO2={} Lyru={} Sacrosanct={} BetterVampires={} Growl={} Moonlight={} WetFunction={} KSHairdos={} FaceFix={}",
            d.nff, d.magelight, d.raceMenu, d.skeeOverride, d.obody, d.lotd, d.sfoTextures, d.wpTextures, d.co2Textures,
            d.lyruTextures, d.sacrosanct, d.betterVampires, d.growl, d.moonlightTales, d.wetFunction, d.ksHairdos, d.faceFix);
        if (!d.faceFix) {
            logger::warn("Face Discoloration Fix (FaceGenFixes.dll) not loaded: new hair and eye looks are skipped");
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
            "VampireReal hemomancy ladder (nightlife/undead successes)"));
        plugins.push_back(PluginRow("betterVampires", "Better Vampires", d.betterVampires, "soft",
            "VampireReal cosmetics only (no disease)"));
        plugins.push_back(PluginRow("growl", "Growl", d.growl, "soft",
            "WereReal Beastblood ladder (wilderness successes) + temp Beast Form"));
        plugins.push_back(PluginRow("moonlight", "Moonlight Tales", d.moonlightTales, "soft",
            d.growl ? "Growl present — NFFA Beast Form armed" : "WereReal cosmetics only (no transform)"));
        plugins.push_back(PluginRow("wetFunction", "Wet Function Redux", d.wetFunction, "soft",
            "Sweaty skin for hangovers and withdrawal"));
        plugins.push_back(PluginRow("ksHairdos", "KS Hairdo's", d.ksHairdos, "soft",
            d.ksHairdos ? "New hairstyles after adventures" : "New hairstyles use base game hair"));
        plugins.push_back(PluginRow("faceFix", "Face Discoloration Fix", d.faceFix, "required",
            d.faceFix ? "Hair and eye changes" : "Hair and eye changes skipped (1.0.4+ on 1.7)"));
        if (const auto& user = CurrentUserMutations(); user.present) {
            plugins.push_back(UserMutationsRow(user));
        }

        nlohmann::json packs = nlohmann::json::array();
        packs.push_back(PluginRow("sfo", "SFO Skin Feature Overlays", d.sfoTextures, "overlay", "Scar textures"));
        packs.push_back(PluginRow("wp", "WP war paints", d.wpTextures, "overlay", "Beast / undead / spriggan marks"));
        packs.push_back(PluginRow("co2", "Community Overlays 2", d.co2Textures, "overlay", "Rituals / pale-eyed markings"));
        packs.push_back(PluginRow("lyru", "Lyru's Tattoo Pack", d.lyruTextures, "overlay", "Body brands"));

        nlohmann::json overlays{
            { "overrideReady", d.skeeOverride },
            { "anyPack", d.OverlayTexturesOk() },
        };
        if (!d.skeeOverride) {
            overlays["hint"] = "SKEE Override missing — adventure scars/paints disabled.";
        } else if (!d.OverlayTexturesOk()) {
            overlays["hint"] = "No SFO/WP/CO2/Lyru overlay textures found — talk reveals still work.";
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
