#include "mutation/OverlayApply.h"

#include "Debug.h"
#include "model/FormRef.h"
#include "mutation/OverlayCatalog.h"
#include "mutation/SKEEOverlay.h"
#include "portrait/Settings.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <random>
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

        std::mutex g_deferMx;
        std::unordered_set<std::uint32_t> g_deferred;

        bool TextureExists(std::string_view niPath) {
            if (niPath.empty()) {
                return false;
            }
            std::string norm(niPath);
            std::replace(norm.begin(), norm.end(), '\\', '/');
            const auto full = portrait::GameDir() / "Data" / "Textures" / norm;
            std::error_code ec;
            return std::filesystem::is_regular_file(full, ec);
        }

        bool ExistsForward(std::string_view forwardRel) {
            const auto full = portrait::GameDir() / "Data" / "Textures" / std::string(forwardRel);
            std::error_code ec;
            return std::filesystem::is_regular_file(full, ec);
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
            std::int32_t tint) {
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            if (!vm || !actor) {
                return false;
            }
            // Pass cast temporaries (rvalues). Named TESObjectREFR*& locals fail MakeFunctionArguments.
            RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback;
            bool ok = false;
            if (std::strcmp(fn, "WriteOverlay") == 0) {
                auto* args = RE::MakeFunctionArguments(static_cast<RE::TESObjectREFR*>(actor), bool{ female },
                    RE::BSFixedString(node ? node : ""), RE::BSFixedString(path ? path : ""), std::int32_t{ tint });
                ok = vm->DispatchStaticCall("nffa_OverlayUtil", "WriteOverlay", args, callback);
            } else if (std::strcmp(fn, "ClearOverlay") == 0) {
                auto* args = RE::MakeFunctionArguments(static_cast<RE::TESObjectREFR*>(actor), bool{ female },
                    RE::BSFixedString(node ? node : ""));
                ok = vm->DispatchStaticCall("nffa_OverlayUtil", "ClearOverlay", args, callback);
            } else if (std::strcmp(fn, "EnsureOverlays") == 0) {
                auto* args = RE::MakeFunctionArguments(static_cast<RE::TESObjectREFR*>(actor));
                ok = vm->DispatchStaticCall("nffa_OverlayUtil", "EnsureOverlays", args, callback);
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

        std::int16_t FindFreeSlot(OverlayArea area, const FollowerState& state) {
            const std::uint8_t maxSlots = area == OverlayArea::Face ? kFaceOverlaySlots : kBodyOverlaySlots;
            for (std::int16_t s = static_cast<std::int16_t>(maxSlots) - 1; s >= 0; --s) {
                if (!SlotTakenByUs(area, static_cast<std::uint8_t>(s), state)) {
                    return s;
                }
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
            CallOverlayUtil("WriteOverlay", actor, female, node.c_str(), a.path.c_str(), a.tint);
        }

        void ClearOne(RE::Actor* actor, bool female, const OverlayAssignment& a) {
            if (!actor) {
                return;
            }
            const auto node = OverlayNodeName(a.area, a.slot);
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
                if (stillHas && !old.path.empty() && TextureExists(old.path)) {
                    kept.push_back(old);
                } else if (write && actor) {
                    ClearOne(actor, female, old);
                }
            }
            state.overlays = std::move(kept);

            auto pathsUsedBy = [&](MutId id) {
                std::vector<std::string> used;
                for (const auto& a : state.overlays) {
                    if (a.mutId == id && !a.path.empty()) {
                        used.push_back(a.path);
                    }
                }
                return used;
            };

            auto countFor = [&](MutId id, OverlayArea area) {
                return static_cast<int>(std::count_if(state.overlays.begin(), state.overlays.end(),
                    [&](const OverlayAssignment& a) { return a.mutId == id && a.area == area; }));
            };

            auto tryPlace = [&](MutId mut, OverlayArea area, std::uint32_t seed) -> bool {
                auto exclude = pathsUsedBy(mut);
                auto path = ResolveOverlayPath(mut, area, female, ExistsForward, seed, exclude);
                if (path.empty()) {
                    return false;
                }
                const auto slot = FindFreeSlot(area, state);
                if (slot < 0) {
                    return false;
                }
                OverlayAssignment a;
                a.mutId = mut;
                a.area = area;
                a.slot = static_cast<std::uint8_t>(slot);
                a.path = std::move(path);
                a.tint = OverlayTintFor(mut);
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

    void ApplyOverlays(RE::Actor* actor, FollowerState& state) {
        if (!actor || !OverrideReady()) {
            return;
        }
        const bool female = IsFemaleActor(actor);
        const bool canWrite = g_writesAllowed.load() && actor->Is3DLoaded();
        RebuildAssignments(actor, state, female, canWrite);
        if (!canWrite) {
            NoteAppearanceDeferred(actor->GetFormID());
            return;
        }
        WriteAll(actor, state, female);
    }

    void ApplyOverlaysToClone(RE::Actor* clone, const FollowerState& state) {
        if (!clone || !OverrideReady() || state.overlays.empty() || !g_writesAllowed.load()) {
            return;
        }
        if (!clone->Is3DLoaded()) {
            return;
        }
        WriteAll(clone, state, IsFemaleActor(clone));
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
