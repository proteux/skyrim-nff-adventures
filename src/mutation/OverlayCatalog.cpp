#include "mutation/OverlayCatalog.h"

#include "mutation/CatalogData.h"

#include <algorithm>
#include <random>

namespace nffa::mutation {
    namespace {
        using SV = std::string_view;

        std::string ToNiPath(SV forwardSlashRel) {
            std::string out(forwardSlashRel);
            std::replace(out.begin(), out.end(), '/', '\\');
            return out;
        }

        std::string FirstExisting(const std::function<bool(SV)>& exists, std::initializer_list<SV> cands) {
            for (SV c : cands) {
                if (!c.empty() && exists(c)) {
                    return ToNiPath(c);
                }
            }
            return {};
        }

        // SFO "Face X M.dds" and WP/TC "_femalehead_m.dds" are RaceMenu warpaint masks, not male versions: they have
        // no transparency, so on an overlay they show as a solid black face. Both sexes use the plain file.
        std::string PickSfo(const std::function<bool(SV)>& exists, SV folder, SV file) {
            return FirstExisting(exists, { std::string("Actors/Character/overlays/SFO/") + std::string(folder) + std::string(file) });
        }

        std::string PickHead(const std::function<bool(SV)>& exists, SV pack, SV stem) {
            return FirstExisting(exists,
                { "Actors/Character/overlays/" + std::string(pack) + "/" + std::string(stem) + "_femalehead.dds" });
        }

        std::string PickBody(const std::function<bool(SV)>& exists, SV pack, SV stem) {
            const std::string base = "Actors/Character/overlays/" + std::string(pack) + "/" + std::string(stem);
            const std::string body = base + "_femalebody.dds";
            const std::string unp = base + "_UNP_femalebody.dds";
            return FirstExisting(exists, { body, unp });
        }

        // Any pack's texture. Some designs only come in a female version, so males fall back to that.
        std::string PickTexture(bool female, const std::function<bool(SV)>& exists, SV folder, SV name) {
            constexpr SV kSex = "{sex}";
            const std::string path = std::string(folder) + std::string(name) + ".dds";
            const auto at = path.find(kSex);
            if (at == std::string::npos) {
                return FirstExisting(exists, { path });
            }
            std::string f = path, m = path;
            f.replace(at, kSex.size(), "F");
            m.replace(at, kSex.size(), "M");
            return female ? FirstExisting(exists, { f }) : FirstExisting(exists, { m, f });
        }

        std::string ResolveCandidate(const OverlayCandidate& c, OverlayArea area, bool female,
            const std::function<bool(SV)>& exists) {
            if (c.kind == "sfo-face") {
                if (area != OverlayArea::Face) {
                    return {};
                }
                return PickSfo(exists, "Face/", c.name + ".dds");
            }
            if (c.kind == "sfo-body") {
                if (area != OverlayArea::Body) {
                    return {};
                }
                return PickSfo(exists, "", c.name);
            }
            if (c.kind == "wp-head") {
                if (area != OverlayArea::Face) {
                    return {};
                }
                return PickHead(exists, "WP", c.name);
            }
            if (c.kind == "wp-body") {
                if (area != OverlayArea::Body) {
                    return {};
                }
                return PickBody(exists, "WP", c.name);
            }
            if (c.kind == "tc-head") {
                if (area != OverlayArea::Face) {
                    return {};
                }
                return PickHead(exists, "TC/NA", c.name);
            }
            if (c.kind == "tc-body") {
                if (area != OverlayArea::Body) {
                    return {};
                }
                return PickBody(exists, "TC/NA", c.name);
            }
            if (c.kind == "texture") {
                return PickTexture(female, exists, "Actors/Character/", c.name);
            }
            if (c.kind == "file") {
                return PickTexture(female, exists, "", c.name);
            }
            if (c.kind == "nffa-wash") {
                const std::string path =
                    std::string("Actors/Character/overlays/NFFA/") + std::string(c.name) + ".dds";
                return FirstExisting(exists, { path });
            }
            return {};
        }
    }

    int OverlayPriority(MutId id) {
        if (const auto* def = FindMutDef(id)) {
            return def->overlayPriority;
        }
        return 99;
    }

    std::vector<OverlayArea> OverlayAreasFor(MutId id) {
        const auto* def = FindMutDef(id);
        if (!def) {
            return {};
        }
        std::vector<OverlayArea> areas;
        // Prefer body first when both exist for brands/marks (matches prior order for those muts),
        // face-first for scar-only / eye muts / whole-body washes (priority 0).
        const bool hasFace = !def->faceCandidates.empty();
        const bool hasBody = !def->bodyCandidates.empty();
        const bool hasHands = !def->handsCandidates.empty();
        const bool hasFeet = !def->feetCandidates.empty();
        if (hasBody && hasFace) {
            const bool faceFirst = def->overlayPriority == 0;
            if (faceFirst) {
                areas.push_back(OverlayArea::Face);
                areas.push_back(OverlayArea::Body);
            } else {
                areas.push_back(OverlayArea::Body);
                areas.push_back(OverlayArea::Face);
            }
        } else if (hasFace) {
            areas.push_back(OverlayArea::Face);
        } else if (hasBody) {
            areas.push_back(OverlayArea::Body);
        }
        if (hasHands) {
            areas.push_back(OverlayArea::Hands);
        }
        if (hasFeet) {
            areas.push_back(OverlayArea::Feet);
        }
        return areas;
    }

    std::string OverlayNodeName(OverlayArea area, std::uint8_t slot) {
        const char* part = "Face";
        switch (area) {
        case OverlayArea::Body: part = "Body"; break;
        case OverlayArea::Hands: part = "Hands"; break;
        case OverlayArea::Feet: part = "Feet"; break;
        default: break;
        }
        return std::string(part) + " [ovl" + std::to_string(slot) + "]";
    }

    namespace {
        std::string NormNiKey(std::string_view p) {
            std::string out(p);
            for (char& c : out) {
                if (c == '/') {
                    c = '\\';
                }
            }
            return out;
        }

        bool Excluded(const std::string& niPath, const std::vector<std::string>& exclude) {
            const auto key = NormNiKey(niPath);
            return std::any_of(exclude.begin(), exclude.end(),
                [&](const std::string& e) { return NormNiKey(e) == key; });
        }
    }

    namespace {
        const std::vector<OverlayCandidate>& CandidatesFor(const MutDef& def, OverlayArea area) {
            switch (area) {
            case OverlayArea::Body: return def.bodyCandidates;
            case OverlayArea::Hands: return def.handsCandidates;
            case OverlayArea::Feet: return def.feetCandidates;
            default: return def.faceCandidates;
            }
        }
    }

    std::vector<std::string> ListOverlayPaths(MutId id, OverlayArea area, bool female,
        const std::function<bool(std::string_view)>& exists, const DesignFilter& allows) {
        std::vector<std::string> out;
        const auto* def = exists ? FindMutDef(id) : nullptr;
        if (!def) {
            return out;
        }
        for (const bool backup : { false, true }) {
            for (const auto& c : CandidatesFor(*def, area)) {
                if (c.backup != backup || (allows && !allows(c.who))) {
                    continue;
                }
                if (auto p = ResolveCandidate(c, area, female, exists); !p.empty()) {
                    if (std::find(out.begin(), out.end(), p) == out.end()) {
                        out.push_back(std::move(p));
                    }
                }
            }
            if (!out.empty()) {
                break;
            }
        }
        return out;
    }

    OverlayLook OverlayLookFor(MutId id, OverlayArea area, bool female, std::string_view path,
        const std::function<bool(std::string_view)>& exists) {
        OverlayLook look;
        const auto* def = exists ? FindMutDef(id) : nullptr;
        if (!def) {
            return look;
        }
        look.tint = def->overlayTint;
        look.alpha = def->overlayAlpha;
        for (const auto& c : CandidatesFor(*def, area)) {
            if (ResolveCandidate(c, area, female, exists) == path) {
                look.tint = c.tint >= 0 ? c.tint : look.tint;
                look.alpha = c.alpha >= 0.0f ? c.alpha : look.alpha;
                look.glow = c.glow;
                look.glowStrength = c.glowStrength;
                break;
            }
        }
        return look;
    }

    std::string ResolveOverlayPath(MutId id, OverlayArea area, bool female,
        const std::function<bool(std::string_view)>& exists, std::uint32_t rngSeed,
        const std::vector<std::string>& exclude, const DesignFilter& allows) {
        auto paths = ListOverlayPaths(id, area, female, exists, allows);
        std::erase_if(paths, [&](const std::string& p) { return Excluded(p, exclude); });
        if (paths.empty()) {
            return {};
        }
        std::mt19937 rng(rngSeed ^ (static_cast<std::uint32_t>(id) * 0x9E3779B9u) ^
                         (static_cast<std::uint32_t>(area) * 0x85EBCA6Bu));
        std::uniform_int_distribution<std::size_t> dist(0, paths.size() - 1);
        return paths[dist(rng)];
    }
}
