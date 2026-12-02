#include "mutation/OverlayCatalog.h"

#include <algorithm>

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

        // Prefer sex-specific, then unisex/female fallback.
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

        // WP/TC: male head *_femalehead_m.dds; female *_femalehead.dds; body *_femalebody.dds.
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
    }

    int OverlayPriority(MutId id) {
        switch (id) {
        case MutId::ScarFace:
        case MutId::ScarBurn:
        case MutId::ScarClaw:
        case MutId::MissingEye:
        case MutId::FalmerScarred:
            return 0;
        case MutId::TattooBrand:
        case MutId::TattooRitual:
        case MutId::SprigganMark:
        case MutId::DraugrTouched:
            return 1;
        case MutId::Frostbitten:
        case MutId::PaleEyes:
        case MutId::VampireCosmetic:
        case MutId::WereCosmetic:
            return 2;
        default:
            return 99;
        }
    }

    std::vector<OverlayArea> OverlayAreasFor(MutId id) {
        switch (id) {
        case MutId::ScarFace:
        case MutId::MissingEye:
        case MutId::FalmerScarred:
        case MutId::Frostbitten:
        case MutId::PaleEyes:
        case MutId::VampireCosmetic:
            return { OverlayArea::Face };
        case MutId::ScarBurn:
        case MutId::ScarClaw:
            return { OverlayArea::Face, OverlayArea::Body };
        case MutId::TattooBrand:
        case MutId::TattooRitual:
        case MutId::DraugrTouched:
        case MutId::WereCosmetic:
            return { OverlayArea::Body, OverlayArea::Face };
        case MutId::SprigganMark:
            return { OverlayArea::Body };
        default:
            return {};
        }
    }

    std::int32_t OverlayTintFor(MutId id) {
        switch (id) {
        case MutId::Frostbitten:
            return 0x8899AA;  // cool grey-blue
        case MutId::PaleEyes:
            return 0xCCDDEE;
        case MutId::VampireCosmetic:
            return 0x332244;
        default:
            return -1;
        }
    }

    std::string OverlayNodeName(OverlayArea area, std::uint8_t slot) {
        if (area == OverlayArea::Body) {
            return "Body [ovl" + std::to_string(slot) + "]";
        }
        return "Face [ovl" + std::to_string(slot) + "]";
    }

    std::string ResolveOverlayPath(MutId id, OverlayArea area, bool female,
        const std::function<bool(std::string_view)>& exists) {
        if (!exists) {
            return {};
        }

        switch (id) {
        case MutId::ScarFace: {
            if (area != OverlayArea::Face) {
                return {};
            }
            if (auto p = PickSfoFace(female, exists, "Face Scar Slashed Cheek"); !p.empty()) {
                return p;
            }
            if (auto p = PickSfoFace(female, exists, "Face Scar Slashed"); !p.empty()) {
                return p;
            }
            if (auto p = PickSfoFace(female, exists, "Face Scar Mouth Gash 1"); !p.empty()) {
                return p;
            }
            return PickSfoFace(female, exists, "Face Scar Mysterious");
        }
        case MutId::ScarBurn: {
            if (area == OverlayArea::Face) {
                return PickSfoFace(female, exists, "Face Scar Burn Side 1");
            }
            if (auto p = PickSfoBody(exists, "Scars Burn Back.dds"); !p.empty()) {
                return p;
            }
            if (auto p = PickSfoBody(exists, "Scars Burn Shoulder.dds"); !p.empty()) {
                return p;
            }
            return PickSfoBody(exists, "Scars Burn Belly 1.dds");
        }
        case MutId::ScarClaw: {
            if (area == OverlayArea::Face) {
                if (auto p = PickSfoFace(female, exists, "Face Scar Slashed"); !p.empty()) {
                    return p;
                }
                return PickSfoFace(female, exists, "Face Scar Slashed Cheek");
            }
            return PickSfoBody(exists, "Scars Clawed Back.dds");
        }
        case MutId::MissingEye: {
            if (area != OverlayArea::Face) {
                return {};
            }
            return PickSfoFace(female, exists, "Face Scar Eye");
        }
        case MutId::FalmerScarred: {
            if (area != OverlayArea::Face) {
                return {};
            }
            if (auto p = PickSfoFace(female, exists, "Face Scar Eye"); !p.empty()) {
                return p;
            }
            return PickSfoFace(female, exists, "Face Scar Mysterious");
        }
        case MutId::TattooBrand: {
            if (area == OverlayArea::Body) {
                if (auto p = PickWpBody(exists, "013_TribalRavager"); !p.empty()) {
                    return p;
                }
                if (auto p = PickWpBody(exists, "010_Bravery"); !p.empty()) {
                    return p;
                }
                return PickWpBody(exists, "001_StraightLines");
            }
            if (auto p = PickWpHead(female, exists, "013_TribalRavager"); !p.empty()) {
                return p;
            }
            if (auto p = PickWpHead(female, exists, "010_Bravery"); !p.empty()) {
                return p;
            }
            return PickWpHead(female, exists, "001_StraightLines");
        }
        case MutId::TattooRitual: {
            if (area == OverlayArea::Body) {
                if (auto p = PickWpBody(exists, "007_Circles"); !p.empty()) {
                    return p;
                }
                if (auto p = PickWpBody(exists, "009_Egyptian"); !p.empty()) {
                    return p;
                }
                if (auto p = PickWpBody(exists, "014_Lunari"); !p.empty()) {
                    return p;
                }
                return PickWpBody(exists, "019_Knots");
            }
            if (auto p = PickWpHead(female, exists, "007_Circles"); !p.empty()) {
                return p;
            }
            if (auto p = PickWpHead(female, exists, "009_Egyptian"); !p.empty()) {
                return p;
            }
            if (auto p = PickWpHead(female, exists, "014_Lunari"); !p.empty()) {
                return p;
            }
            return PickWpHead(female, exists, "019_Knots");
        }
        case MutId::SprigganMark: {
            if (area != OverlayArea::Body) {
                return {};
            }
            if (auto p = PickWpBody(exists, "018_Grass"); !p.empty()) {
                return p;
            }
            return PickWpBody(exists, "017_Bugs");
        }
        case MutId::DraugrTouched: {
            if (area == OverlayArea::Body) {
                if (auto p = PickWpBody(exists, "006_Bonesy"); !p.empty()) {
                    return p;
                }
                return PickWpBody(exists, "012_Plates");
            }
            if (auto p = PickWpHead(female, exists, "006_Bonesy"); !p.empty()) {
                return p;
            }
            return PickWpHead(female, exists, "012_Plates");
        }
        case MutId::Frostbitten: {
            if (area != OverlayArea::Face) {
                return {};
            }
            // Soft: freckles / birthmark stand-in with cooler tint applied separately.
            if (auto p = PickSfoFace(female, exists, "Face Freckles 1"); !p.empty()) {
                return p;
            }
            return PickSfoFace(female, exists, "Face Scar Mysterious");
        }
        case MutId::PaleEyes:
        case MutId::VampireCosmetic: {
            if (area != OverlayArea::Face) {
                return {};
            }
            if (auto p = PickTcHead(female, exists, "001_Mourning"); !p.empty()) {
                return p;
            }
            // Last-resort soft cosmetic: TC warrior paint if Mourning missing.
            return PickTcHead(female, exists, "003_Warrior");
        }
        case MutId::WereCosmetic: {
            if (area == OverlayArea::Body) {
                if (auto p = PickWpBody(exists, "006_Bonesy"); !p.empty()) {
                    return p;
                }
                return PickWpBody(exists, "017_Bugs");
            }
            if (auto p = PickWpHead(female, exists, "006_Bonesy"); !p.empty()) {
                return p;
            }
            return PickWpHead(female, exists, "017_Bugs");
        }
        default:
            return {};
        }
    }
}
