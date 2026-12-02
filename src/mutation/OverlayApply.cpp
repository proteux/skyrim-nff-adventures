#include "mutation/OverlayApply.h"

#include "Debug.h"
#include "model/FormRef.h"
#include "mutation/OverlayCatalog.h"
#include "mutation/SKEEOverlay.h"
#include "portrait/Settings.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <unordered_set>

namespace nffa::mutation {
    namespace {
        skee::IOverrideInterface* g_override = nullptr;
        skee::IOverrideInterfaceV1* g_override_v1 = nullptr;

        // Post-load: resolve slots into state, but do not touch SKEE/Papyrus until the game is running.
        std::atomic<bool> g_writesAllowed{ true };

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

        // Texture apply goes through Papyrus NiOverride only. C++ ApplyNodeOverrides(nullptr, true)
        // hung the game on PostLoad; AddOverlays + AddNodeOverrideString is the RaceMenu-safe path.
        bool CallNiOverride(const char* fn, RE::Actor* actor, bool female, const char* node, const char* path,
            std::int32_t tint) {
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            if (!vm || !actor) {
                return false;
            }
            RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback;
            if (std::strcmp(fn, "WriteOverlay") == 0) {
                auto* args = RE::MakeFunctionArguments(static_cast<RE::TESObjectREFR*>(actor), bool{ female },
                    RE::BSFixedString(node ? node : ""), RE::BSFixedString(path ? path : ""), std::int32_t{ tint });
                return vm->DispatchStaticCall("NFFAdventures", "WriteOverlay", args, callback);
            }
            if (std::strcmp(fn, "ClearOverlay") == 0) {
                auto* args = RE::MakeFunctionArguments(static_cast<RE::TESObjectREFR*>(actor), bool{ female },
                    RE::BSFixedString(node ? node : ""));
                return vm->DispatchStaticCall("NFFAdventures", "ClearOverlay", args, callback);
            }
            if (std::strcmp(fn, "EnsureOverlays") == 0) {
                auto* args = RE::MakeFunctionArguments(static_cast<RE::TESObjectREFR*>(actor));
                return vm->DispatchStaticCall("NFFAdventures", "EnsureOverlays", args, callback);
            }
            return false;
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
            CallNiOverride("WriteOverlay", actor, female, node.c_str(), a.path.c_str(), a.tint);
        }

        void ClearOne(RE::Actor* actor, bool female, const OverlayAssignment& a) {
            if (!actor) {
                return;
            }
            const auto node = OverlayNodeName(a.area, a.slot);
            CallNiOverride("ClearOverlay", actor, female, node.c_str(), nullptr, -1);
        }

        // Resolve paths/slots into state. When write=false, never call into NiOverride (load-safe).
        void RebuildAssignments(RE::Actor* actor, FollowerState& state, bool female, bool write) {
            std::vector<MutId> wanted;
            for (auto m : state.muts) {
                if (OverlayPriority(m) < 99) {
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

            auto alreadyCovered = [&](MutId id, OverlayArea area) {
                return std::any_of(state.overlays.begin(), state.overlays.end(),
                    [&](const OverlayAssignment& a) { return a.mutId == id && a.area == area; });
            };

            for (auto mut : wanted) {
                const auto areas = OverlayAreasFor(mut);
                bool placedAny = false;
                for (auto area : areas) {
                    if (alreadyCovered(mut, area)) {
                        placedAny = true;
                        continue;
                    }
                    if (placedAny && FindFreeSlot(area, state) < 0) {
                        continue;
                    }
                    auto path = ResolveOverlayPath(mut, area, female, ExistsForward);
                    if (path.empty()) {
                        NFFA_DEBUG("Overlay: no texture for {} / {}", MutIdName(mut), OverlayAreaName(area));
                        continue;
                    }
                    const auto slot = FindFreeSlot(area, state);
                    if (slot < 0) {
                        if (!placedAny) {
                            logger::info("Overlay: no free {} slot for {}", OverlayAreaName(area), MutIdName(mut));
                        }
                        continue;
                    }
                    OverlayAssignment a;
                    a.mutId = mut;
                    a.area = area;
                    a.slot = static_cast<std::uint8_t>(slot);
                    a.path = std::move(path);
                    a.tint = OverlayTintFor(mut);
                    state.overlays.push_back(std::move(a));
                    placedAny = true;
                }
            }
        }

        void WriteAll(RE::Actor* actor, const FollowerState& state, bool female) {
            if (!actor || state.overlays.empty()) {
                return;
            }
            CallNiOverride("EnsureOverlays", actor, female, nullptr, nullptr, -1);
            for (const auto& a : state.overlays) {
                WriteOne(actor, female, a);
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

    void SetOverlayWritesAllowed(bool allowed) {
        const bool prev = g_writesAllowed.exchange(allowed);
        if (prev == allowed) {
            return;
        }
        if (allowed) {
            logger::info("Overlay: writes enabled");
        } else {
            logger::info("Overlay: writes suspended (post-load)");
        }
    }

    void NoteOverlayDeferred(std::uint32_t formId) {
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
            if (!state.overlays.empty()) {
                NoteOverlayDeferred(actor->GetFormID());
                NFFA_DEBUG("Overlay: defer {:08X} (writes={} 3D={})", actor->GetFormID(), g_writesAllowed.load(),
                    actor->Is3DLoaded());
            }
            return;
        }
        WriteAll(actor, state, female);
        {
            std::lock_guard lock(g_deferMx);
            g_deferred.erase(actor->GetFormID());
        }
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

    void FlushDeferredOverlays(Ledger& ledger) {
        if (!OverrideReady() || !g_writesAllowed.load()) {
            return;
        }
        std::vector<std::uint32_t> ids;
        {
            std::lock_guard lock(g_deferMx);
            ids.assign(g_deferred.begin(), g_deferred.end());
        }
        // Cap per tick so a big roster cannot stall a frame.
        constexpr std::size_t kMaxPerFlush = 4;
        std::size_t done = 0;
        for (auto id : ids) {
            if (done >= kMaxPerFlush) {
                break;
            }
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(id);
            if (!actor || !actor->Is3DLoaded()) {
                continue;
            }
            auto ref = model::RefOfRuntimeId(id);
            if (ref.empty()) {
                continue;
            }
            auto it = ledger.followers.find(ref.key());
            if (it == ledger.followers.end()) {
                std::lock_guard lock(g_deferMx);
                g_deferred.erase(id);
                continue;
            }
            ApplyOverlays(actor, it->second);
            ++done;
        }
    }
}
