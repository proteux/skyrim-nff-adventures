#include "game/KeepGear.h"

#include "Debug.h"
#include "game/GearTrace.h"
#include "game/Nff.h"
#include "game/OutfitKit.h"

#include <intrin.h>

#include <array>
#include <cstring>
#include <span>

namespace nffa::game {
    namespace {
        // Takes everything off, puts the default outfit on, then picks weapons (and, for teammates, armor)
        // from inventory. Address Library ID, missing before 1.6.629.
        constexpr std::uint64_t kDressNpc = 418622;

        // Its callers, with how far to search each for the call. Left out on purpose: inventory resets
        // and console commands, which are meant to change gear. Sizes are from 1.6.1170; on 1.7.104 two are
        // a little smaller and every call is still in range.
        struct Caller {
            std::uint64_t id;
            std::size_t size;
            const char* what;
        };
        constexpr std::array kCallers{
            Caller{ 24725, 800, "body built" },
            Caller{ 39800, 272, "sleep" },  // package with other clothing rules starts or ends
            Caller{ 40080, 688, "AI reset" },  // during one
            Caller{ 40083, 1104, "package" },  // package procedures
            Caller{ 39653, 3088, "package" },
            Caller{ 39654, 2128, "package" },
            Caller{ 39671, 1888, "package" },
            Caller{ 40088, 2192, "package" },
        };
#ifdef NFFADVENTURES_DEBUG
        // The ones left out: only logged, never skipped. Together the lists cover every direct call.
        constexpr std::array kLoggedCallers{
            Caller{ 22405, 544, "console" },
            Caller{ 35498, 224, "reset list" },
            Caller{ 37322, 256, "inventory reset" },
            Caller{ 37651, 864, "save load reverts inventory" },
        };

        const Caller* CallerAt(std::span<const Caller> callers, const void* returnAddress) {
            const auto at = reinterpret_cast<std::uintptr_t>(returnAddress);
            for (const auto& caller : callers) {
                const auto start = REL::ID(caller.id).address();
                if (at > start && at <= start + caller.size) {
                    return &caller;
                }
            }
            return nullptr;
        }

        void Trace(std::span<const Caller> callers, const void* returnAddress, RE::TESObjectREFR* ref, bool kept,
            int wornBefore) {
            const auto* caller = CallerAt(callers, returnAddress);
            TraceDress(ref, caller ? caller->id : 0, caller ? caller->what : "?", kept, wornBefore);
        }
#endif

        using DressNpc = void (*)(RE::TESNPC*, RE::TESObjectREFR*, bool, bool, bool, bool);
        DressNpc g_dressNpc = nullptr;

        bool KeepsGear(RE::TESObjectREFR* ref) {
            auto* actor = ref ? ref->As<RE::Actor>() : nullptr;
            return actor && !actor->IsPlayerRef() && !actor->IsPlayerTeammate() && IsNffFollower(actor) &&
                   FollowerSlot(actor) < 0;
        }

        // Can run on a loading thread: only look things up here. Without the call the engine carries on
        // with whatever is marked as worn, as it does for NPCs restored from a save.
        void DressNpcHook(RE::TESNPC* npc, RE::TESObjectREFR* ref, bool a3, bool a4, bool a5, bool a6) {
#ifdef NFFADVENTURES_DEBUG
            const auto* from = _ReturnAddress();
            const int wornBefore = CountWornArmor(ref);
#endif
            if (!KeepsGear(ref)) {
                g_dressNpc(npc, ref, a3, a4, a5, a6);
#ifdef NFFADVENTURES_DEBUG
                Trace(kCallers, from, ref, false, wornBefore);
#endif
                return;
            }
#ifdef NFFADVENTURES_DEBUG
            Trace(kCallers, from, ref, true, wornBefore);
#endif
            // Bathing mods undress NPCs and count on this call to dress them again.
            QueueIfBare(ref->GetFormID());
            static std::mutex mx;
            static std::unordered_set<RE::FormID> logged;
            std::lock_guard lock(mx);
            if (logged.insert(ref->GetFormID()).second) {
                logger::info("KeepGear: {:08X} stays dressed (logged once per session)", ref->GetFormID());
            }
        }

#ifdef NFFADVENTURES_DEBUG
        void DressNpcLogged(RE::TESNPC* npc, RE::TESObjectREFR* ref, bool a3, bool a4, bool a5, bool a6) {
            const auto* from = _ReturnAddress();
            const int wornBefore = CountWornArmor(ref);
            g_dressNpc(npc, ref, a3, a4, a5, a6);
            Trace(kLoggedCallers, from, ref, false, wornBefore);
        }
#endif

        // Points each caller's call at hook. Returns how many were found.
        std::size_t HookCallers(std::span<const Caller> callers, std::uintptr_t target, DressNpc hook) {
            std::size_t hooked = 0;
            for (const auto& caller : callers) {
                const auto start = REL::ID(caller.id).address();
                for (auto at = start; at + 5 <= start + caller.size; ++at) {
                    std::int32_t rel = 0;
                    std::memcpy(&rel, reinterpret_cast<const void*>(at + 1), sizeof(rel));
                    if (*reinterpret_cast<const std::uint8_t*>(at) == 0xE8 && at + 5 + rel == target) {
                        SKSE::GetTrampoline().write_call<5>(at, hook);
                        ++hooked;
                        break;
                    }
                }
            }
            return hooked;
        }
    }

    void InstallKeepGear() {
        // Looking up an ID the game version doesn't have ends the game, so check first.
        const auto version = REL::Module::get().version();
        if (version < SKSE::RUNTIME_SSE_1_6_629) {
            logger::warn("KeepGear: needs game version 1.6.629 or later, this is {}; followers may come home undressed",
                version.string("."));
            return;
        }
        const auto target = REL::ID(kDressNpc).address();
        g_dressNpc = reinterpret_cast<DressNpc>(target);
        const auto hooked = HookCallers(kCallers, target, DressNpcHook);
#ifdef NFFADVENTURES_DEBUG
        logger::info("KeepGear: logging {} of {} other places", HookCallers(kLoggedCallers, target, DressNpcLogged),
            kLoggedCallers.size());
#endif
        if (hooked == kCallers.size()) {
            logger::info("KeepGear: installed");
        } else {
            logger::warn("KeepGear: only {} of {} places found; followers may come home undressed", hooked,
                kCallers.size());
        }
    }
}
