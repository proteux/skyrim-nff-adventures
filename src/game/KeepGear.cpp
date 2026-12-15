#include "game/KeepGear.h"

#include "Debug.h"
#include "game/Nff.h"

#include <array>
#include <cstring>

namespace nffa::game {
    namespace {
        // Takes everything off, puts the default outfit on, then picks weapons (and, for teammates, armor)
        // from inventory. Address Library ID for 1.6+.
        constexpr std::uint64_t kDressNpc = 418622;

        // Its callers, with how far to search each for the call. Left out on purpose: inventory resets
        // and console commands, which are meant to change gear.
        struct Caller {
            std::uint64_t id;
            std::size_t size;
        };
        constexpr std::array kCallers{
            Caller{ 24725, 800 },   // body built
            Caller{ 39800, 272 },   // package with other clothing rules (sleep) starts or ends
            Caller{ 40080, 688 },   // AI reset during one
            Caller{ 40083, 1104 },  // package procedures: 1.6.1170 sizes
            Caller{ 39653, 3088 },
            Caller{ 39654, 2128 },
            Caller{ 39671, 1888 },
            Caller{ 40088, 2192 },
        };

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
            if (!KeepsGear(ref)) {
                g_dressNpc(npc, ref, a3, a4, a5, a6);
                return;
            }
            static std::mutex mx;
            static std::unordered_set<RE::FormID> logged;
            std::lock_guard lock(mx);
            if (logged.insert(ref->GetFormID()).second) {
                logger::info("KeepGear: {:08X} stays dressed (logged once per session)", ref->GetFormID());
            }
        }
    }

    void InstallKeepGear() {
        if (!REL::Module::IsAE()) {
            logger::warn("KeepGear: needs game version 1.6 or later; followers may come home undressed");
            return;
        }
        const auto target = REL::ID(kDressNpc).address();
        g_dressNpc = reinterpret_cast<DressNpc>(target);
        std::size_t hooked = 0;
        for (const auto& caller : kCallers) {
            const auto start = REL::ID(caller.id).address();
            for (auto at = start; at + 5 <= start + caller.size; ++at) {
                std::int32_t rel = 0;
                std::memcpy(&rel, reinterpret_cast<const void*>(at + 1), sizeof(rel));
                if (*reinterpret_cast<const std::uint8_t*>(at) == 0xE8 && at + 5 + rel == target) {
                    SKSE::GetTrampoline().write_call<5>(at, DressNpcHook);
                    ++hooked;
                    break;
                }
            }
        }
        if (hooked == kCallers.size()) {
            logger::info("KeepGear: installed");
        } else {
            logger::warn("KeepGear: only {} of {} places found; followers may come home undressed", hooked,
                kCallers.size());
        }
    }
}
