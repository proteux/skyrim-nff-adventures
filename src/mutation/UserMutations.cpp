#include "mutation/UserMutations.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <format>
#include <fstream>
#include <sstream>

namespace nffa::mutation {
    namespace {
        constexpr double kMaxWeight = 1000.0;

        UserMutations g_user;

        std::string Lower(std::string_view s) {
            std::string out(s);
            std::ranges::transform(out, out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return out;
        }

        // The parser's own message can quote broken text, which the board couldn't show. A line number will do.
        std::string BadJson(std::string_view text, std::size_t byte) {
            const auto before = text.substr(0, byte > 0 ? byte - 1 : 0);
            return std::format("Not valid JSON, near line {}", 1 + std::ranges::count(before, '\n'));
        }
    }

    UserMutations ApplyUserMutations(std::vector<MutDef>& defs, std::string_view json) {
        UserMutations out;
        out.present = true;
        nlohmann::json root;
        try {
            root = nlohmann::json::parse(json, nullptr, true, true);
        } catch (const nlohmann::json::parse_error& e) {
            out.error = BadJson(json, e.byte);
            return out;
        } catch (const nlohmann::json::exception&) {
            out.error = "Not valid JSON";
            return out;
        }
        const auto rows = root.is_object() ? root.find("mutations") : root.end();
        if (!root.is_object() || rows == root.end() || !rows->is_array()) {
            out.error = "Needs a \"mutations\" list";
            return out;
        }

        std::vector<MutId> touched;
        int number = 0;
        for (const auto& row : *rows) {
            ++number;
            const auto id = row.is_object() ? row.find("id") : row.end();
            if (!row.is_object() || id == row.end() || !id->is_string()) {
                out.warnings.push_back(std::format("Row {} has no id", number));
                continue;
            }
            const auto name = id->get<std::string>();
            const auto def = std::ranges::find_if(defs,
                [wanted = Lower(name)](const MutDef& d) { return Lower(MutIdName(d.id)) == wanted; });
            if (def == defs.end()) {
                out.warnings.push_back(std::format("\"{}\" is not a mutation", name));
                continue;
            }
            const auto weight = row.find("weight");
            const double value = weight != row.end() && weight->is_number() ? weight->get<double>() : -1.0;
            if (!(value >= 0.0 && value <= kMaxWeight)) {
                out.warnings.push_back(std::format("\"{}\" needs a weight from 0 to {:.0f}", name, kMaxWeight));
                continue;
            }
            def->weight = static_cast<float>(value);
            def->userOff = def->weight <= 0.0f;
            if (!std::ranges::contains(touched, def->id)) {
                touched.push_back(def->id);
            }
        }
        for (const auto& def : defs) {
            if (std::ranges::contains(touched, def.id)) {
                (def.userOff ? out.off : out.changed).emplace_back(MutIdName(def.id));
            }
        }
        return out;
    }

    const UserMutations& LoadUserMutationsFile(const std::filesystem::path& path) {
        g_user = {};
        std::error_code ec;
        if (!std::filesystem::exists(path, ec)) {
            return g_user;
        }
        std::ifstream in(path, std::ios::binary);
        std::ostringstream text;
        if (in) {
            text << in.rdbuf();
        }
        if (!in) {
            g_user.present = true;
            g_user.error = "Could not open the file, or it is empty";
            return g_user;
        }
        auto defs = MutationCatalog();
        g_user = ApplyUserMutations(defs, text.str());
        ReplaceMutationCatalog(std::move(defs));
        return g_user;
    }

    const UserMutations& CurrentUserMutations() { return g_user; }
}
