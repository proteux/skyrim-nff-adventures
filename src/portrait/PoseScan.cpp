#include "portrait/PoseScan.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>
#include <string_view>
#include <system_error>
#include <unordered_set>
#include <utility>

namespace nffa::portrait {
    namespace {
        std::string Lower(std::string_view s) {
            std::string out(s);
            std::ranges::transform(out, out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return out;
        }

        // Event names go through JSON to the board and back, so keep to plain ASCII.
        bool PlainAscii(std::string_view s) {
            return std::ranges::all_of(s, [](unsigned char c) { return c > 0x20 && c < 0x7F; });
        }

        void ReadOptions(std::string_view block, ScannedPose& pose) {
            std::stringstream ss{ std::string(block) };
            std::string opt;
            while (std::getline(ss, opt, ',')) {
                opt = Lower(opt);
                if (opt == "a") {
                    pose.once = true;
                } else if (opt == "o") {
                    pose.object = true;
                } else if (opt == "md") {
                    pose.moves = true;
                }
            }
        }

        std::string Utf8(const std::filesystem::path& p) {
            const auto u = p.u8string();
            return std::string(reinterpret_cast<const char*>(u.data()), u.size());
        }
    }

    std::vector<ScannedPose> ParseFnisList(std::istream& in) {
        std::vector<ScannedPose> out;
        std::unordered_set<std::string> seen;
        bool lastKept = false;  // an MD line belongs to the animation above it
        std::string line;
        while (std::getline(in, line)) {
            std::istringstream words(line);  // also drops tabs and the CR of CRLF
            std::string type;
            if (!(words >> type) || type.front() == '\'') {
                continue;
            }
            type = Lower(type);
            if (type == "md") {
                if (lastKept) {
                    out.back().moves = true;
                }
                continue;
            }
            if (type == "rd") {
                continue;
            }
            lastKept = false;
            if (type != "b" && type != "o" && type != "s" && type != "so") {
                continue;
            }
            ScannedPose pose;
            pose.object = type == "o" || type == "so";
            std::string word;
            bool more = static_cast<bool>(words >> word);
            while (more && word.front() == '-') {
                ReadOptions(std::string_view(word).substr(1), pose);
                more = static_cast<bool>(words >> word);
            }
            std::string file;
            if (!more || !(words >> file) || word.front() == '\'' || file.front() == '\'' || !PlainAscii(word)) {
                continue;
            }
            if (!seen.insert(Lower(word)).second) {
                continue;
            }
            pose.event = std::move(word);
            out.push_back(std::move(pose));
            lastKept = true;
        }
        return out;
    }

    std::vector<PoseMod> ScanFnisLists(const std::filesystem::path& animationsDir) {
        std::vector<PoseMod> out;
        std::error_code ec;
        for (std::filesystem::directory_iterator it(animationsDir, ec), end; !ec && it != end; it.increment(ec)) {
            std::error_code dirEc;
            if (!it->is_directory(dirEc)) {
                continue;
            }
            // The engines require the list to be named after its folder, so there is no need to walk
            // folders that can hold thousands of animations.
            const auto folder = it->path().filename();
            std::filesystem::path name = L"FNIS_";
            name += folder;
            name += L"_List.txt";
            std::ifstream in(it->path() / name);
            if (!in) {
                continue;
            }
            PoseMod mod{ Utf8(folder), ParseFnisList(in) };
            if (!mod.poses.empty()) {
                out.push_back(std::move(mod));
            }
        }
        std::ranges::sort(out, {}, [](const PoseMod& m) { return Lower(m.name); });
        return out;
    }
}
