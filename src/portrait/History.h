#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace nffa::portrait {
    // File layout under portraits/ and dossiers/:
    //   <stem>.png           — latest Accepted
    //   <stem>.pending.png   — shoot under review
    //   <stem>.<unix_ms>.png — archived Accepted versions

    struct PortraitEntry {
        std::string id;  // empty = latest; otherwise decimal unix_ms archive suffix
        std::filesystem::path dossier;
        std::filesystem::path mug;
        std::uint64_t rev = 0;
    };

    std::string LatestFileName(std::string_view stem);
    std::string PendingFileName(std::string_view stem);
    std::string ArchiveFileName(std::string_view stem, std::uint64_t ms);

    // True when filename is stem.<digits>.png (not .pending).
    bool ParseArchiveFileName(std::string_view stem, std::string_view filename, std::uint64_t* outMs);

    std::uint64_t FileRev(const std::filesystem::path& path);

    // Newest first: latest (id "") then archives by ms descending.
    std::vector<PortraitEntry> ListPortraits(const std::filesystem::path& root, std::string_view stem);

    // Rev of the Accepted portrait (<stem>.png) right now; 0 when there is none.
    std::uint64_t LatestRev(const std::filesystem::path& root, std::string_view stem);

    // The entry of a ListPortraits result whose rev is `rev`; null when it was deleted (or rev is 0).
    // Archiving and promoting rename files, which keeps their write time, so a rev keeps
    // pointing at the same picture.
    const PortraitEntry* FindByRev(const std::vector<PortraitEntry>& list, std::uint64_t rev);

    // Delete stem.pending.png in both folders. True if at least one removed or neither existed.
    bool DeletePending(const std::filesystem::path& root, std::string_view stem);

    // Archive existing latest (if any), then promote pending → latest. False if pending missing.
    bool AcceptPending(const std::filesystem::path& root, std::string_view stem);

    // Delete one entry. id empty = latest (then promote newest archive). False on missing target.
    bool DeleteEntry(const std::filesystem::path& root, std::string_view stem, std::string_view id);

    // Delete latest pair only (legacy helper).
    void DeleteLatest(const std::filesystem::path& root, std::string_view stem);

    // Per-save layout: OutputRoot/saves/<scope>/portraits|dossiers/
    std::filesystem::path ScopedRoot(const std::filesystem::path& outputRoot, std::string_view scope);
    // Magelight URL prefix from views/board|booth → "../../saves/<scope>/"
    std::string MagelightBaseForScope(std::string_view scope);

    // If scoped latest is missing but unscoped OutputRoot has it, copy (not move) into scope.
    void ImportUnscopedLatest(const std::filesystem::path& scopedRoot, const std::filesystem::path& unscopedRoot,
        std::string_view stem);
}
