#pragma once

#include "mission/Types.h"
#include "model/FormRef.h"
#include "mutation/Ids.h"
#include "mutation/Who.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace nffa::mutation {
    struct OverlayCandidate {
        // sfo-face | sfo-body | wp-head | wp-body | tc-head | tc-body | nffa-wash, or "texture" for any pack:
        // name is then the path under Actors/Character without ".dds", with {sex} where the file has F or M.
        // "file" is the same from Data/Textures, for art kept elsewhere.
        std::string kind;
        std::string name;
        std::int32_t tint = -1;  // 0x00RRGGBB; -1 = the mutation's overlayTint
        float alpha = -1.0f;     // 0..1; negative = the mutation's overlayAlpha
        std::int32_t glow = -1;  // glow color 0x00RRGGBB; -1 = no glow
        float glowStrength = 1.0f;
        bool backup = false;  // only used when none of the area's other designs are installed
        Who who;              // only asked when a design is picked; one already worn stays
    };

    // One line of a mutation's effect on mission Power. Family and tags both given: both must match.
    struct PowerRule {
        std::optional<mission::Family> family;
        std::vector<Tag> tags;  // any of these
        float mult = 1.0f;
        float otherwise = 1.0f;  // when the rule doesn't match
        bool fear = false;       // replaces every other factor on a match
    };

    struct RevealLine {
        std::string text;
        Who who;  // lines that name the follower win over the general ones
    };

    struct GiftItem {
        model::FormRef form;
        std::int32_t count = 1;
    };

    struct SkillXpGrant {
        mission::Family family = mission::Family::Combat;
        int points = 0;
    };

    // Turns into another mutation of the same pack, after a while or when it lands again.
    struct Becomes {
        MutId id = MutId::None;
        float afterDays = 0.0f;  // 0 = not by time
        bool onRepeat = false;
        float chance = 1.0f;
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
        std::vector<RevealLine> reveal;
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

        // --- What it does. Built-ins and packs share these; a few built-ins add C++ on top. ---
        std::vector<PowerRule> power;                    // applied in order
        std::vector<model::FormRef> abilities;           // held as long as the mutation is
        std::vector<std::pair<std::string, float>> stats;  // StatNames(), permanent while held
        std::vector<GiftItem> items;                     // once per gain
        std::optional<SkillXpGrant> skillXp;             // once per gain
        std::vector<std::pair<std::string, float>> morphs;
        float opacity = -1.0f;                           // negative = leave alone
        model::FormRef hairColorForm;                    // hairTint is read from it once the game has loaded

        // --- When it comes and goes ---
        std::string pack;       // pack id; empty = built-in
        bool rollable = true;   // false: known, but never rolled (a row the player removed)
        bool ownRoll = false;   // rolled by itself with the chances below, not from the shared pool
        float chanceSuccess = 0.0f;
        float chanceFail = 0.0f;
        bool talk = true;       // false: no reveal and no report line
        Who who;                // asked when it could be gained, never afterwards
        std::vector<std::string> requiresPlugins;
        std::vector<std::string> exclusive;  // one per group; "pack:group" unless shared
        std::vector<MutId> conflicts;
        std::vector<MutId> replaces;
        float lastsDays = 0.0f;  // 0 = permanent
        std::vector<model::FormRef> endsOnEffect;
        std::optional<Becomes> becomes;
    };

    // Stat names the data files may use; Apply.cpp maps them to actor values.
    const std::vector<std::string_view>& StatNames();
    // hairTint colors the ESP ships a color form for. Keep in step with HairTintApply.cpp.
    inline constexpr std::int32_t kShippedHairTints[] = { 0x5A0C14, 0x7A7A5A, 0xB8B8C0, 0x3A1458, 0x3C2414 };

    // Catalog hairTint for a mut; -1 if unset / unknown.
    std::int32_t HairTintFor(MutId id);
    inline bool IsHairTintMut(MutId id) { return HairTintFor(id) >= 0; }

    // Catalog eyes keyword for a mut; empty if unset. VampireReal falls back to "vampire".
    std::string EyesKeywordFor(MutId id);
    inline bool IsEyesMut(MutId id) { return !EyesKeywordFor(id).empty(); }

    // Reads the built-in mutations and drops any packs (Packs.h loads those on top). What a row leaves out of
    // its effects comes from the embedded copy, and so does a row the file lacks, except that it never rolls.
    bool LoadMutationCatalogJson(std::string_view json, std::string* err = nullptr);
    bool LoadMutationCatalogFile(const std::filesystem::path& path, std::string* err = nullptr);
    // Load embedded defaults if the catalog is still empty.
    void EnsureMutationCatalog();
    // Force embedded defaults (tests / fallback after a bad file).
    void LoadEmbeddedMutationCatalog();

    // Built-ins first, then packs. A reload swaps in a new list; old ones live until the game exits, so
    // references and MutDef pointers stay valid.
    const std::vector<MutDef>& MutationCatalog();
    // The built-ins alone, as the last file load left them.
    const std::vector<MutDef>& BuiltinMutations();
    void PublishMutationCatalog(std::vector<MutDef> defs);
    // Null when unknown, or when its pack is missing or switched off: it then lies dormant.
    const MutDef* FindMutDef(MutId id);
    // Its label, else its name.
    std::string MutLabel(MutId id);
}
