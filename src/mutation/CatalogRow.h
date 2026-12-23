#pragma once

// Reads one mutation row. mutations.json and the packs share it.

#include "mutation/CatalogData.h"

#include <functional>
#include <span>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace nffa::mutation {
    using WarnFn = std::function<void(const std::string&)>;

    struct RowContext {
        std::string pack;                                // empty = built-in row
        std::function<MutId(std::string_view)> resolve;  // an id written in this file; None if unknown
        const MutDef* fallback = nullptr;                // effects to use where the row says nothing
        WarnFn warn;                                     // problems, already naming the row
    };

    MutDef ParseMutRow(const nlohmann::json& row, MutId id, std::string_view name, const RowContext& ctx);
    // A pack's additions to a built-in: odds, reveal lines and designs.
    void ParseExtendRow(const nlohmann::json& row, const RowContext& ctx, MutDef& target);

    // "Plugin.esp|0x800". Load order digits are dropped.
    bool ParseFormRef(std::string_view text, model::FormRef& out);

    std::span<const std::string_view> MutationFields();
    std::span<const std::string_view> ExtendFields();
    // Warns about names the loader doesn't know, with the closest one it does.
    void WarnUnknownFields(const nlohmann::json& object, std::span<const std::string_view> known, std::string_view where,
        const WarnFn& warn);
    std::vector<std::string> ReadStrings(const nlohmann::json& object, const char* key, const WarnFn& warn);
}
