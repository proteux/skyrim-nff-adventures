#include "game/WantsWord.h"

#include "Debug.h"
#include "game/Nff.h"
#include "model/FormRef.h"

namespace nffa::game {
    namespace {
        constexpr const char* kEsp = "NFFAdventures.esp";
        constexpr RE::FormID kWantsWordFac = 0x850;

        RE::TESFaction* WantsWordFaction() {
            auto* data = RE::TESDataHandler::GetSingleton();
            return data ? data->LookupForm<RE::TESFaction>(kWantsWordFac, kEsp) : nullptr;
        }
    }

    void SetWantsWord(RE::Actor* actor, bool on) {
        auto* fac = WantsWordFaction();
        if (!fac || !actor) {
            return;
        }
        const bool has = actor->IsInFaction(fac);
        if (on && !has) {
            actor->AddToFaction(fac, 0);
            NFFA_DEBUG("WantsWordFac granted {:08X}", actor->GetFormID());
        } else if (!on && has) {
            actor->RemoveFromFaction(fac);
            NFFA_DEBUG("WantsWordFac removed {:08X}", actor->GetFormID());
        }
    }

    void SyncWantsWordFaction(const mutation::Ledger& ledger, std::uint32_t seraId) {
        auto* fac = WantsWordFaction();
        if (!fac) {
            return;
        }

        for (auto* a : EnumerateStoredFollowers()) {
            if (!a) {
                continue;
            }
            if (seraId != 0 && a->GetFormID() == seraId) {
                SetWantsWord(a, false);
                continue;
            }
            const auto ref = model::RefOf(a);
            if (ref.empty()) {
                SetWantsWord(a, false);
                continue;
            }
            auto it = ledger.followers.find(ref.key());
            const bool wants = it != ledger.followers.end() && it->second.WantsTalk();
            SetWantsWord(a, wants);
        }

        // Also cover actors in the ledger who may not be in the stored roster yet.
        for (const auto& [key, st] : ledger.followers) {
            if (!st.WantsTalk()) {
                continue;
            }
            model::FormRef ref;
            const auto colon = key.find(':');
            if (colon == std::string::npos) {
                continue;
            }
            ref.plugin = key.substr(0, colon);
            try {
                ref.localId = static_cast<std::uint32_t>(std::stoul(key.substr(colon + 1), nullptr, 16));
            } catch (...) {
                continue;
            }
            auto* form = model::Resolve(ref);
            auto* actor = form ? form->As<RE::Actor>() : nullptr;
            if (!actor) {
                continue;
            }
            if (seraId != 0 && actor->GetFormID() == seraId) {
                continue;
            }
            SetWantsWord(actor, true);
        }
    }
}
