#include "mutation/CatalogRow.h"

#include "mutation/Catalog.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <format>
#include <numeric>

namespace nffa::mutation {
    namespace {
        using nlohmann::json;
        using SV = std::string_view;

        constexpr SV kMutationFields[] = { "id", "label", "group", "weight", "chance", "minTier", "onSuccess", "onFail",
            "tag", "tagBias", "familyBias", "failWeightMult", "skillFamily", "config", "who", "requires", "cryptic",
            "reveal", "talk", "power", "stats", "abilities", "skillXp", "items", "overlays", "morphs", "opacity",
            "hairTint", "hairColorForm", "eyes", "lastsDays", "endsOnEffect", "becomes", "replaces", "conflicts",
            "exclusive" };
        constexpr SV kExtendFields[] = { "id", "weight", "minTier", "onSuccess", "onFail", "tag", "tagBias", "familyBias",
            "failWeightMult", "reveal", "overlays" };
        constexpr SV kOverlayFields[] = { "priority", "tint", "alpha", "face", "body", "hands", "feet" };
        constexpr SV kDesignFields[] = { "kind", "name", "tint", "alpha", "glow", "glowStrength", "backup", "who" };
        constexpr SV kDesignKinds[] = { "texture", "file", "sfo-face", "sfo-body", "wp-head", "wp-body", "tc-head",
            "tc-body", "nffa-wash" };
        constexpr SV kPowerFields[] = { "family", "tags", "mult", "otherwise", "fear" };
        constexpr SV kWhoFields[] = { "race", "keyword", "sex", "faction", "spell", "follower", "mutation", "not" };
        constexpr SV kBecomesFields[] = { "id", "afterDays", "onRepeat", "chance" };
        constexpr SV kChanceFields[] = { "success", "fail" };
        constexpr SV kSkillXpFields[] = { "family", "points" };
        constexpr SV kItemFields[] = { "form", "count" };
        constexpr SV kRevealFields[] = { "text", "who" };
        constexpr SV kFamilies[] = { "Combat", "Stealth", "Arcane", "Dig", "Social" };
        constexpr SV kTags[] = { "undead", "falmer", "dwemer", "nightlife", "wilderness", "cave", "fire", "frost",
            "daedra", "divine" };
        constexpr SV kSharedGroups[] = { "skin", "body", "grime" };

        constexpr int kPackOverlayPriority = 3;
        constexpr std::size_t kMaxRevealLines = 200;  // PendingTalk::variant is a byte

        std::string Lower(SV s) {
            std::string out(s);
            std::ranges::transform(out, out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return out;
        }

        std::size_t Distance(SV a, SV b) {
            const auto x = Lower(a), y = Lower(b);
            std::vector<std::size_t> row(y.size() + 1);
            std::iota(row.begin(), row.end(), std::size_t{ 0 });
            for (std::size_t i = 1; i <= x.size(); ++i) {
                std::size_t diagonal = row[0];
                row[0] = i;
                for (std::size_t j = 1; j <= y.size(); ++j) {
                    const auto above = row[j];
                    row[j] = std::min({ above + 1, row[j - 1] + 1, diagonal + (x[i - 1] == y[j - 1] ? 0u : 1u) });
                    diagonal = above;
                }
            }
            return row[y.size()];
        }

        // " (did you mean X?)", or nothing when no name is close.
        std::string Hint(SV text, std::span<const SV> known) {
            const auto best = std::ranges::min_element(known, {}, [&](SV k) { return Distance(text, k); });
            if (best == known.end() || Distance(text, *best) > std::max<std::size_t>(2, text.size() / 3)) {
                return {};
            }
            return std::format(" (did you mean \"{}\"?)", *best);
        }

        std::string Join(std::span<const SV> names) {
            std::string out;
            for (const auto n : names) {
                out += (out.empty() ? "" : ", ") + std::string(n);
            }
            return out;
        }

        class Reader {
        public:
            Reader(const json& object, const WarnFn& warn, std::string where = {})
                : object_(object), warn_(warn), where_(std::move(where)) {}

            const json* Find(const char* key) const {
                if (!object_.is_object()) {
                    return nullptr;
                }
                const auto it = object_.find(key);
                return it == object_.end() || it->is_null() ? nullptr : &*it;
            }
            void Warn(const char* key, const std::string& text) const {
                warn_(std::format("{}{}: {}", where_, key, text));
            }
            float Number(const char* key, float fallback, float lo, float hi) const {
                const auto* v = Find(key);
                if (!v) {
                    return fallback;
                }
                if (!v->is_number()) {
                    Warn(key, "should be a number");
                    return fallback;
                }
                const float value = v->get<float>();
                const float clamped = std::clamp(value, lo, hi);
                if (clamped != value) {
                    Warn(key, std::format("{} is outside {} to {}, using {}", value, lo, hi, clamped));
                }
                return clamped;
            }
            int Whole(const char* key, int fallback, int lo, int hi) const {
                return static_cast<int>(std::lround(
                    Number(key, static_cast<float>(fallback), static_cast<float>(lo), static_cast<float>(hi))));
            }
            bool Flag(const char* key, bool fallback) const {
                const auto* v = Find(key);
                if (!v) {
                    return fallback;
                }
                if (!v->is_boolean()) {
                    Warn(key, "should be true or false");
                    return fallback;
                }
                return v->get<bool>();
            }
            std::string Text(const char* key, std::string fallback = {}) const {
                const auto* v = Find(key);
                if (!v) {
                    return fallback;
                }
                if (!v->is_string()) {
                    Warn(key, "should be text");
                    return fallback;
                }
                return v->get<std::string>();
            }
            std::vector<std::string> Strings(const char* key) const {
                std::vector<std::string> out;
                const auto* v = Find(key);
                if (!v) {
                    return out;
                }
                if (v->is_string()) {  // a list of one, without the brackets
                    out.push_back(v->get<std::string>());
                } else if (v->is_array()) {
                    for (const auto& s : *v) {
                        if (s.is_string() && !s.get_ref<const std::string&>().empty()) {
                            out.push_back(s.get<std::string>());
                        } else {
                            Warn(key, "every entry should be text");
                        }
                    }
                } else {
                    Warn(key, "should be a list");
                }
                return out;
            }
            std::vector<model::FormRef> Forms(const char* key) const {
                std::vector<model::FormRef> out;
                for (const auto& s : Strings(key)) {
                    if (model::FormRef ref; ParseFormRef(s, ref)) {
                        out.push_back(std::move(ref));
                    } else {
                        Warn(key, std::format("\"{}\" should look like \"Plugin.esp|0x800\"", s));
                    }
                }
                return out;
            }
            // The object or array under key; null (with a warning) when it is something else.
            const json* Object(const char* key) const { return Typed(key, true, "should be an object { }"); }
            const json* Array(const char* key) const { return Typed(key, false, "should be a list [ ]"); }

        private:
            const json* Typed(const char* key, bool object, const char* complaint) const {
                const auto* v = Find(key);
                if (v && !(object ? v->is_object() : v->is_array())) {
                    Warn(key, complaint);
                    return nullptr;
                }
                return v;
            }

            const json& object_;
            const WarnFn& warn_;
            std::string where_;
        };

        std::optional<mission::Family> ParseFamily(SV s) {
            const auto name = Lower(s);
            if (name == "combat") return mission::Family::Combat;
            if (name == "stealth") return mission::Family::Stealth;
            if (name == "arcane") return mission::Family::Arcane;
            if (name == "dig" || name == "excavation") return mission::Family::Dig;
            if (name == "social") return mission::Family::Social;
            return std::nullopt;
        }

        std::optional<mission::Family> ReadFamily(const Reader& r, const char* key) {
            const auto text = r.Text(key);
            if (text.empty()) {
                return std::nullopt;
            }
            const auto family = ParseFamily(text);
            if (!family) {
                r.Warn(key, std::format("no mission type \"{}\"{}. There are: {}", text, Hint(text, kFamilies),
                                Join(kFamilies)));
            }
            return family;
        }

        std::vector<Tag> ReadTags(const Reader& r, const char* key) {
            std::vector<Tag> out;
            for (const auto& s : r.Strings(key)) {
                if (const auto tag = TagFromString(s); tag != Tag::None) {
                    out.push_back(tag);
                } else {
                    r.Warn(key, std::format("no mission tag \"{}\"{}. There are: {}", s, Hint(s, kTags), Join(kTags)));
                }
            }
            return out;
        }

        std::int32_t ReadColor(const Reader& r, const char* key) {
            const auto* v = r.Find(key);
            if (!v) {
                return -1;
            }
            if (v->is_number_integer()) {
                return v->get<std::int32_t>();
            }
            if (v->is_string()) {
                const auto s = v->get<std::string>();
                if (s.empty()) {
                    return -1;
                }
                try {
                    std::size_t used = 0;
                    const auto rgb = std::stoul(s, &used, 0);
                    if (used == s.size() && rgb <= 0xFFFFFFu) {
                        return static_cast<std::int32_t>(rgb);
                    }
                } catch (...) {
                }
            }
            r.Warn(key, "should be a color like \"0x5A0A0A\"");
            return -1;
        }

        std::vector<MutId> ReadIds(const Reader& r, const char* key, const RowContext& ctx) {
            std::vector<MutId> out;
            for (const auto& s : r.Strings(key)) {
                if (const auto id = ctx.resolve ? ctx.resolve(s) : MutIdFromName(s); id != MutId::None) {
                    out.push_back(id);
                } else {
                    r.Warn(key, std::format("no mutation called \"{}\"", s));
                }
            }
            return out;
        }

        WhoFields ReadWhoFields(const json& object, const RowContext& ctx, const std::string& where) {
            const Reader r(object, ctx.warn, where);
            WhoFields w;
            w.race = r.Strings("race");
            w.keyword = r.Strings("keyword");
            if (const auto sex = Lower(r.Text("sex")); sex == "female") {
                w.sex = WhoSex::Female;
            } else if (sex == "male") {
                w.sex = WhoSex::Male;
            } else if (!sex.empty()) {
                r.Warn("sex", "should be \"female\" or \"male\"");
            }
            w.faction = r.Forms("faction");
            w.spell = r.Forms("spell");
            w.follower = r.Forms("follower");
            w.mutation = ReadIds(r, "mutation", ctx);
            return w;
        }

        Who ReadWho(const Reader& parent, const RowContext& ctx, const std::string& where) {
            Who who;
            const auto* object = parent.Object("who");
            if (!object) {
                return who;
            }
            WarnUnknownFields(*object, kWhoFields, where + "who", ctx.warn);
            who.is = ReadWhoFields(*object, ctx, where + "who.");
            if (const auto* no = Reader(*object, ctx.warn, where + "who.").Object("not")) {
                WarnUnknownFields(*no, std::span(kWhoFields).first(std::size(kWhoFields) - 1), where + "who.not", ctx.warn);
                who.isNot = ReadWhoFields(*no, ctx, where + "who.not.");
            }
            return who;
        }

        void ReadDesigns(const Reader& overlays, const char* area, const RowContext& ctx,
            std::vector<OverlayCandidate>& out) {
            const auto* list = overlays.Array(area);
            if (!list) {
                return;
            }
            const std::string where = std::format("overlays.{}.", area);
            for (const auto& row : *list) {
                if (!row.is_object()) {
                    overlays.Warn(area, "every design should be an object { }");
                    continue;
                }
                const Reader r(row, ctx.warn, where);
                WarnUnknownFields(row, kDesignFields, where.substr(0, where.size() - 1), ctx.warn);
                OverlayCandidate c;
                c.kind = r.Text("kind");
                c.name = r.Text("name");
                if (std::ranges::find(kDesignKinds, SV(c.kind)) == std::end(kDesignKinds)) {
                    r.Warn("kind", std::format("no kind \"{}\"{}. Use \"file\" or \"texture\"", c.kind,
                                       Hint(c.kind, kDesignKinds)));
                    continue;
                }
                if (c.name.empty()) {
                    r.Warn("name", "is missing");
                    continue;
                }
                if (c.kind == "file" || c.kind == "texture") {
                    std::ranges::replace(c.name, '\\', '/');
                    if (Lower(c.name).ends_with(".dds")) {
                        c.name.resize(c.name.size() - 4);
                    }
                }
                c.tint = ReadColor(r, "tint");
                c.alpha = r.Number("alpha", -1.0f, 0.0f, 1.0f);
                c.glow = ReadColor(r, "glow");
                c.glowStrength = r.Number("glowStrength", 1.0f, 0.0f, 100.0f);
                c.backup = r.Flag("backup", false);
                c.who = ReadWho(r, ctx, where);
                out.push_back(std::move(c));
            }
        }

        void ReadAllDesigns(const Reader& overlays, const RowContext& ctx, MutDef& def) {
            ReadDesigns(overlays, "face", ctx, def.faceCandidates);
            ReadDesigns(overlays, "body", ctx, def.bodyCandidates);
            ReadDesigns(overlays, "hands", ctx, def.handsCandidates);
            ReadDesigns(overlays, "feet", ctx, def.feetCandidates);
        }

        bool HasDesigns(const MutDef& def) {
            return !def.faceCandidates.empty() || !def.bodyCandidates.empty() || !def.handsCandidates.empty() ||
                   !def.feetCandidates.empty();
        }

        void ReadReveal(const Reader& r, const RowContext& ctx, std::vector<RevealLine>& out) {
            const auto* v = r.Find("reveal");
            if (!v) {
                return;
            }
            const auto lines = v->is_array() ? *v : json::array({ *v });
            for (const auto& line : lines) {
                RevealLine reveal;
                if (line.is_string()) {
                    reveal.text = line.get<std::string>();
                } else if (line.is_object()) {
                    WarnUnknownFields(line, kRevealFields, "reveal", ctx.warn);
                    const Reader lr(line, ctx.warn, "reveal.");
                    reveal.text = lr.Text("text");
                    reveal.who = ReadWho(lr, ctx, "reveal.");
                }
                if (reveal.text.empty()) {
                    r.Warn("reveal", "every line should be text, or { \"text\": ..., \"who\": ... }");
                } else if (out.size() < kMaxRevealLines) {
                    out.push_back(std::move(reveal));
                }
            }
        }

        void ReadFamilyBias(const Reader& r, const RowContext& ctx, MutDef& def) {
            const auto* bias = r.Object("familyBias");
            if (!bias) {
                return;
            }
            const Reader br(*bias, ctx.warn, "familyBias.");
            for (const auto& [name, _] : bias->items()) {
                if (const auto family = ParseFamily(name)) {
                    def.familyBias[*family] = br.Number(name.c_str(), 1.0f, 0.0f, 100.0f);
                } else {
                    r.Warn("familyBias", std::format("no mission type \"{}\"{}", name, Hint(name, kFamilies)));
                }
            }
        }

        // Odds that both a full row and an "extend" may set. What they leave out keeps its value.
        void ReadOdds(const Reader& r, const RowContext& ctx, MutDef& def) {
            // The shipped file is the player's to edit, so only packs are held to a range.
            const float maxWeight = ctx.pack.empty() ? 1000.0f : 10.0f;
            def.weight = r.Number("weight", def.weight, 0.0f, maxWeight);
            def.minTier = r.Whole("minTier", def.minTier, 1, 5);
            def.onSuccess = r.Flag("onSuccess", def.onSuccess);
            def.onFail = r.Flag("onFail", def.onFail);
            if (r.Find("tag")) {
                const auto tags = ReadTags(r, "tag");
                def.biasTag = tags.empty() ? Tag::None : tags.front();
            }
            def.biasMult = r.Number("tagBias", def.biasMult, 0.0f, 100.0f);
            def.failWeightMult = r.Number("failWeightMult", def.failWeightMult, 0.0f, 100.0f);
            ReadFamilyBias(r, ctx, def);
        }

        void ReadPower(const Reader& r, const RowContext& ctx, MutDef& def) {
            const auto* list = r.Array("power");
            if (!list) {
                return;
            }
            def.power.clear();
            for (const auto& row : *list) {
                if (!row.is_object()) {
                    r.Warn("power", "every rule should be an object { }");
                    continue;
                }
                WarnUnknownFields(row, kPowerFields, "power", ctx.warn);
                const Reader pr(row, ctx.warn, "power.");
                PowerRule rule;
                rule.family = ReadFamily(pr, "family");
                rule.tags = ReadTags(pr, "tags");
                // A rule whose only condition is misspelled would hit every mission.
                if ((pr.Find("family") && !rule.family) || (pr.Find("tags") && rule.tags.empty())) {
                    continue;
                }
                rule.mult = pr.Number("mult", 1.0f, 0.5f, 1.5f);
                rule.otherwise = pr.Number("otherwise", 1.0f, 0.5f, 1.5f);
                rule.fear = pr.Flag("fear", false);
                if (rule.fear && !rule.family && rule.tags.empty()) {
                    pr.Warn("fear", "needs a family or tags to be afraid of");
                    continue;
                }
                def.power.push_back(std::move(rule));
            }
        }

        void ReadStats(const Reader& r, const RowContext& ctx, MutDef& def) {
            const auto* object = r.Object("stats");
            if (!object) {
                return;
            }
            def.stats.clear();
            const Reader sr(*object, ctx.warn, "stats.");
            for (const auto& [name, _] : object->items()) {
                if (std::ranges::find(StatNames(), SV(name)) == StatNames().end()) {
                    r.Warn("stats", std::format("no stat \"{}\"{}", name, Hint(name, StatNames())));
                } else if (const float amount = sr.Number(name.c_str(), 0.0f, -500.0f, 500.0f); amount != 0.0f) {
                    def.stats.emplace_back(name, amount);
                }
            }
        }

        void ReadMorphs(const Reader& r, const RowContext& ctx, MutDef& def) {
            const auto* object = r.Object("morphs");
            if (!object) {
                return;
            }
            def.morphs.clear();
            const Reader mr(*object, ctx.warn, "morphs.");
            for (const auto& [name, _] : object->items()) {
                if (const float amount = mr.Number(name.c_str(), 0.0f, -3.0f, 3.0f); amount != 0.0f) {
                    def.morphs.emplace_back(name, amount);
                }
            }
        }

        void ReadItems(const Reader& r, const RowContext& ctx, MutDef& def) {
            const auto* list = r.Array("items");
            if (!list) {
                return;
            }
            for (const auto& row : *list) {
                if (!row.is_object()) {
                    r.Warn("items", "every item should be an object { }");
                    continue;
                }
                WarnUnknownFields(row, kItemFields, "items", ctx.warn);
                const Reader ir(row, ctx.warn, "items.");
                const auto forms = ir.Forms("form");
                if (forms.empty()) {
                    if (!ir.Find("form")) {
                        ir.Warn("form", "is missing");
                    }
                    continue;
                }
                def.items.push_back({ forms.front(), ir.Whole("count", 1, 1, 100) });
            }
        }

        void ReadBecomes(const Reader& r, const RowContext& ctx, MutDef& def) {
            const auto* object = r.Object("becomes");
            if (!object) {
                return;
            }
            WarnUnknownFields(*object, kBecomesFields, "becomes", ctx.warn);
            const Reader br(*object, ctx.warn, "becomes.");
            Becomes b;
            const auto ids = ReadIds(br, "id", ctx);
            b.afterDays = br.Find("afterDays") ? br.Number("afterDays", 1.0f, 0.25f, 1000.0f) : 0.0f;
            b.onRepeat = br.Flag("onRepeat", false);
            b.chance = br.Number("chance", 1.0f, 0.0f, 1.0f);
            if (ids.empty()) {
                if (!br.Find("id")) {
                    br.Warn("id", "is missing");
                }
                return;
            }
            b.id = ids.front();
            if (b.id == def.id) {
                br.Warn("id", "is this same mutation");
                return;
            }
            if (b.afterDays <= 0.0f && !b.onRepeat) {
                r.Warn("becomes", "needs \"afterDays\" or \"onRepeat\"");
                return;
            }
            def.becomes = b;
        }

        std::vector<std::string> ReadGroups(const Reader& r, const RowContext& ctx) {
            auto groups = r.Strings("exclusive");
            for (auto& g : groups) {
                if (!ctx.pack.empty() && std::ranges::find(kSharedGroups, SV(g)) == std::end(kSharedGroups)) {
                    g = ctx.pack + ":" + g;
                }
            }
            return groups;
        }

        void InheritEffects(const MutDef& from, MutDef& to) {
            to.power = from.power;
            to.abilities = from.abilities;
            to.stats = from.stats;
            to.skillXp = from.skillXp;
            to.morphs = from.morphs;
            to.opacity = from.opacity;
            to.exclusive = from.exclusive;
            to.conflicts = from.conflicts;
        }
    }

    std::span<const std::string_view> MutationFields() { return kMutationFields; }
    std::span<const std::string_view> ExtendFields() { return kExtendFields; }

    const std::vector<std::string_view>& StatNames() {
        static const std::vector<std::string_view> names = { "Health", "Magicka", "Stamina", "CarryWeight", "SpeedMult",
            "ResistFire", "ResistFrost", "ResistShock", "ResistMagic", "ResistPoison", "ResistDisease", "OneHanded",
            "TwoHanded", "Archery", "Block", "Smithing", "HeavyArmor", "LightArmor", "Pickpocket", "Lockpicking", "Sneak",
            "Alchemy", "Speech", "Alteration", "Conjuration", "Destruction", "Illusion", "Restoration", "Enchanting" };
        return names;
    }

    bool ParseFormRef(std::string_view text, model::FormRef& out) {
        const auto bar = text.find('|');
        if (bar == std::string_view::npos || bar == 0 || bar + 1 == text.size()) {
            return false;
        }
        const std::string plugin(text.substr(0, bar));
        const auto lower = Lower(plugin);
        if (!lower.ends_with(".esp") && !lower.ends_with(".esm") && !lower.ends_with(".esl")) {
            return false;
        }
        const std::string id(text.substr(bar + 1));
        try {
            std::size_t used = 0;
            // xEdit and the CK show ids in hex without the 0x.
            const auto value = std::stoul(id, &used, 16);
            const auto local = value & (value >> 24 == 0xFEu ? 0xFFFu : 0xFFFFFFu);
            if (used != id.size() || id.front() == '-' || local == 0) {
                return false;
            }
            out.plugin = plugin;
            out.localId = static_cast<std::uint32_t>(local);
            return true;
        } catch (...) {
            return false;
        }
    }

    void WarnUnknownFields(const nlohmann::json& object, std::span<const std::string_view> known, std::string_view where,
        const WarnFn& warn) {
        if (!object.is_object()) {
            return;
        }
        for (const auto& [name, _] : object.items()) {
            if (name.starts_with("$") || std::ranges::find(known, SV(name)) != known.end()) {
                continue;  // "$schema" is for editors
            }
            warn(std::format("{}{}unknown field \"{}\"{}", where, where.empty() ? "" : ": ", name, Hint(name, known)));
        }
    }

    std::vector<std::string> ReadStrings(const nlohmann::json& object, const char* key, const WarnFn& warn) {
        return Reader(object, warn).Strings(key);
    }

    MutDef ParseMutRow(const nlohmann::json& row, MutId id, std::string_view name, const RowContext& ctx) {
        const Reader r(row, ctx.warn);
        const bool pack = !ctx.pack.empty();
        MutDef def;
        def.id = id;
        def.pack = ctx.pack;
        if (ctx.fallback) {
            InheritEffects(*ctx.fallback, def);
        }
        ReadOdds(r, ctx, def);
        def.showInConfig = r.Flag("config", true);
        def.label = r.Text("label", std::string(name));
        def.group = r.Text("group");
        def.cryptic = r.Text("cryptic", "Something's different.");
        def.talk = r.Flag("talk", true);
        ReadReveal(r, ctx, def.reveal);
        if (const auto family = ReadFamily(r, "skillFamily")) {
            def.hasSkillFamily = true;
            def.skillFamily = *family;
        }
        if (const auto* chance = r.Object("chance")) {
            WarnUnknownFields(*chance, kChanceFields, "chance", ctx.warn);
            const Reader cr(*chance, ctx.warn, "chance.");
            def.ownRoll = true;
            def.chanceSuccess = cr.Number("success", 0.0f, 0.0f, 1.0f);
            def.chanceFail = cr.Number("fail", 0.0f, 0.0f, 1.0f);
        }
        def.who = ReadWho(r, ctx, "");
        def.requiresPlugins = r.Strings("requires");

        if (const auto* overlays = r.Object("overlays")) {
            WarnUnknownFields(*overlays, kOverlayFields, "overlays", ctx.warn);
            const Reader ov(*overlays, ctx.warn, "overlays.");
            def.overlayPriority = ov.Whole("priority", pack ? kPackOverlayPriority : 99, 0, pack ? 98 : 99);
            def.overlayTint = ReadColor(ov, "tint");
            def.overlayAlpha = ov.Number("alpha", 1.0f, 0.0f, 1.0f);
            ReadAllDesigns(ov, ctx, def);
            if (pack && !HasDesigns(def)) {
                def.overlayPriority = 99;
            }
        }
        def.hairTint = ReadColor(r, "hairTint");
        if (def.hairTint >= 0 && std::ranges::find(kShippedHairTints, def.hairTint) == std::end(kShippedHairTints)) {
            r.Warn("hairTint", "only the built-in colors work here. Use \"hairColorForm\" for your own");
            def.hairTint = -1;
        }
        if (const auto forms = r.Forms("hairColorForm"); !forms.empty()) {
            def.hairColorForm = forms.front();
        }
        def.eyesKeyword = Lower(r.Text("eyes"));
        def.hairPlugins = r.Strings("hairPlugins");
        def.hairVanillaFallback = r.Text("hairFallback", "vanilla") != "none";

        ReadPower(r, ctx, def);
        if (r.Find("abilities")) {
            def.abilities = r.Forms("abilities");
        }
        ReadStats(r, ctx, def);
        ReadItems(r, ctx, def);
        if (const auto* xp = r.Object("skillXp")) {
            WarnUnknownFields(*xp, kSkillXpFields, "skillXp", ctx.warn);
            const Reader xr(*xp, ctx.warn, "skillXp.");
            if (const auto family = ReadFamily(xr, "family")) {
                def.skillXp = SkillXpGrant{ *family, xr.Whole("points", 1, 1, 5) };
            } else if (!xr.Find("family")) {
                xr.Warn("family", "is missing");
            }
        }
        ReadMorphs(r, ctx, def);
        def.opacity = r.Number("opacity", def.opacity, 0.2f, 1.0f);

        if (r.Find("exclusive")) {
            def.exclusive = ReadGroups(r, ctx);
        }
        if (r.Find("conflicts")) {
            def.conflicts = ReadIds(r, "conflicts", ctx);
        }
        def.replaces = ReadIds(r, "replaces", ctx);
        def.lastsDays = r.Find("lastsDays") ? r.Number("lastsDays", 1.0f, 0.05f, 1000.0f) : 0.0f;
        def.endsOnEffect = r.Forms("endsOnEffect");
        ReadBecomes(r, ctx, def);
        return def;
    }

    void ParseExtendRow(const nlohmann::json& row, const RowContext& ctx, MutDef& target) {
        WarnUnknownFields(row, kExtendFields, "", ctx.warn);
        const Reader r(row, ctx.warn);
        ReadOdds(r, ctx, target);
        ReadReveal(r, ctx, target.reveal);
        if (const auto* overlays = r.Object("overlays")) {
            WarnUnknownFields(*overlays, std::span(kOverlayFields).subspan(3), "overlays", ctx.warn);
            ReadAllDesigns(Reader(*overlays, ctx.warn, "overlays."), ctx, target);
            if (HasDesigns(target) && target.overlayPriority >= 99) {
                target.overlayPriority = kPackOverlayPriority;
            }
        }
    }
}
