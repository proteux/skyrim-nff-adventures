#include "mutation/OverlayApply.h"

#include "mutation/Facts.h"

#include "Debug.h"
#include "model/FormRef.h"
#include "mutation/OverlayCatalog.h"
#include "mutation/SKEEOverlay.h"
#include "portrait/Settings.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>

namespace nffa::mutation {
    namespace {
        skee::IOverrideInterface* g_override = nullptr;
        skee::IOverrideInterfaceV1* g_override_v1 = nullptr;

        // Default false — never touch SKEE appearance until post-load grace finishes.
        std::atomic<bool> g_writesAllowed{ false };
        // Wall-clock grace: TickEngine used to only fire on UpdateGameTime (0.25h), so a
        // 180-"tick" counter never expired in normal play and scars never painted.
        using Clock = std::chrono::steady_clock;
        std::atomic<std::int64_t> g_graceUntilNs{ 0 };
        constexpr auto kAppearanceGrace = std::chrono::seconds(3);

        AppearanceApplyFn g_appearanceHook = nullptr;

        std::atomic<bool> g_archivesMounted{ false };

        std::mutex g_deferMx;
        std::unordered_set<std::uint32_t> g_deferred;

        bool ExistsForward(std::string_view forwardRel) { return OverlayTextureExists(forwardRel); }

        void SetLook(OverlayAssignment& a, bool female) {
            const auto look = OverlayLookFor(a.mutId, a.area, female, a.path, ExistsForward);
            a.tint = look.tint;
            a.alpha = look.alpha;
            a.glow = look.glow;
            a.glowStrength = look.glowStrength;
        }

        bool IsFemaleActor(RE::Actor* actor) {
            if (!actor) {
                return true;
            }
            auto* base = actor->GetActorBase();
            return base && base->GetSex() == RE::SEX::kFemale;
        }

        // Call pure-Papyrus nffa_OverlayUtil (not NFFAdventures — native-bound script made
        // DispatchStaticCall reject args as "incompatible", so scars never painted).
        // Pack as TESObjectREFR* — Actor* is not MakeFunctionArguments-convertible; util casts back.
        bool CallOverlayUtil(const char* fn, RE::Actor* actor, bool female, const char* node, const char* path,
            std::int32_t tint, float alpha = 1.0f, RE::Actor* other = nullptr, std::int32_t glow = -1,
            float glowStrength = 1.0f) {
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            if (!vm || !actor) {
                return false;
            }
            // Pass cast temporaries (rvalues). Named TESObjectREFR*& locals fail MakeFunctionArguments.
            RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback;
            bool ok = false;
            if (std::strcmp(fn, "WriteOverlay") == 0) {
                auto* args = RE::MakeFunctionArguments(static_cast<RE::TESObjectREFR*>(actor), bool{ female },
                    RE::BSFixedString(node ? node : ""), RE::BSFixedString(path ? path : ""), std::int32_t{ tint },
                    float{ alpha }, std::int32_t{ glow }, float{ glowStrength });
                ok = vm->DispatchStaticCall("nffa_OverlayUtil", "WriteOverlay", args, callback);
            } else if (std::strcmp(fn, "ClearOverlay") == 0) {
                auto* args = RE::MakeFunctionArguments(static_cast<RE::TESObjectREFR*>(actor), bool{ female },
                    RE::BSFixedString(node ? node : ""));
                ok = vm->DispatchStaticCall("nffa_OverlayUtil", "ClearOverlay", args, callback);
            } else if (std::strcmp(fn, "EnsureOverlays") == 0) {
                auto* args = RE::MakeFunctionArguments(static_cast<RE::TESObjectREFR*>(actor));
                ok = vm->DispatchStaticCall("nffa_OverlayUtil", "EnsureOverlays", args, callback);
            } else if (std::strcmp(fn, "CopyOverlaysFrom") == 0) {
                if (!other) {
                    return false;
                }
                auto* args = RE::MakeFunctionArguments(static_cast<RE::TESObjectREFR*>(actor),
                    static_cast<RE::TESObjectREFR*>(other), bool{ female });
                ok = vm->DispatchStaticCall("nffa_OverlayUtil", "CopyOverlaysFrom", args, callback);
            }
            if (!ok) {
                logger::warn("Overlay: DispatchStaticCall nffa_OverlayUtil.{} failed", fn);
            }
            return ok;
        }

        bool SlotTakenByUs(OverlayArea area, std::uint8_t slot, const FollowerState& state) {
            return std::any_of(state.overlays.begin(), state.overlays.end(),
                [&](const OverlayAssignment& a) { return a.area == area && a.slot == slot; });
        }

        class CaptureStringVisitor : public skee::IOverrideInterface::GetVariant {
        public:
            std::string value;
            void Int(const skee::skee_i32) override {}
            void Float(const float) override {}
            void String(const char* s) override { value = s ? s : ""; }
            void Bool(const bool) override {}
            void TextureSet(const skee::BGSTextureSet*) override {}
        };

        bool IsDefaultOrEmptyOverlayTex(std::string_view path) {
            if (path.empty()) {
                return true;
            }
            std::string lower;
            lower.reserve(path.size());
            for (unsigned char c : path) {
                const char n = c == '/' ? '\\' : static_cast<char>(std::tolower(c));
                lower.push_back(n);
            }
            return lower == "default.dds" || lower.ends_with("\\default.dds") ||
                   lower.find("overlays\\default.dds") != std::string::npos;
        }

        bool IsOverlayGeomName(std::string_view name) {
            return name.find("[ovl") != std::string_view::npos || name.find("[sovl") != std::string_view::npos ||
                   name.find("[Ovl") != std::string_view::npos;
        }

        bool GeomHoldsNonDefaultDiffuse(RE::BSGeometry* geom) {
            auto* shader = geom ? geom->GetGeometryRuntimeData().shaderProperty.get() : nullptr;
            auto* material = shader ? static_cast<RE::BSLightingShaderMaterialBase*>(shader->material) : nullptr;
            if (!material || !material->textureSet) {
                return false;
            }
            const char* path = material->textureSet->GetTexturePath(RE::BSTextureSet::Texture::kDiffuse);
            return path && path[0] && !IsDefaultOrEmptyOverlayTex(path);
        }

        // RaceMenu app-culls empty overlay slots at 3D build; textures written later stay hidden
        // until shown (same lesson as Magic Tattoos UI WatchOverlaysFor).
        int ShowDrawnOverlays(RE::Actor* actor) {
            auto* root = actor ? actor->Get3D(false) : nullptr;
            if (!root) {
                return 0;
            }
            int shown = 0;
            RE::BSVisit::TraverseScenegraphGeometries(root, [&](RE::BSGeometry* geom) {
                if (geom && geom->GetAppCulled() && IsOverlayGeomName(geom->name.c_str()) &&
                    GeomHoldsNonDefaultDiffuse(geom)) {
                    geom->SetAppCulled(false);
                    ++shown;
                }
                return RE::BSVisit::BSVisitControl::kContinue;
            });
            return shown;
        }

        // True when another mod (MTF, etc.) already has a real texture on this node.
        // Cleared slots keep default.dds in the store — those count as free.
        bool SlotHasForeignTexture(RE::Actor* actor, bool female, OverlayArea area, std::uint8_t slot) {
            if (!g_override || !actor) {
                return false;
            }
            const auto node = OverlayNodeName(area, slot);
            if (!g_override->HasNodeOverride(actor, female, node.c_str(), skee::OverrideParam::kParam_ShaderTexture,
                    0)) {
                return false;
            }
            CaptureStringVisitor cap;
            if (!g_override->GetNodeOverride(actor, female, node.c_str(), skee::OverrideParam::kParam_ShaderTexture, 0,
                    cap)) {
                return false;
            }
            return !IsDefaultOrEmptyOverlayTex(cap.value);
        }

        // Lowest free slot first so washes sit under scars / MTF (higher ovlN on top).
        // Skips slots we already use and slots with a non-default foreign texture.
        std::int16_t FindFreeSlot(OverlayArea area, const FollowerState& state, RE::Actor* actor, bool female) {
            const std::uint8_t maxSlots = OverlaySlotCount(area);
            for (std::uint8_t s = 0; s < maxSlots; ++s) {
                if (SlotTakenByUs(area, s, state)) {
                    continue;
                }
                if (SlotHasForeignTexture(actor, female, area, s)) {
                    continue;
                }
                return static_cast<std::int16_t>(s);
            }
            return -1;
        }

        void WriteOne(RE::Actor* actor, bool female, const OverlayAssignment& a) {
            if (!actor || a.path.empty()) {
                return;
            }
            const auto node = OverlayNodeName(a.area, a.slot);
            logger::info("Overlay: write {} {} slot {} → {}", MutIdName(a.mutId), OverlayAreaName(a.area),
                static_cast<int>(a.slot), a.path);
            CallOverlayUtil("WriteOverlay", actor, female, node.c_str(), a.path.c_str(), a.tint, a.alpha, nullptr, a.glow,
                a.glowStrength);
        }

        void ClearOneCpp(RE::Actor* actor, bool female, const OverlayAssignment& a) {
            if (!g_override || !actor) {
                return;
            }
            const auto node = OverlayNodeName(a.area, a.slot);
            // Match Papyrus ClearOverlay: default.dds + zero alpha/gloss/specular, then apply.
            skee::StringVariant tex("actors\\character\\overlays\\default.dds");
            skee::FloatVariant zero(0.0f);
            constexpr skee::skee_u8 kNoIndex = skee::OverrideParam::kIndexMax;
            g_override->AddNodeOverride(actor, female, node.c_str(), skee::OverrideParam::kParam_ShaderTexture, 0,
                tex);
            g_override->AddNodeOverride(actor, female, node.c_str(), skee::OverrideParam::kParam_ShaderAlpha, kNoIndex,
                zero);
            g_override->AddNodeOverride(actor, female, node.c_str(), skee::OverrideParam::kParam_ShaderGlossiness,
                kNoIndex, zero);
            g_override->AddNodeOverride(actor, female, node.c_str(),
                skee::OverrideParam::kParam_ShaderSpecularStrength, kNoIndex, zero);
            if (auto* root = actor->Get3D()) {
                g_override->ApplyNodeOverrides(actor, reinterpret_cast<skee::NiAVObject*>(root), true);
            }
        }

        void ClearOne(RE::Actor* actor, bool female, const OverlayAssignment& a) {
            if (!actor) {
                return;
            }
            const auto node = OverlayNodeName(a.area, a.slot);
            ClearOneCpp(actor, female, a);
            CallOverlayUtil("ClearOverlay", actor, female, node.c_str(), nullptr, -1);
        }

        void RebuildAssignments(RE::Actor* actor, FollowerState& state, bool female, bool write) {
            std::vector<MutId> wanted;
            for (auto m : state.muts) {
                if (IsOverlayMut(m)) {
                    wanted.push_back(m);
                }
            }
            std::stable_sort(wanted.begin(), wanted.end(),
                [](MutId a, MutId b) { return OverlayPriority(a) < OverlayPriority(b); });

            std::vector<OverlayAssignment> kept;
            for (const auto& old : state.overlays) {
                const bool stillHas = std::find(wanted.begin(), wanted.end(), old.mutId) != wanted.end();
                const auto candidates = stillHas
                    ? ListOverlayPaths(old.mutId, old.area, female, ExistsForward)
                    : std::vector<std::string>{};
                const bool pathOk = !old.path.empty() && OverlayTextureExists(old.path) &&
                    std::any_of(candidates.begin(), candidates.end(),
                        [&](const std::string& p) { return p == old.path; });
                // Priority-0 washes rebase every apply so they claim the lowest free
                // slot (under scars / MTF) instead of sticking on an old high ovlN.
                const bool rebaseLow = stillHas && pathOk && OverlayPriority(old.mutId) == 0;
                if (stillHas && pathOk && !rebaseLow) {
                    OverlayAssignment refreshed = old;
                    // Pick up catalog color edits (e.g. cranking a wash) without dropping the slot.
                    SetLook(refreshed, female);
                    kept.push_back(std::move(refreshed));
                } else if (write && actor) {
                    ClearOne(actor, female, old);
                } else {
                    // Can't write yet — keep the assignment so a later flush can ClearOne.
                    // Dropping here left tattoos on the mesh with nothing left to clear.
                    kept.push_back(old);
                }
            }
            state.overlays = std::move(kept);

            // Paths already used by this mut on the *same* area (stacking). Do not
            // exclude across areas — washes reuse one DDS on face/body/hands/feet.
            auto pathsUsedBy = [&](MutId id, OverlayArea area) {
                std::vector<std::string> used;
                for (const auto& a : state.overlays) {
                    if (a.mutId == id && a.area == area && !a.path.empty()) {
                        used.push_back(a.path);
                    }
                }
                return used;
            };

            auto countFor = [&](MutId id, OverlayArea area) {
                return static_cast<int>(std::count_if(state.overlays.begin(), state.overlays.end(),
                    [&](const OverlayAssignment& a) { return a.mutId == id && a.area == area; }));
            };

            // Drop the weakest (highest priority number) overlay in `area` so a
            // stronger mut (e.g. FelTouched wash at 0 vs scars at 1) can claim a slot.
            auto evictWeaker = [&](MutId forMut, OverlayArea area) -> bool {
                const int needPri = OverlayPriority(forMut);
                int worstIdx = -1;
                int worstPri = needPri;
                for (int i = 0; i < static_cast<int>(state.overlays.size()); ++i) {
                    const auto& a = state.overlays[static_cast<std::size_t>(i)];
                    if (a.area != area) {
                        continue;
                    }
                    const int p = OverlayPriority(a.mutId);
                    if (p > worstPri) {
                        worstPri = p;
                        worstIdx = i;
                    }
                }
                if (worstIdx < 0) {
                    return false;
                }
                const auto& victim = state.overlays[static_cast<std::size_t>(worstIdx)];
                logger::info("Overlay: evict {} {} slot {} for {}", MutIdName(victim.mutId),
                    OverlayAreaName(area), static_cast<int>(victim.slot), MutIdName(forMut));
                if (write && actor) {
                    ClearOne(actor, female, victim);
                }
                state.overlays.erase(state.overlays.begin() + worstIdx);
                return true;
            };

            const auto facts = FactsOf(actor, state);
            const DesignFilter allows = [&](const Who& who) {
                return who.empty() || WhoMatches(who, actor ? &facts : nullptr, state);
            };
            auto tryPlace = [&](MutId mut, OverlayArea area, std::uint32_t seed) -> bool {
                auto exclude = pathsUsedBy(mut, area);
                auto path = ResolveOverlayPath(mut, area, female, ExistsForward, seed, exclude, allows);
                if (path.empty()) {
                    return false;
                }
                auto slot = FindFreeSlot(area, state, actor, female);
                if (slot < 0) {
                    if (!evictWeaker(mut, area)) {
                        return false;
                    }
                    slot = FindFreeSlot(area, state, actor, female);
                    if (slot < 0) {
                        return false;
                    }
                }
                OverlayAssignment a;
                a.mutId = mut;
                a.area = area;
                a.slot = static_cast<std::uint8_t>(slot);
                a.path = std::move(path);
                SetLook(a, female);
                state.overlays.push_back(std::move(a));
                return true;
            };

            // First acquisition: one random texture per mapped area (face and/or body).
            std::uint32_t seedBase = static_cast<std::uint32_t>(state.key.size() * 2654435761u);
            for (char c : state.key) {
                seedBase = seedBase * 131u + static_cast<unsigned char>(c);
            }
            seedBase ^= static_cast<std::uint32_t>(state.overlays.size() * 17u);

            int placeIdx = 0;
            for (auto mut : wanted) {
                const auto areas = OverlayAreasFor(mut);
                for (auto area : areas) {
                    if (countFor(mut, area) > 0) {
                        continue;
                    }
                    if (!tryPlace(mut, area, seedBase + static_cast<std::uint32_t>(++placeIdx) * 97u)) {
                        NFFA_DEBUG("Overlay: no texture/slot for {} / {}", MutIdName(mut), OverlayAreaName(area));
                    }
                }
            }

            // Re-triggers: each pending stack adds one more unused candidate (any free area).
            std::vector<MutId> stacks = std::move(state.pendingOverlayStacks);
            state.pendingOverlayStacks.clear();
            for (auto mut : stacks) {
                if (!IsOverlayMut(mut) || std::find(wanted.begin(), wanted.end(), mut) == wanted.end()) {
                    continue;
                }
                bool placed = false;
                auto areas = OverlayAreasFor(mut);
                // Shuffle area order by seed so stacks don't always prefer face.
                std::mt19937 areaRng(seedBase ^ (static_cast<std::uint32_t>(mut) * 0x9E3779B9u) ^
                                     static_cast<std::uint32_t>(++placeIdx));
                std::shuffle(areas.begin(), areas.end(), areaRng);
                for (auto area : areas) {
                    if (tryPlace(mut, area, seedBase + static_cast<std::uint32_t>(++placeIdx) * 131u)) {
                        placed = true;
                        break;
                    }
                }
                if (!placed) {
                    logger::info("Overlay: no free unused candidate to stack for {}", MutIdName(mut));
                }
            }
        }

        void WriteAll(RE::Actor* actor, const FollowerState& state, bool female) {
            if (!actor || state.overlays.empty()) {
                return;
            }
            CallOverlayUtil("EnsureOverlays", actor, female, nullptr, nullptr, -1);
            for (const auto& a : state.overlays) {
                WriteOne(actor, female, a);
            }
        }

        void FlushOne(std::uint32_t id, Ledger& ledger) {
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(id);
            if (!actor || !actor->Is3DLoaded()) {
                return;
            }
            auto ref = model::RefOfRuntimeId(id);
            if (ref.empty()) {
                return;
            }
            auto it = ledger.followers.find(ref.key());
            if (it == ledger.followers.end()) {
                std::lock_guard lock(g_deferMx);
                g_deferred.erase(id);
                return;
            }
            // Body morphs first (same SKEE stack that CTD'd during PostLoad), then overlays.
            if (g_appearanceHook) {
                g_appearanceHook(actor, it->second);
            } else {
                ApplyOverlays(actor, it->second);
            }
            {
                std::lock_guard lock(g_deferMx);
                g_deferred.erase(id);
            }
        }
    }

    void NoteArchivesMounted() { g_archivesMounted.store(true); }

    bool OverlayTextureExists(std::string_view relPath) {
        if (relPath.empty()) {
            return false;
        }
        std::string norm(relPath);
        std::replace(norm.begin(), norm.end(), '/', '\\');
        // Opening a BSA file is slower than a disk check and this runs for every candidate on every apply.
        static std::mutex mx;
        static std::unordered_map<std::string, bool> known;
        std::lock_guard lock(mx);
        if (const auto it = known.find(norm); it != known.end()) {
            return it->second;
        }
        std::error_code ec;
        bool found = std::filesystem::is_regular_file(portrait::GameDir() / "Data" / "Textures" / norm, ec);
        if (!found) {
            if (!g_archivesMounted.load()) {
                return false;
            }
            RE::BSResourceNiBinaryStream stream("textures\\" + norm);
            found = stream.good();
        }
        known.emplace(std::move(norm), found);
        return found;
    }

    void InitOverrideApi() {
        if (g_override || g_override_v1) {
            return;
        }
        auto* messaging = SKSE::GetMessagingInterface();
        if (!messaging) {
            return;
        }
        skee::InterfaceExchangeMessage msg{};
        if (!messaging->Dispatch(skee::InterfaceExchangeMessage::kMessage_ExchangeInterface, &msg, sizeof(msg), "skee") ||
            !msg.interfaceMap) {
            return;
        }
        auto* iface = msg.interfaceMap->QueryInterface("Override");
        if (!iface) {
            logger::info("Overlay: Override interface missing (overlays disabled)");
            return;
        }
        const auto version = iface->GetVersion();
        if (version >= skee::IOverrideInterface::kPluginVersion2) {
            g_override = static_cast<skee::IOverrideInterface*>(iface);
            logger::info("Overlay: SKEE Override ready (v{}) — texture writes via Papyrus NiOverride", version);
            return;
        }
        if (version == skee::IOverrideInterface::kPluginVersion1) {
            g_override_v1 = reinterpret_cast<skee::IOverrideInterfaceV1*>(iface);
            logger::info("Overlay: SKEE Override v1 — texture writes via Papyrus NiOverride");
            return;
        }
        logger::warn("Overlay: Override interface v{} unsupported", version);
    }

    bool OverrideReady() { return g_override != nullptr || g_override_v1 != nullptr; }

    skee::IOverrideInterface* GetOverrideApi() { return g_override; }

    void SetAppearanceApplyHook(AppearanceApplyFn fn) { g_appearanceHook = fn; }

    void SuspendAppearanceWrites() {
        g_writesAllowed.store(false);
        const auto until = Clock::now() + kAppearanceGrace;
        g_graceUntilNs.store(std::chrono::duration_cast<std::chrono::nanoseconds>(until.time_since_epoch()).count());
        logger::info("Overlay: appearance writes suspended ({}s post-load grace)",
            std::chrono::duration_cast<std::chrono::seconds>(kAppearanceGrace).count());
    }

    bool AppearanceWritesAllowed() { return g_writesAllowed.load(); }

    void NoteAppearanceDeferred(std::uint32_t formId) {
        if (!formId) {
            return;
        }
        std::lock_guard lock(g_deferMx);
        g_deferred.insert(formId);
    }

    void ClearAppearanceDeferred(std::uint32_t formId) {
        if (!formId) {
            return;
        }
        std::lock_guard lock(g_deferMx);
        g_deferred.erase(formId);
    }

    void ForceClearOverlays(RE::Actor* actor, FollowerState& state) {
        if (!actor) {
            state.overlays.clear();
            state.pendingOverlayStacks.clear();
            return;
        }
        const bool female = IsFemaleActor(actor);
        if (OverrideReady()) {
            CallOverlayUtil("EnsureOverlays", actor, female, nullptr, nullptr, -1);
            for (const auto& a : state.overlays) {
                ClearOne(actor, female, a);
                logger::info("Overlay: force-clear {} {} slot {}", MutIdName(a.mutId), OverlayAreaName(a.area),
                    static_cast<int>(a.slot));
            }
        } else {
            logger::warn("Overlay: force-clear skipped (Override not ready) for {}", state.key);
        }
        state.overlays.clear();
        state.pendingOverlayStacks.clear();
        ClearAppearanceDeferred(actor->GetFormID());
    }

    void ApplyOverlays(RE::Actor* actor, FollowerState& state, bool rebuildAssignments) {
        if (!actor || !OverrideReady()) {
            return;
        }
        const bool female = IsFemaleActor(actor);
        const bool canWrite = g_writesAllowed.load() && actor->Is3DLoaded();
        if (rebuildAssignments) {
            RebuildAssignments(actor, state, female, canWrite);
            if (!canWrite) {
                NoteAppearanceDeferred(actor->GetFormID());
                return;
            }
        } else {
            // Booth: stored assignments only — no reshuffle while photographing.
            if (!canWrite || state.overlays.empty()) {
                return;
            }
            for (auto& a : state.overlays) {
                SetLook(a, female);
            }
        }
        WriteAll(actor, state, female);
    }

    void CopySubjectOverlaysToClone(RE::Actor* subject, RE::Actor* clone) {
        if (!subject || !clone || subject == clone || !OverrideReady() || !g_writesAllowed.load()) {
            return;
        }
        if (!clone->Is3DLoaded()) {
            return;
        }
        const bool female = IsFemaleActor(subject);
        if (!CallOverlayUtil("CopyOverlaysFrom", subject, female, nullptr, nullptr, -1, 1.0f, clone)) {
            return;
        }
        logger::info("Overlay: queued CopyOverlaysFrom {:08X} -> clone {:08X}", subject->GetFormID(),
            clone->GetFormID());

        // Papyrus runs async; RaceMenu also app-culls empty ovl nodes at build. Poll a few
        // times after the copy so textured slots become visible (MTF WatchOverlays lesson).
        const auto cloneId = clone->GetFormID();
        std::thread([cloneId] {
            for (const int delayMs : { 100, 400, 1000 }) {
                std::this_thread::sleep_for(std::chrono::milliseconds(delayMs));
                auto* ti = SKSE::GetTaskInterface();
                if (!ti) {
                    return;
                }
                ti->AddTask([cloneId] {
                    auto* actor = RE::TESForm::LookupByID<RE::Actor>(cloneId);
                    if (!actor || actor->IsDeleted() || !actor->Is3DLoaded()) {
                        return;
                    }
                    if (const int shown = ShowDrawnOverlays(actor); shown > 0) {
                        logger::info("Overlay: showed {} RaceMenu-hidden slot(s) on clone {:08X}", shown, cloneId);
                    }
                });
            }
        }).detach();
    }

    void TickAppearanceWrites(Ledger& ledger) {
        const auto untilNs = g_graceUntilNs.load();
        if (untilNs > 0) {
            const auto nowNs = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now().time_since_epoch()).count();
            if (nowNs < untilNs) {
                return;
            }
            g_graceUntilNs.store(0);
        }
        if (!g_writesAllowed.exchange(true)) {
            logger::info("Overlay: appearance writes enabled");
        }

        std::vector<std::uint32_t> ids;
        {
            std::lock_guard lock(g_deferMx);
            ids.assign(g_deferred.begin(), g_deferred.end());
        }
        constexpr std::size_t kMaxPerFlush = 2;
        std::size_t done = 0;
        for (auto id : ids) {
            if (done >= kMaxPerFlush) {
                break;
            }
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(id);
            if (!actor || !actor->Is3DLoaded()) {
                continue;
            }
            FlushOne(id, ledger);
            ++done;
        }
    }
}
