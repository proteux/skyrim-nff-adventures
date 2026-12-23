#pragma once

#include <filesystem>
#include <istream>
#include <string>
#include <vector>

// Finds animations other mods added through FNIS list files. FNIS, Nemesis and Pandora all build
// the behavior graph from those files, and each animation is then played by its event name.
namespace nffa::portrait {
    struct ScannedPose {
        std::string event;
        bool once = false;    // -a: plays through and stops, instead of looping
        bool object = false;  // -o: comes with a prop
        bool moves = false;   // -md or MD lines: carries motion, so the actor may shift
        bool scene = false;   // the names say it has a partner: Hug_0 with Hug_1, or Hug_A1_S1 with Hug_A2_S1
    };

    struct PoseMod {
        std::string name;  // folder under animations/
        std::vector<ScannedPose> poses;
    };

    // Standalone animations in one list file: basic (b, o) and the first stage of a sequence (s, so).
    // Furniture, paired, offset and alternate animations, and later sequence stages, are left out.
    std::vector<ScannedPose> ParseFnisList(std::istream& in);

    // Sets scene. Goes by names alone, so it is a good guess, not a fact.
    void MarkScenes(std::vector<ScannedPose>& poses);

    // Every <mod>/FNIS_<mod>_List.txt under animationsDir, sorted by name. Mods with nothing usable are left out.
    std::vector<PoseMod> ScanFnisLists(const std::filesystem::path& animationsDir);
}
