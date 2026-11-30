#include "game/Rewards.h"

#include "Debug.h"

namespace nffa::game {
    namespace {
        constexpr const char* kLotd = "LegacyoftheDragonborn.esm";

        void Add(mission::ActiveMission& m, const char* plugin, std::uint32_t local, std::int32_t count) {
            m.loot.push_back({ plugin, local, count });
        }

        bool LotdPresent() {
            auto* data = RE::TESDataHandler::GetSingleton();
            return data && data->LookupModByName(kLotd) != nullptr;
        }
    }

    void BuildLootForSuccess(int tier, mission::Family family, mission::ActiveMission& out) {
        out.goldLoot = 40 + tier * 35;
        // Skyrim.esm gem locals verified against UESP.
        Add(out, "Skyrim.esm", 0x63B46, 1 + tier / 2);  // Amethyst
        if (tier >= 2) {
            Add(out, "Skyrim.esm", 0x63B45, 1);  // Garnet
        }
        if (tier >= 3) {
            Add(out, "Skyrim.esm", 0x3AD5B, 1);  // Daedra Heart
            Add(out, "Skyrim.esm", 0x3AD63, 1);  // Ectoplasm
        }
        if (tier >= 4) {
            Add(out, "Skyrim.esm", 0x2E4F4, 1);  // Greater Soul Gem
            Add(out, "Skyrim.esm", 0x63B42, 1);  // Ruby
        }
        if (tier >= 5) {
            out.goldLoot += 100;
            Add(out, "Skyrim.esm", 0x63B47, 1);  // Diamond
        }

        // LotD item FormIDs are not verified yet — gold bonus only when LotD is present.
        if (LotdPresent()) {
            out.goldLoot += 25 * tier;
        } else if (tier >= 3) {
            out.goldLoot += 50 * tier;
        }
        (void)family;
    }

    void ApplySkillXp(RE::Actor* actor, mission::Family family, int tier) {
        if (!actor) {
            return;
        }
        auto* av = actor->AsActorValueOwner();
        if (!av) {
            return;
        }
        const float bump = std::min(2.0f + static_cast<float>(tier) * 0.75f, 6.0f);
        auto bumpAv = [&](RE::ActorValue v, float amount) {
            const float cur = av->GetPermanentActorValue(v);
            if (cur >= 90.0f) {
                return;
            }
            av->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kPermanent, v, std::min(amount, 90.0f - cur));
        };
        switch (family) {
        case mission::Family::Stealth:
            bumpAv(RE::ActorValue::kSneak, bump);
            bumpAv(RE::ActorValue::kPickpocket, bump * 0.7f);
            bumpAv(RE::ActorValue::kLockpicking, bump * 0.7f);
            bumpAv(RE::ActorValue::kOneHanded, bump * 0.25f);
            break;
        case mission::Family::Arcane:
            bumpAv(RE::ActorValue::kDestruction, bump);
            bumpAv(RE::ActorValue::kConjuration, bump * 0.6f);
            bumpAv(RE::ActorValue::kAlteration, bump * 0.5f);
            break;
        case mission::Family::Dig:
            bumpAv(RE::ActorValue::kSmithing, bump);
            bumpAv(RE::ActorValue::kAlchemy, bump * 0.7f);
            bumpAv(RE::ActorValue::kEnchanting, bump * 0.5f);
            break;
        case mission::Family::Social:
            bumpAv(RE::ActorValue::kSpeech, bump);
            bumpAv(RE::ActorValue::kSneak, bump * 0.2f);
            break;
        default:
            bumpAv(RE::ActorValue::kOneHanded, bump);
            bumpAv(RE::ActorValue::kBlock, bump * 0.5f);
            bumpAv(RE::ActorValue::kHeavyArmor, bump * 0.4f);
            bumpAv(RE::ActorValue::kArchery, bump * 0.3f);
            break;
        }
    }

    bool GiveStagedToPlayer(const mission::ActiveMission& m) {
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* data = RE::TESDataHandler::GetSingleton();
        if (!player || !data) {
            return false;
        }
        if (m.goldLoot > 0) {
            player->AddObjectToContainer(RE::TESForm::LookupByID<RE::TESBoundObject>(0xF), nullptr, m.goldLoot, nullptr);
        }
        for (const auto& item : m.loot) {
            auto* form = data->LookupForm(item.localId, item.plugin);
            if (!form) {
                continue;
            }
            if (auto* bound = form->As<RE::TESBoundObject>()) {
                player->AddObjectToContainer(bound, nullptr, item.count, nullptr);
            }
        }
        return true;
    }
}
