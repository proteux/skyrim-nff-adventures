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

        std::string PickSfoFace(bool female, const std::function<bool(SV)>& exists, SV baseNoExt) {
            const std::string male = std::string("Actors/Character/overlays/SFO/Face/") + std::string(baseNoExt) + " M.dds";
            const std::string fem = std::string("Actors/Character/overlays/SFO/Face/") + std::string(baseNoExt) + ".dds";
            if (female) {
                return FirstExisting(exists, { fem, male });
            }
            return FirstExisting(exists, { male, fem });
        }

        std::string PickSfoBody(const std::function<bool(SV)>& exists, SV file) {
            const std::string path = std::string("Actors/Character/overlays/SFO/") + std::string(file);
            return FirstExisting(exists, { path });
        }

        std::string PickWpHead(bool female, const std::function<bool(SV)>& exists, SV stem) {
            const std::string male =
                std::string("Actors/Character/overlays/WP/") + std::string(stem) + "_femalehead_m.dds";
            const std::string fem =
                std::string("Actors/Character/overlays/WP/") + std::string(stem) + "_femalehead.dds";
            if (female) {
                return FirstExisting(exists, { fem, male });
            }
            return FirstExisting(exists, { male, fem });
        }

        std::string PickWpBody(const std::function<bool(SV)>& exists, SV stem) {
            const std::string body =
                std::string("Actors/Character/overlays/WP/") + std::string(stem) + "_femalebody.dds";
            const std::string unp =
                std::string("Actors/Character/overlays/WP/") + std::string(stem) + "_UNP_femalebody.dds";
            return FirstExisting(exists, { body, unp });
        }

        std::string PickTcHead(bool female, const std::function<bool(SV)>& exists, SV stem) {
            const std::string male =
                std::string("Actors/Character/overlays/TC/NA/") + std::string(stem) + "_femalehead_m.dds";
            const std::string fem =
                std::string("Actors/Character/overlays/TC/NA/") + std::string(stem) + "_femalehead.dds";
            if (female) {
                return FirstExisting(exists, { fem, male });
            }
            return FirstExisting(exists, { male, fem });
        }

        std::string PickTcBody(const std::function<bool(SV)>& exists, SV stem) {
            const std::string body =
                std::string("Actors/Character/overlays/TC/NA/") + std::string(stem) + "_femalebody.dds";
            const std::string unp =
                std::string("Actors/Character/overlays/TC/NA/") + std::string(stem) + "_UNP_femalebody.dds";
            return FirstExisting(exists, { body, unp });
        }

        std::string ResolveCandidate(const OverlayCandidate& c, OverlayArea area, bool female,
            const std::function<bool(SV)>& exists) {
            if (c.kind == "sfo-face") {
                if (area != OverlayArea::Face) {
                    return {};
                }
                return PickSfoFace(female, exists, c.name);
            }
            if (c.kind == "sfo-body") {
                if (area != OverlayArea::Body) {
                    return {};
                }
                return PickSfoBody(exists, c.name);
            }
            if (c.kind == "wp-head") {
                if (area != OverlayArea::Face) {
                    return {};
                }
                return PickWpHead(female, exists, c.name);
            }
            if (c.kind == "wp-body") {
                if (area != OverlayArea::Body) {
                    return {};
                }
                return PickWpBody(exists, c.name);
            }
            if (c.kind == "tc-head") {
                if (area != OverlayArea::Face) {
                    return {};
                }
                return PickTcHead(female, exists, c.name);
            }
            if (c.kind == "tc-body") {
                if (area != OverlayArea::Body) {
                    return {};
                }
                return PickTcBody(exists, c.name);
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

    std::int32_t OverlayTintFor(MutId id) {
        if (const auto* def = FindMutDef(id)) {
            return def->overlayTint;
        }
        return -1;
    }

    float OverlayAlphaFor(MutId id) {
        if (const auto* def = FindMutDef(id)) {
            return def->overlayAlpha;
        }
        return 1.0f;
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

    std::vector<std::string> ListOverlayPaths(MutId id, OverlayArea area, bool female,
        const std::function<bool(std::string_view)>& exists) {
        std::vector<std::string> out;
        if (!exists) {
            return out;
        }
        const auto* def = FindMutDef(id);
        if (!def) {
            return out;
        }
        const std::vector<OverlayCandidate>* cands = &def->faceCandidates;
        switch (area) {
        case OverlayArea::Body: cands = &def->bodyCandidates; break;
        case OverlayArea::Hands: cands = &def->handsCandidates; break;
        case OverlayArea::Feet: cands = &def->feetCandidates; break;
        default: break;
        }
        for (const auto& c : *cands) {
            if (auto p = ResolveCandidate(c, area, female, exists); !p.empty()) {
                if (std::find(out.begin(), out.end(), p) == out.end()) {
                    out.push_back(std::move(p));
                }
            }
        }
        return out;
    }

    std::string ResolveOverlayPath(MutId id, OverlayArea area, bool female,
        const std::function<bool(std::string_view)>& exists, std::uint32_t rngSeed,
        const std::vector<std::string>& exclude) {
        auto paths = ListOverlayPaths(id, area, female, exists);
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
