#include "game/BoardTalk.h"

#include "Debug.h"
#include "game/Nff.h"

namespace nffa::game {
    namespace {
        constexpr const char* kEsp = "NFFAdventures.esp";
        constexpr RE::FormID kBoardTalkFac = 0x804;
        constexpr RE::FormID kSeraRef = 0x821;

        RE::TESFaction* BoardTalkFaction() {
            auto* data = RE::TESDataHandler::GetSingleton();
            return data ? data->LookupForm<RE::TESFaction>(kBoardTalkFac, kEsp) : nullptr;
        }
    }

    void SyncBoardTalkToSera(std::uint32_t seraId) {
        auto* fac = BoardTalkFaction();
        if (!fac) {
            return;
        }
        // Her id is only stored once her intro is done. Hired before that, she would lose the faction
        // (and every line she has) along with the other followers.
        if (seraId == 0) {
            seraId = RE::TESDataHandler::GetSingleton()->LookupFormID(kSeraRef, kEsp);
        }

        for (auto* a : EnumerateStoredFollowers()) {
            if (!a) {
                continue;
            }
            if (seraId != 0 && a->GetFormID() == seraId) {
                continue;
            }
            if (a->IsInFaction(fac)) {
                a->RemoveFromFaction(fac);
            }
        }

        if (seraId == 0) {
            return;
        }
        auto* sera = ActorByFormId(seraId);
        if (!sera) {
            return;
        }
        if (!sera->IsInFaction(fac)) {
            sera->AddToFaction(fac, 0);
            NFFA_DEBUG("BoardTalkFac granted to Sera {:08X}", seraId);
        }
    }
}
