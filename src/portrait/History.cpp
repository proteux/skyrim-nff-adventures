#include "portrait/History.h"

#include <algorithm>
#include <chrono>
#include <format>
#include <system_error>

namespace nffa::portrait {
    namespace {
        std::wstring Wide(std::string_view s) { return std::wstring(s.begin(), s.end()); }

        std::filesystem::path FolderFile(const std::filesystem::path& root, const wchar_t* folder, std::string_view file) {
            return root / folder / Wide(file);
        }

        bool ExistsFile(const std::filesystem::path& p) {
            std::error_code ec;
            return std::filesystem::is_regular_file(p, ec);
        }

        void RemoveFile(const std::filesystem::path& p) {
            std::error_code ec;
            std::filesystem::remove(p, ec);
        }

        bool RenameFile(const std::filesystem::path& from, const std::filesystem::path& to) {
            std::error_code ec;
            std::filesystem::rename(from, to, ec);
            return !ec;
        }

        std::uint64_t NowMs() {
            using namespace std::chrono;
            return static_cast<std::uint64_t>(duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count());
        }

        void RemovePair(const std::filesystem::path& root, std::string_view file) {
            RemoveFile(FolderFile(root, L"portraits", file));
            RemoveFile(FolderFile(root, L"dossiers", file));
        }

        bool RenamePair(const std::filesystem::path& root, std::string_view fromFile, std::string_view toFile) {
            bool any = false;
            bool ok = true;
            for (const wchar_t* folder : { L"portraits", L"dossiers" }) {
                const auto from = FolderFile(root, folder, fromFile);
                const auto to = FolderFile(root, folder, toFile);
                if (!ExistsFile(from)) {
                    continue;
                }
                any = true;
                if (ExistsFile(to)) {
                    RemoveFile(to);
                }
                if (!RenameFile(from, to)) {
                    ok = false;
                }
            }
            return any && ok;
        }

        std::vector<std::uint64_t> ListArchiveIds(const std::filesystem::path& root, std::string_view stem) {
            std::vector<std::uint64_t> ids;
            std::error_code ec;
            const auto dir = root / L"dossiers";
            if (!std::filesystem::is_directory(dir, ec)) {
                return ids;
            }
            for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
                if (ec || !entry.is_regular_file(ec)) {
                    continue;
                }
                const auto name = entry.path().filename().string();
                std::uint64_t ms = 0;
                if (ParseArchiveFileName(stem, name, &ms)) {
                    ids.push_back(ms);
                }
            }
            // Also pick up mug-only archives.
            const auto mugDir = root / L"portraits";
            if (std::filesystem::is_directory(mugDir, ec)) {
                for (const auto& entry : std::filesystem::directory_iterator(mugDir, ec)) {
                    if (ec || !entry.is_regular_file(ec)) {
                        continue;
                    }
                    const auto name = entry.path().filename().string();
                    std::uint64_t ms = 0;
                    if (!ParseArchiveFileName(stem, name, &ms)) {
                        continue;
                    }
                    if (std::find(ids.begin(), ids.end(), ms) == ids.end()) {
                        ids.push_back(ms);
                    }
                }
            }
            std::sort(ids.begin(), ids.end(), std::greater<>());
            return ids;
        }

        bool PromoteNewestArchive(const std::filesystem::path& root, std::string_view stem) {
            const auto ids = ListArchiveIds(root, stem);
            if (ids.empty()) {
                return true;
            }
            return RenamePair(root, ArchiveFileName(stem, ids.front()), LatestFileName(stem));
        }
    }

    std::string LatestFileName(std::string_view stem) { return std::string(stem) + ".png"; }

    std::string PendingFileName(std::string_view stem) { return std::string(stem) + ".pending.png"; }

    std::string ArchiveFileName(std::string_view stem, std::uint64_t ms) {
        return std::format("{}.{}.png", stem, ms);
    }

    bool ParseArchiveFileName(std::string_view stem, std::string_view filename, std::uint64_t* outMs) {
        if (stem.empty() || filename.size() <= stem.size() + 5) {
            return false;
        }
        if (!filename.starts_with(stem) || filename[stem.size()] != '.' || !filename.ends_with(".png")) {
            return false;
        }
        const auto mid = filename.substr(stem.size() + 1, filename.size() - stem.size() - 5);
        if (mid.empty() || mid == "pending") {
            return false;
        }
        for (char c : mid) {
            if (c < '0' || c > '9') {
                return false;
            }
        }
        try {
            const auto ms = static_cast<std::uint64_t>(std::stoull(std::string(mid)));
            if (outMs) {
                *outMs = ms;
            }
            return true;
        } catch (...) {
            return false;
        }
    }

    std::string CardFileName(std::string_view stem, std::uint64_t dossierRev) {
        return ArchiveFileName(stem, dossierRev);
    }

    std::string CurrentCard(const std::filesystem::path& root, std::string_view stem, std::uint64_t* outDossierRev) {
        const auto rev = stem.empty() ? 0 : FileRev(FolderFile(root, L"dossiers", LatestFileName(stem)));
        if (outDossierRev) {
            *outDossierRev = rev;
        }
        if (!rev) {
            return {};
        }
        auto name = CardFileName(stem, rev);
        return ExistsFile(FolderFile(root, L"cards", name)) ? name : std::string{};
    }

    std::vector<std::filesystem::path> StaleCards(const std::filesystem::path& root, std::string_view stem,
        std::uint64_t keepRev) {
        std::vector<std::filesystem::path> out;
        std::error_code ec;
        const auto dir = root / L"cards";
        if (stem.empty() || !std::filesystem::is_directory(dir, ec)) {
            return out;
        }
        for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
            if (ec || !entry.is_regular_file(ec)) {
                continue;
            }
            std::uint64_t rev = 0;
            if (ParseArchiveFileName(stem, entry.path().filename().string(), &rev) && rev != keepRev) {
                out.push_back(entry.path());
            }
        }
        return out;
    }

    std::uint64_t FileRev(const std::filesystem::path& path) {
        std::error_code ec;
        if (!std::filesystem::is_regular_file(path, ec)) {
            return 0;
        }
        const auto ft = std::filesystem::last_write_time(path, ec);
        if (ec) {
            return 0;
        }
        return static_cast<std::uint64_t>(ft.time_since_epoch().count());
    }

    std::vector<PortraitEntry> ListPortraits(const std::filesystem::path& root, std::string_view stem) {
        std::vector<PortraitEntry> out;
        if (stem.empty()) {
            return out;
        }
        const auto latest = LatestFileName(stem);
        const auto mugLatest = FolderFile(root, L"portraits", latest);
        const auto dosLatest = FolderFile(root, L"dossiers", latest);
        if (ExistsFile(mugLatest) || ExistsFile(dosLatest)) {
            PortraitEntry e;
            e.id = {};
            e.mug = mugLatest;
            e.dossier = dosLatest;
            e.rev = FileRev(ExistsFile(dosLatest) ? dosLatest : mugLatest);
            out.push_back(std::move(e));
        }
        for (const auto ms : ListArchiveIds(root, stem)) {
            const auto file = ArchiveFileName(stem, ms);
            PortraitEntry e;
            e.id = std::to_string(ms);
            e.mug = FolderFile(root, L"portraits", file);
            e.dossier = FolderFile(root, L"dossiers", file);
            if (!ExistsFile(e.mug) && !ExistsFile(e.dossier)) {
                continue;
            }
            e.rev = FileRev(ExistsFile(e.dossier) ? e.dossier : e.mug);
            out.push_back(std::move(e));
        }
        return out;
    }

    std::uint64_t LatestRev(const std::filesystem::path& root, std::string_view stem) {
        const auto list = ListPortraits(root, stem);
        return (!list.empty() && list.front().id.empty()) ? list.front().rev : 0;
    }

    const PortraitEntry* FindByRev(const std::vector<PortraitEntry>& list, std::uint64_t rev) {
        if (rev == 0) {
            return nullptr;
        }
        for (const auto& e : list) {
            if (e.rev == rev) {
                return &e;
            }
        }
        return nullptr;
    }

    bool DeletePending(const std::filesystem::path& root, std::string_view stem) {
        if (stem.empty()) {
            return false;
        }
        RemovePair(root, PendingFileName(stem));
        return true;
    }

    bool AcceptPending(const std::filesystem::path& root, std::string_view stem) {
        if (stem.empty()) {
            return false;
        }
        const auto pending = PendingFileName(stem);
        const auto mugPending = FolderFile(root, L"portraits", pending);
        const auto dosPending = FolderFile(root, L"dossiers", pending);
        if (!ExistsFile(mugPending) && !ExistsFile(dosPending)) {
            return false;
        }

        const auto latest = LatestFileName(stem);
        if (ExistsFile(FolderFile(root, L"portraits", latest)) || ExistsFile(FolderFile(root, L"dossiers", latest))) {
            // Avoid colliding with an existing archive id.
            auto ms = NowMs();
            while (ExistsFile(FolderFile(root, L"portraits", ArchiveFileName(stem, ms))) ||
                   ExistsFile(FolderFile(root, L"dossiers", ArchiveFileName(stem, ms)))) {
                ++ms;
            }
            if (!RenamePair(root, latest, ArchiveFileName(stem, ms))) {
                return false;
            }
        }
        return RenamePair(root, pending, latest);
    }

    bool DeleteEntry(const std::filesystem::path& root, std::string_view stem, std::string_view id) {
        if (stem.empty()) {
            return false;
        }
        if (id.empty()) {
            const auto latest = LatestFileName(stem);
            if (!ExistsFile(FolderFile(root, L"portraits", latest)) && !ExistsFile(FolderFile(root, L"dossiers", latest))) {
                return false;
            }
            RemovePair(root, latest);
            PromoteNewestArchive(root, stem);
            return true;
        }
        std::uint64_t ms = 0;
        try {
            ms = static_cast<std::uint64_t>(std::stoull(std::string(id)));
        } catch (...) {
            return false;
        }
        const auto file = ArchiveFileName(stem, ms);
        if (!ExistsFile(FolderFile(root, L"portraits", file)) && !ExistsFile(FolderFile(root, L"dossiers", file))) {
            return false;
        }
        RemovePair(root, file);
        return true;
    }

    void DeleteLatest(const std::filesystem::path& root, std::string_view stem) {
        if (stem.empty()) {
            return;
        }
        RemovePair(root, LatestFileName(stem));
    }

    std::filesystem::path ScopedRoot(const std::filesystem::path& outputRoot, std::string_view scope) {
        return outputRoot / "saves" / std::filesystem::path(scope);
    }

    std::string MagelightBaseForScope(std::string_view scope) {
        return std::format("../../saves/{}/", scope);
    }

    void ImportUnscopedLatest(const std::filesystem::path& scopedRoot, const std::filesystem::path& unscopedRoot,
        std::string_view stem) {
        if (stem.empty() || scopedRoot.empty() || unscopedRoot.empty() || scopedRoot == unscopedRoot) {
            return;
        }
        const auto latest = LatestFileName(stem);
        for (const wchar_t* folder : { L"portraits", L"dossiers" }) {
            const auto from = FolderFile(unscopedRoot, folder, latest);
            const auto to = FolderFile(scopedRoot, folder, latest);
            if (!ExistsFile(from) || ExistsFile(to)) {
                continue;
            }
            std::error_code ec;
            std::filesystem::create_directories(to.parent_path(), ec);
            std::filesystem::copy_file(from, to, std::filesystem::copy_options::skip_existing, ec);
        }
    }
}
