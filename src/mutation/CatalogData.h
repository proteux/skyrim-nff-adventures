#pragma once

#include "mission/Types.h"
#include "mutation/Ids.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace nffa::mutation {
    struct OverlayCandidate {
        std::string kind;  // sfo-face | sfo-body | wp-head | wp-body | tc-head | tc-body | nffa-wash
        std::string name;
    };

    struct MutDef {
        MutId id = MutId::None;
        float weight = 1.0f;
        int minTier = 1;
        bool onSuccess = true;
        bool onFail = true;
        Tag biasTag = Tag::None;
        float biasMult = 2.0f;
        std::unordered_map<mission::Family, float> familyBias;
        float failWeightMult = 1.0f;  // applied on failure when > 1
        // If set, only enters the roll pool when ctx.family matches.
        bool hasSkillFamily = false;
        mission::Family skillFamily = mission::Family::Combat;
        bool showInConfig = true;
        std::string label;
        std::string group;
        std::string cryptic;
        std::string reveal[2];
        int overlayPriority = 99;
        std::int32_t overlayTint = -1;
        float overlayAlpha = 1.0f;
        std::vector<OverlayCandidate> faceCandidates;
        std::vector<OverlayCandidate> bodyCandidates;
        std::vector<OverlayCandidate> handsCandidates;
        std::vector<OverlayCandidate> feetCandidates;
        // Optional hair color 0x00RRGGBB; -1 = no hair tint from this mut.
        std::int32_t hairTint = -1;
        // Optional eye HeadPart keyword (e.g. "blue", "green", "white", "vampire"); empty = none.
        std::string eyesKeyword;
    };

    // Catalog hairTint for a mut; -1 if unset / unknown.
    std::int32_t HairTintFor(MutId id);
    inline bool IsHairTintMut(MutId id) { return HairTintFor(id) >= 0; }

    // Catalog eyes keyword for a mut; empty if unset. VampireReal falls back to "vampire".
    std::string EyesKeywordFor(MutId id);
    inline bool IsEyesMut(MutId id) { return !EyesKeywordFor(id).empty(); }

    // Parse JSON text into the in-memory catalog (replaces prior contents on success).
    bool LoadMutationCatalogJson(std::string_view json, std::string* err = nullptr);
    bool LoadMutationCatalogFile(const std::filesystem::path& path, std::string* err = nullptr);
    // Load embedded defaults if the catalog is still empty.
    void EnsureMutationCatalog();
    // Force embedded defaults (tests / fallback after a bad file).
    void LoadEmbeddedMutationCatalog();

    const std::vector<MutDef>& MutationCatalog();
    const MutDef* FindMutDef(MutId id);
}
