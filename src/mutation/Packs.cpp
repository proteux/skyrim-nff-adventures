#include "mutation/Packs.h"

#include "mutation/CatalogRow.h"

#include <algorithm>
#include <cctype>
#include <format>
#include <fstream>
#include <mutex>
#include <set>
#include <sstream>

namespace nffa::mutation {
    namespace {
        using nlohmann::json;

        constexpr std::string_view kPackFields[] = { "schema", "id", "name", "author", "version", "requires", "uses",
            "mutations", "extend" };
        constexpr std::string_view kUsesFields[] = { "plugin", "dll", "texture", "label", "note" };
        // Always there, so not worth a row.
        constexpr std::string_view kBasePlugins[] = { "skyrim.esm", "update.esm", "dawnguard.esm", "hearthfires.esm",
            "dragonborn.esm", "nffadventures.esp" };

        std::mutex g_mx;
        std::vector<PackInfo> g_packs;

        std::string Lower(std::string s) {
            std::ranges::transform(s, s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return s;
        }

        template <class... A, class T>
        bool Ask(const std::function<bool(A...)>& question, const T& about) {
            return !question || question(about);
        }

        struct Pack {
            PackInfo info;
            json root;
            std::set<std::string> ids;  // bare ids of its rows
            std::vector<std::string> required;
            std::vector<MutDef> defs;
            std::vector<MutDef> off;
        };

        PackDependency& Depend(PackInfo& info, PackDependency::Kind kind, const std::string& name) {
            const auto key = Lower(name);
            for (auto& d : info.dependencies) {
                if (d.kind == kind && Lower(d.name) == key) {
                    return d;
                }
            }
            auto& d = info.dependencies.emplace_back();
            d.kind = kind;
            d.name = name;
            return d;
        }

        bool Present(const PackDependency& d, const PackEnv& env) {
            switch (d.kind) {
            case PackDependency::Kind::Dll: return Ask(env.dllLoaded, d.name);
            case PackDependency::Kind::Texture: return Ask(env.textureExists, d.name);
            default: return Ask(env.pluginLoaded, d.name);
            }
        }

        // Every form the row points at, with the field it is in.
        std::vector<std::pair<const char*, model::FormRef>> FormsOf(const MutDef& def) {
            std::vector<std::pair<const char*, model::FormRef>> out;
            const auto add = [&](const char* field, const std::vector<model::FormRef>& list) {
                for (const auto& f : list) {
                    out.emplace_back(field, f);
                }
            };
            const auto addWho = [&](const Who& who) {
                for (const auto* w : { &who.is, &who.isNot }) {
                    add("who.faction", w->faction);
                    add("who.spell", w->spell);
                    add("who.follower", w->follower);
                }
            };
            add("abilities", def.abilities);
            add("endsOnEffect", def.endsOnEffect);
            for (const auto& item : def.items) {
                out.emplace_back("items", item.form);
            }
            if (!def.hairColorForm.empty()) {
                out.emplace_back("hairColorForm", def.hairColorForm);
            }
            addWho(def.who);
            for (const auto& line : def.reveal) {
                addWho(line.who);
            }
            for (const auto* designs : { &def.faceCandidates, &def.bodyCandidates, &def.handsCandidates, &def.feetCandidates }) {
                for (const auto& c : *designs) {
                    addWho(c.who);
                }
            }
            return out;
        }

        RowContext ContextFor(Pack& pack, const std::string& row) {
            return RowContext{
                .pack = pack.info.id,
                .resolve =
                    [&pack](std::string_view text) {
                        const std::string s(text);
                        if (pack.ids.contains(s)) {
                            return RegisterMutName(pack.info.id + ":" + s);
                        }
                        return MutIdFromSave(s);  // a built-in, or "otherpack:Name" whether or not it's installed
                    },
                .warn = [&pack, row](const std::string& text) { pack.info.warnings.push_back(row + ": " + text); },
            };
        }

        std::string Text(const json& root, const char* key) {
            const auto it = root.find(key);
            return it != root.end() && it->is_string() ? it->get<std::string>() : std::string{};
        }

        void ReadUses(Pack& pack, const WarnFn& warn) {
            const auto it = pack.root.find("uses");
            if (it == pack.root.end()) {
                return;
            }
            const auto list = it->is_array() ? *it : json::array({ *it });
            for (const auto& row : list) {
                if (!row.is_object()) {
                    warn("uses: every entry should be an object { }");
                    continue;
                }
                WarnUnknownFields(row, kUsesFields, "uses", warn);
                using Kind = PackDependency::Kind;
                bool any = false;
                for (const auto& [key, kind] : { std::pair{ "plugin", Kind::Plugin }, std::pair{ "dll", Kind::Dll },
                         std::pair{ "texture", Kind::Texture } }) {
                    const auto name = Text(row, key);
                    if (name.empty()) {
                        continue;
                    }
                    any = true;
                    auto& d = Depend(pack.info, kind, name);
                    d.label = Text(row, "label");
                    d.note = Text(row, "note");
                }
                if (!any) {
                    warn("uses: every entry needs a \"plugin\", \"dll\" or \"texture\"");
                }
            }
        }

        // Reads the header. Rows come later: ids of every pack must be known first.
        Pack OpenPack(const PackFile& file, const std::set<std::string>& taken) {
            Pack pack;
            auto& info = pack.info;
            info.file = file.name;
            info.name = file.name;
            try {
                pack.root = json::parse(file.text, nullptr, true, true);
            } catch (const json::parse_error& e) {
                // "[json.exception...] parse error at line 3, column 5: ..."
                const std::string what = e.what();
                const auto at = what.find("parse error");
                info.error = "Not valid JSON: " + (at == std::string::npos ? what : what.substr(at));
                return pack;
            }
            const auto warn = [&info](const std::string& text) { info.warnings.push_back(text); };
            const auto& root = pack.root;
            if (!root.is_object()) {
                info.error = "The file should be one object { }";
                return pack;
            }
            info.id = Text(root, "id");
            info.author = Text(root, "author");
            info.version = Text(root, "version");
            if (const auto name = Text(root, "name"); !name.empty()) {
                info.name = name;
            }
            if (!IsPackMutName(info.id + ":x")) {
                info.error = "\"id\" is missing or has something other than letters, digits and underscores";
                return pack;
            }
            if (taken.contains(Lower(info.id))) {
                info.error = std::format("Another pack already uses the id \"{}\"", info.id);
                return pack;
            }
            const auto schema = root.find("schema");
            if (schema == root.end() || !schema->is_number_integer()) {
                warn("\"schema\": 1 is missing");
            } else if (schema->get<int>() != 1) {
                info.error = std::format("Made for a newer NFF Adventures (schema {})", schema->get<int>());
                return pack;
            }
            WarnUnknownFields(root, kPackFields, "", warn);
            pack.required = ReadStrings(root, "requires", warn);
            for (const auto& plugin : pack.required) {
                Depend(info, PackDependency::Kind::Plugin, plugin).required = true;
            }
            ReadUses(pack, warn);
            for (const char* key : { "mutations", "extend" }) {
                if (const auto it = root.find(key); it != root.end() && !it->is_array()) {
                    warn(std::format("{}: should be a list [ ]", key));
                }
            }
            if (const auto rows = root.find("mutations"); rows != root.end() && rows->is_array()) {
                for (const auto& row : *rows) {
                    if (row.is_object()) {
                        pack.ids.insert(Text(row, "id"));
                    }
                }
            }
            return pack;
        }

        void ReadRows(Pack& pack, const PackEnv& env) {
            const auto rows = pack.root.find("mutations");
            if (rows == pack.root.end() || !rows->is_array()) {
                return;
            }
            auto& info = pack.info;
            std::set<std::string> seen;
            int number = 0;
            for (const auto& row : *rows) {
                ++number;
                const auto name = row.is_object() ? Text(row, "id") : std::string{};
                const auto id = RegisterMutName(info.id + ":" + name);
                if (id == MutId::None) {
                    info.warnings.push_back(std::format(
                        "mutation {}: \"id\" is missing or has something other than letters, digits and underscores", number));
                    continue;
                }
                if (!seen.insert(name).second) {
                    info.warnings.push_back(std::format("{}: is in the file twice, only the first counts", name));
                    continue;
                }
                const auto ctx = ContextFor(pack, name);
                try {
                    WarnUnknownFields(row, MutationFields(), "", ctx.warn);
                    auto def = ParseMutRow(row, id, name, ctx);
                    if (def.group.empty()) {
                        def.group = info.name;
                    }
                    if (def.talk && def.reveal.empty()) {
                        ctx.warn("reveal: has no lines, so a stock one is used. Add some, or set \"talk\": false");
                    }
                    if (def.becomes) {
                        const std::string target = MutIdName(def.becomes->id);
                        const auto prefix = info.id + ":";
                        if (!target.starts_with(prefix) || !pack.ids.contains(target.substr(prefix.size()))) {
                            ctx.warn(std::format("becomes: \"{}\" is not a mutation of this pack", target));
                            def.becomes.reset();
                        }
                    }
                    bool missing = std::ranges::any_of(pack.required, [&](const auto& p) { return !Ask(env.pluginLoaded, p); });
                    for (const auto& plugin : def.requiresPlugins) {
                        auto& d = Depend(info, PackDependency::Kind::Plugin, plugin);
                        d.required = true;
                        d.neededBy.push_back(def.label);
                        missing |= !Ask(env.pluginLoaded, plugin);
                    }
                    for (const auto& [field, form] : FormsOf(def)) {
                        if (std::ranges::find(kBasePlugins, Lower(form.plugin)) == std::end(kBasePlugins)) {
                            Depend(info, PackDependency::Kind::Plugin, form.plugin);
                        }
                        if (Ask(env.pluginLoaded, form.plugin) && !Ask(env.formExists, form)) {
                            ctx.warn(std::format("{}: {} has no record 0x{:X}", field, form.plugin, form.localId));
                        }
                    }
                    if (!def.hairColorForm.empty() && env.hairColor) {
                        def.hairTint = env.hairColor(def.hairColorForm);
                        if (def.hairTint < 0 && Ask(env.pluginLoaded, def.hairColorForm.plugin)) {
                            ctx.warn("hairColorForm: is not a hair color");
                        }
                    }
                    (missing ? pack.off : pack.defs).push_back(std::move(def));
                } catch (const std::exception& e) {
                    ctx.warn(std::format("skipped: {}", e.what()));
                }
            }
        }

        void Extend(Pack& pack, std::vector<MutDef>& builtins, const PackEnv& env) {
            const auto rows = pack.root.find("extend");
            if (rows == pack.root.end() || !rows->is_array() ||
                std::ranges::any_of(pack.required, [&](const auto& p) { return !Ask(env.pluginLoaded, p); })) {
                return;
            }
            for (const auto& row : *rows) {
                const auto name = row.is_object() ? Text(row, "id") : std::string{};
                const auto ctx = ContextFor(pack, "extend " + (name.empty() ? "?" : name));
                const auto target = std::ranges::find(builtins, MutIdFromName(name), &MutDef::id);
                if (target == builtins.end()) {
                    ctx.warn("is not a built-in mutation");
                    continue;
                }
                // Work on a copy: a row that throws halfway leaves the built-in as it was.
                auto changed = *target;
                try {
                    ParseExtendRow(row, ctx, changed);
                    *target = std::move(changed);
                } catch (const std::exception& e) {
                    ctx.warn(std::format("skipped: {}", e.what()));
                }
            }
        }

        const char* KindName(PackDependency::Kind kind) {
            switch (kind) {
            case PackDependency::Kind::Dll: return "dll";
            case PackDependency::Kind::Texture: return "texture";
            default: return "plugin";
            }
        }
    }

    std::span<const std::string_view> PackFields() { return kPackFields; }

    void LoadPacks(const std::vector<PackFile>& files, const PackEnv& env) {
        std::vector<Pack> packs;
        packs.reserve(files.size());  // contexts keep references
        std::set<std::string> taken;
        for (const auto& file : files) {
            auto& pack = packs.emplace_back(OpenPack(file, taken));
            if (pack.info.error.empty()) {
                taken.insert(Lower(pack.info.id));
            }
        }

        auto catalog = BuiltinMutations();
        for (auto& pack : packs) {
            if (pack.info.error.empty()) {
                ReadRows(pack, env);
            }
        }
        for (auto& pack : packs) {
            if (pack.info.error.empty()) {
                Extend(pack, catalog, env);
            }
        }

        std::vector<PackInfo> infos;
        for (auto& pack : packs) {
            pack.info.mutations = static_cast<int>(pack.defs.size());
            for (const auto& def : pack.off) {
                pack.info.offMutations.push_back(def.label);
            }
            for (auto& d : pack.info.dependencies) {
                d.ok = Present(d, env);
            }
            std::ranges::move(pack.defs, std::back_inserter(catalog));
            infos.push_back(std::move(pack.info));
        }
        PublishMutationCatalog(std::move(catalog));
        std::lock_guard lock(g_mx);
        g_packs = std::move(infos);
    }

    std::vector<PackFile> ReadPackFolder(const std::filesystem::path& folder) {
        std::vector<std::pair<std::string, std::filesystem::path>> found;
        std::error_code ec;
        for (std::filesystem::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
            std::error_code fileEc;
            const auto u8 = it->path().filename().u8string();
            const std::string name(u8.begin(), u8.end());
            // The schema for editors sits in the same folder.
            if (it->is_regular_file(fileEc) && Lower(name).ends_with(".json") && !Lower(name).ends_with(".schema.json")) {
                found.emplace_back(name, it->path());
            }
        }
        std::ranges::sort(found, {}, [](const auto& f) { return Lower(f.first); });
        std::vector<PackFile> files;
        for (const auto& [name, path] : found) {
            std::ifstream in(path, std::ios::binary);
            std::ostringstream text;
            text << in.rdbuf();
            files.push_back({ name, text.str() });
        }
        return files;
    }

    std::vector<PackInfo> LoadedPacks() {
        std::lock_guard lock(g_mx);
        return g_packs;
    }

    json AddonsJson() {
        auto out = json::array();
        for (const auto& p : LoadedPacks()) {
            auto rows = json::array();
            bool attention = !p.error.empty();
            for (const auto& d : p.dependencies) {
                std::string note = d.note;
                if (!d.ok && d.required) {
                    attention = true;
                    std::string off;
                    for (const auto& label : d.neededBy) {
                        off += (off.empty() ? "" : ", ") + label;
                    }
                    const auto effect = off.empty() ? std::string("Everything in this add-on is off without it") :
                                                      "Off without it: " + off;
                    note = note.empty() ? effect : note + ". " + effect;
                }
                rows.push_back({ { "id", d.name }, { "kind", KindName(d.kind) }, { "label", d.label.empty() ? d.name : d.label },
                    { "ok", d.ok }, { "role", d.required ? "required" : "optional" }, { "note", note } });
            }
            out.push_back({ { "file", p.file }, { "id", p.id }, { "name", p.name }, { "author", p.author },
                { "version", p.version }, { "error", p.error }, { "warnings", p.warnings }, { "mutations", p.mutations },
                { "off", p.offMutations }, { "attention", attention }, { "rows", std::move(rows) } });
        }
        return out;
    }
}
