#pragma once

namespace nffa::portrait {
    // File stem for portraits\<stem>.png / dossiers\<stem>.png.
    // Stable across load orders: model::RefOf(form).stem() (plugin_sanitized_000abc).
    // Falls back to the legacy runtime-FormID hex when the form has no source plugin.
    std::string StemFor(RE::TESForm* form);
    std::string StemForId(RE::FormID runtimeId);

    // Old naming: 8 lowercase hex digits of the runtime FormID.
    std::string LegacyStem(RE::FormID runtimeId);

    // If portraits\<legacy>.png / dossiers\<legacy>.png exist and the <stem> files do not,
    // rename them. Safe to call on any thread (filesystem only).
    void MigrateLegacyStem(const std::filesystem::path& outputRoot, const std::string& stem, const std::string& legacy);

    // Migrate hex→stem in global + scoped roots, then copy unscoped latest into the save scope.
    void PrepareStem(const std::string& stem, const std::string& legacy);
}
