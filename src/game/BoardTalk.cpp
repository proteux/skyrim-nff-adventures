#include "game/BoardTalk.h"

#include "Debug.h"
#include "game/Nff.h"

namespace nffa::game {
    namespace {
        constexpr const char* kEsp = "NFFAdventures.esp";
        constexpr RE::FormID kBoardTalkFac = 0x804;

        RE::TESFaction* BoardTalkFaction() {
            auto* data = RE::TESDataHandler::GetSingleton();
            return data ? data->LookupForm<RE::TESFaction>(kBoardTalkFac, kEsp) : nullptr;
        }

        void StripIfNotGm(RE::TESFaction* fac, RE::Actor* actor, std::uint32_t guildMasterId) {
            if (!fac || !actor) {
                return;
            }
            if (actor->GetFormID() == guildMasterId) {
                return;
            }
            if (actor->IsInFaction(fac)) {
                actor->RemoveFromFaction(fac);
            }
        }
    }

    void SyncBoardTalkToGuildMaster(std::uint32_t guildMasterId, std::uint32_t starterNpcId) {
        auto* fac = BoardTalkFaction();
        if (!fac) {
            return;
        }

        for (auto* a : EnumerateStoredFollowers()) {
            StripIfNotGm(fac, a, guildMasterId);
        }
        if (starterNpcId != 0 && starterNpcId != guildMasterId) {
            StripIfNotGm(fac, ActorByFormId(starterNpcId), guildMasterId);
        }

        if (guildMasterId == 0) {
            return;
        }
        auto* gm = ActorByFormId(guildMasterId);
        if (!gm) {
            return;
        }
        if (!gm->IsInFaction(fac)) {
            gm->AddToFaction(fac, 0);
            NFFA_DEBUG("BoardTalkFac granted to GM {:08X}", guildMasterId);
        }
    }
}
