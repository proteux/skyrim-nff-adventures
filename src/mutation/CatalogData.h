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
        // sfo-face | sfo-body | wp-head | wp-body | tc-head | tc-body | nffa-wash, or "texture" for any pack:
        // name is then the path under Actors/Character without ".dds", with {sex} where the file has F or M.
        std::string kind;
        std::string name;
        std::int32_t tint = -1;  // 0x00RRGGBB; -1 = the mutation's overlayTint
        float alpha = -1.0f;     // 0..1; negative = the mutation's overlayAlpha
        std::int32_t glow = -1;  // glow color 0x00RRGGBB; -1 = no glow
        float glowStrength = 1.0f;
        bool backup = false;  // only used when none of the area's other designs are installed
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
        bool userOff = false;  // turned off in the player's mutations.user.json: never rolled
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
        // HairShift only: plugins whose playable hairs it picks from, and whether base game hairs stand in
        // when none of those fit (or none are installed). "hairFallback": "vanilla" | "none".
        std::vector<std::string> hairPlugins;
        bool hairVanillaFallback = true;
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
    // Invalidates pointers from FindMutDef: only while starting up.
    void ReplaceMutationCatalog(std::vector<MutDef> defs);
    const MutDef* FindMutDef(MutId id);
}
