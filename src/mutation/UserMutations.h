#pragma once

// The player's own mutations.user.json: weights that win over mutations.json. Updates replace that file, never
// this one. A weight of 0 turns a mutation off.

#include "mutation/CatalogData.h"

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace nffa::mutation {
    struct UserMutations {
        bool present = false;               // there is a file
        std::string error;                  // why the whole file was ignored; empty = read
        std::vector<std::string> off;       // ids turned off
        std::vector<std::string> changed;   // ids with another weight
        std::vector<std::string> warnings;  // rows that were skipped
    };

    // Changes only weights. A bad row is skipped; a file that can't be read changes nothing.
    UserMutations ApplyUserMutations(std::vector<MutDef>& defs, std::string_view json);
    // Applies the file to the catalog in use. No file is fine. Call once, after mutations.json.
    const UserMutations& LoadUserMutationsFile(const std::filesystem::path& path);
    const UserMutations& CurrentUserMutations();
}
