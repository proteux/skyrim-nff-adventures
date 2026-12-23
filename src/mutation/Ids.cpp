#include "mutation/Ids.h"

#include <algorithm>
#include <deque>
#include <limits>
#include <mutex>
#include <string>
#include <unordered_map>

namespace nffa::mutation {
    namespace {
        constexpr std::uint16_t kFirst = static_cast<std::uint16_t>(MutId::Count) + 1;

        // Papyrus asks from the VM thread while the game thread loads or rolls.
        std::mutex g_mx;
        std::deque<std::string> g_names;  // index + kFirst = id; a deque never moves its strings
        std::unordered_map<std::string, MutId> g_ids;

        MutId Registered(std::string_view name) {
            const auto it = g_ids.find(std::string(name));
            return it == g_ids.end() ? MutId::None : it->second;
        }
    }

    const char* MutIdName(MutId id) {
        if (!IsPackMut(id)) {
            return BuiltinMutName(id);
        }
        std::lock_guard lock(g_mx);
        const auto index = static_cast<std::size_t>(static_cast<std::uint16_t>(id) - kFirst);
        return index < g_names.size() ? g_names[index].c_str() : "None";
    }

    MutId MutIdFromName(std::string_view name) {
        for (std::uint16_t i = 1; i < static_cast<std::uint16_t>(MutId::Count); ++i) {
            const auto id = static_cast<MutId>(i);
            if (BuiltinMutName(id) == name) {
                return id;
            }
        }
        std::lock_guard lock(g_mx);
        return Registered(name);
    }

    bool IsPackMutName(std::string_view name) {
        const auto colon = name.find(':');
        if (colon == std::string_view::npos || colon == 0 || colon + 1 == name.size()) {
            return false;
        }
        const auto word = [](char c) {
            return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
        };
        return std::ranges::all_of(name.substr(0, colon), word) && std::ranges::all_of(name.substr(colon + 1), word);
    }

    MutId RegisterMutName(std::string_view name) {
        if (!IsPackMutName(name)) {
            return MutId::None;
        }
        std::lock_guard lock(g_mx);
        if (const auto known = Registered(name); known != MutId::None) {
            return known;
        }
        const auto next = kFirst + g_names.size();
        if (next > std::numeric_limits<std::uint16_t>::max()) {
            return MutId::None;
        }
        const auto id = static_cast<MutId>(next);
        g_names.emplace_back(name);
        g_ids.emplace(std::string(name), id);
        return id;
    }

    MutId MutIdFromSave(std::string_view name) {
        const auto id = MutIdFromName(name);
        return id != MutId::None ? id : RegisterMutName(name);
    }
}
