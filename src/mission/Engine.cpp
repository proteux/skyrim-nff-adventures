#include "mission/Engine.h"

#include "Debug.h"
#include "game/Nff.h"
#include "game/Park.h"
#include "game/Rewards.h"
#include "mission/Catalog.h"
#include "mission/Score.h"

namespace nffa::mission {
    Engine& Engine::Get() {
        static Engine e;
        return e;
    }

    float Engine::NowDays() const {
        auto* calendar = RE::Calendar::GetSingleton();
        return calendar ? calendar->GetCurrentGameTime() : 0.0f;
    }

    void Engine::ResetAll() {
        active_.clear();
        reports_.clear();
        injuries_.clear();
        offers_.clear();
        orderRank_ = 0;
        successes_ = 0;
        guildMasterId_ = starterNpcId_;
        tutorialDone_ = false;
        tutorialStep_ = 0;
        nextRefreshDays_ = 0.0f;
        RefreshOffers(true);
    }

    void Engine::SetTutorialDone(bool v) {
        tutorialDone_ = v;
        if (v) {
            if (tutorialStep_ < 10) {
                tutorialStep_ = 10;
            }
            RefreshOffers(true);
        }
    }

    void Engine::SetTutorialStep(int step) {
        if (step < 0) {
            step = 0;
        }
        if (step > 40) {
            step = 40;
        }
        tutorialStep_ = step;
        if (step >= 10) {
            tutorialDone_ = true;
        }
    }

    void Engine::SetGuildMasterId(std::uint32_t id) { guildMasterId_ = id; }

    void Engine::SetStarterNpcId(std::uint32_t id) {
        starterNpcId_ = id;
        if (guildMasterId_ == 0) {
            guildMasterId_ = id;
        }
    }

    void Engine::ClearInjuryIfDue() {
        const float now = NowDays();
        std::erase_if(injuries_, [&](const InjuryRecord& r) { return r.restUntilGameDays <= now; });
    }

    bool Engine::IsInjured(std::uint32_t formId) const {
        const float now = NowDays();
        for (const auto& r : injuries_) {
            if (r.formId == formId && r.restUntilGameDays > now) {
                return true;
            }
        }
        return false;
    }

    float Engine::InjuryRemainingHours(std::uint32_t formId) const {
        const float now = NowDays();
        for (const auto& r : injuries_) {
            if (r.formId == formId && r.restUntilGameDays > now) {
                return (r.restUntilGameDays - now) * 24.0f;
            }
        }
        return 0.0f;
    }

    bool Engine::HasUnclaimedLoot(std::uint32_t formId) const {
        for (const auto& m : active_) {
            if (m.completed && m.success && !m.claimed) {
                for (auto id : m.memberFormIds) {
                    if (id == formId) {
                        return true;
                    }
                }
            }
        }
        return false;
    }

    void Engine::RefreshOffers(bool force) {
        const float now = NowDays();
        if (!force && now < nextRefreshDays_ && !offers_.empty()) {
            return;
        }
        poolSeed_ = static_cast<std::uint32_t>(now * 1000.0f) ^ static_cast<std::uint32_t>(successes_ * 97);
        offers_ = BuildPool(orderRank_, poolSeed_);
        nextRefreshDays_ = now + (4.0f / 24.0f);
    }

    bool Engine::SkipOffer(const std::string& offerId) {
        const auto before = offers_.size();
        std::erase_if(offers_, [&](const MissionOffer& o) { return o.id == offerId; });
        return offers_.size() < before;
    }

    const MissionOffer* Engine::FindOffer(const std::string& id) const {
        for (const auto& o : offers_) {
            if (o.id == id) {
                return &o;
            }
        }
        return nullptr;
    }

    ActiveMission* Engine::FindActive(const std::string& id) {
        for (auto& m : active_) {
            if (m.id == id) {
                return &m;
            }
        }
        return nullptr;
    }

    std::int32_t Engine::ChargeSupplies(const MissionOffer& offer, std::int32_t& goldSpentOut) {
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* data = RE::TESDataHandler::GetSingleton();
        if (!player || !data) {
            return -1;
        }
        std::int32_t gold = offer.baseGold;
        for (const auto& need : offer.supplies) {
            auto* form = data->LookupForm(need.formId, need.plugin);
            auto* bound = form ? form->As<RE::TESBoundObject>() : nullptr;
            std::int32_t have = 0;
            if (bound) {
                have = player->GetItemCount(bound);
            }
            const std::int32_t take = std::min(have, need.count);
            if (bound && take > 0) {
                player->RemoveItem(bound, take, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
            }
            const std::int32_t missing = need.count - take;
            gold += missing * need.goldEach;
        }
        if (player->GetGoldAmount() < gold) {
            return -1;
        }
        if (gold > 0) {
            player->RemoveItem(RE::TESForm::LookupByID<RE::TESBoundObject>(0xF), gold, RE::ITEM_REMOVE_REASON::kRemove, nullptr,
                nullptr);
        }
        goldSpentOut = gold;
        return gold;
    }

    nlohmann::json Engine::PreviewTeam(const std::string& offerId, const std::vector<std::uint32_t>& memberIds) {
        nlohmann::json j;
        const auto* offer = FindOffer(offerId);
        if (!offer) {
            j["error"] = "unknown offer";
            return j;
        }
        std::vector<RE::Actor*> actors;
        std::vector<MemberPower> powers;
        for (auto id : memberIds) {
            auto* a = game::ActorByFormId(id);
            actors.push_back(a);
            powers.push_back(ScoreMember(a, offer->family, game::NormalOutfitChest(a)));
        }
        auto team = ScoreTeam(powers, *offer);
        team.demandsMet.clear();
        team.gateFactor = 1.0f;
        for (const auto& d : offer->demands) {
            const bool met = DemandMet(actors, d);
            team.demandsMet.push_back(met);
            if (!met) {
                team.gateFactor *= 0.35f;
            }
        }
        team.successChance = std::clamp(40.0f + (team.teamPower * team.gateFactor - offer->requirement) / 8.0f, 15.0f, 95.0f);
        j["teamPower"] = team.teamPower;
        j["successChance"] = team.successChance;
        j["undersizeFactor"] = team.undersizeFactor;
        j["gateFactor"] = team.gateFactor;
        j["demands"] = nlohmann::json::array();
        for (std::size_t i = 0; i < offer->demands.size(); ++i) {
            j["demands"].push_back({ { "label", offer->demands[i].label }, { "minimum", offer->demands[i].minimum },
                { "met", i < team.demandsMet.size() && team.demandsMet[i] } });
        }
        return j;
    }

    std::string Engine::StartMission(const std::string& offerId, const std::vector<std::uint32_t>& memberIds) {
        if (!tutorialDone_) {
            return "Complete the tutorial first";
        }
        if (active_.size() >= 3) {
            return "Already have 3 missions running";
        }
        if (memberIds.empty() || memberIds.size() > 3) {
            return "Select 1 to 3 followers";
        }
        const auto* offer = FindOffer(offerId);
        if (!offer) {
            return "Mission not available";
        }
        for (auto id : memberIds) {
            auto* a = game::ActorByFormId(id);
            if (!a || !game::IsNffFollower(a)) {
                return "Invalid follower";
            }
            if (game::IsInPlayerParty(a)) {
                return "Dismiss followers from your party first";
            }
            if (IsInjured(id)) {
                return "A follower is still resting";
            }
            if (HasUnclaimedLoot(id)) {
                return "Claim prior rewards before sending again";
            }
            if (game::IsOnLotdDig(a)) {
                return "Follower is on a Legacy dig";
            }
            for (const auto& m : active_) {
                if (!m.completed) {
                    for (auto mid : m.memberFormIds) {
                        if (mid == id) {
                            return "Follower already on a mission";
                        }
                    }
                }
            }
        }

        std::int32_t goldSpent = 0;
        if (ChargeSupplies(*offer, goldSpent) < 0) {
            return "Not enough gold/supplies";
        }

        auto preview = PreviewTeam(offerId, memberIds);
        ActiveMission m;
        m.id = std::format("m-{}", static_cast<std::uint32_t>(NowDays() * 1e6f) ^ poolSeed_);
        m.offerId = offer->id;
        m.title = offer->title;
        m.family = offer->family;
        m.tier = offer->tier;
        m.memberFormIds = memberIds;
        m.startGameDays = NowDays();
        m.endGameDays = m.startGameDays + offer->durationHours / 24.0f;
        m.successChance = preview.value("successChance", 50.0f);
        m.goldSpent = goldSpent;

        for (auto id : memberIds) {
            game::ParkActor(game::ActorByFormId(id));
        }

        active_.push_back(std::move(m));
        SkipOffer(offerId);
        if (tutorialStep_ == 20) {
            tutorialStep_ = 30;
        }
        return "ok";
    }

    void Engine::CompleteMission(ActiveMission& m, bool success) {
        if (m.completed) {
            return;
        }
        m.completed = true;
        m.success = success;
        m.recalled = false;

        for (auto id : m.memberFormIds) {
            game::ReturnActorToNffHome(game::ActorByFormId(id));
        }

        if (success) {
            game::BuildLootForSuccess(m.tier, m.family, m);
            for (auto id : m.memberFormIds) {
                game::ApplySkillXp(game::ActorByFormId(id), m.family, m.tier);
            }
            ++successes_;
            orderRank_ = successes_ / 2;
            Notify(std::format("Mission complete: {}", m.title));
        } else {
            m.loot.clear();
            m.goldLoot = std::max(0, m.goldSpent / 10);
            const float restHours = 12.0f + static_cast<float>(m.tier) * 8.0f;
            std::mt19937 rng(static_cast<std::uint32_t>(NowDays() * 10000));
            std::uniform_real_distribution<float> dist(0.0f, 1.0f);
            for (auto id : m.memberFormIds) {
                if (dist(rng) < 0.25f + 0.08f * static_cast<float>(m.tier)) {
                    injuries_.push_back({ id, NowDays() + restHours / 24.0f });
                }
            }
            Notify(std::format("Mission failed: {}", m.title));
        }

        reports_.push_back({ m.id, m.title, success, false, NowDays(), m.memberFormIds,
            success ? "Success — claim rewards from a teammate or guild master" : "Failure — team returned empty-handed" });
        if (reports_.size() > 40) {
            reports_.erase(reports_.begin());
        }
    }

    std::string Engine::RecallMission(const std::string& missionId) {
        auto* m = FindActive(missionId);
        if (!m || m->completed) {
            return "Mission not running";
        }
        m->completed = true;
        m->success = false;
        m->recalled = true;
        m->claimed = true;
        m->loot.clear();
        m->goldLoot = 0;

        auto* player = RE::PlayerCharacter::GetSingleton();
        const std::int32_t refund = m->goldSpent / 2;
        if (player && refund > 0) {
            player->AddObjectToContainer(RE::TESForm::LookupByID<RE::TESBoundObject>(0xF), nullptr, refund, nullptr);
        }
        for (auto id : m->memberFormIds) {
            game::ReturnActorToNffHome(game::ActorByFormId(id));
        }
        reports_.push_back({ m->id, m->title, false, true, NowDays(), m->memberFormIds, "Recalled — rewards forfeited, 50% cost refunded" });
        Notify("Mission recalled");
        return "ok";
    }

    std::string Engine::ForceComplete(const std::string& missionId, bool success) {
        auto* m = FindActive(missionId);
        if (!m || m->completed) {
            return "Mission not running";
        }
        CompleteMission(*m, success);
        return "ok";
    }

    void Engine::Tick() {
        ClearInjuryIfDue();
        RefreshOffers(false);

        // Guild master left NFF → revert to starter contact.
        if (guildMasterId_ != 0 && starterNpcId_ != 0 && guildMasterId_ != starterNpcId_) {
            auto* gm = game::ActorByFormId(guildMasterId_);
            if (!gm || !game::IsNffFollower(gm)) {
                guildMasterId_ = starterNpcId_;
                Notify("Guild master left NFF — Sera resumes the post");
            }
        }

        // NFF summon / dismiss / home of an On Mission member → recall penalty.
        for (auto& m : active_) {
            if (m.completed) {
                continue;
            }
            for (auto id : m.memberFormIds) {
                auto* a = game::ActorByFormId(id);
                if (!a) {
                    continue;
                }
                const bool pulledBack = game::IsInPlayerParty(a) || (game::IsParked(id) && !a->IsDisabled());
                if (pulledBack) {
                    RecallMission(m.id);
                    break;
                }
            }
        }

        const float now = NowDays();
        for (auto& m : active_) {
            if (!m.completed && now >= m.endGameDays) {
                std::mt19937 rng(static_cast<std::uint32_t>(m.endGameDays * 1e5f));
                std::uniform_real_distribution<float> dist(0.0f, 100.0f);
                const bool success = dist(rng) <= m.successChance;
                CompleteMission(m, success);
            }
        }
        // Drop finished claimed missions from active — keep until claimed if success.
        std::erase_if(active_, [](const ActiveMission& m) { return m.completed && (m.claimed || m.recalled || !m.success); });
    }

    std::string Engine::ClaimForSpeaker(std::uint32_t speakerFormId) {
        ActiveMission* target = nullptr;
        for (auto& m : active_) {
            if (!(m.completed && m.success && !m.claimed)) {
                continue;
            }
            bool allowed = speakerFormId == guildMasterId_;
            for (auto id : m.memberFormIds) {
                if (id == speakerFormId) {
                    allowed = true;
                }
            }
            if (allowed) {
                target = &m;
                break;
            }
        }
        if (!target) {
            return "Nothing to claim";
        }
        game::GiveStagedToPlayer(*target);
        target->claimed = true;
        for (auto& r : reports_) {
            if (r.missionId == target->id) {
                r.claimed = true;
            }
        }
        std::erase_if(active_, [&](const ActiveMission& m) { return m.id == target->id; });
        Notify("Mission rewards claimed");
        if (tutorialStep_ == 30) {
            tutorialStep_ = 40;
        }
        return "ok";
    }

    void Engine::OnFollowerReacquired(std::uint32_t formId) {
        for (auto& m : active_) {
            if (m.completed) {
                continue;
            }
            for (auto id : m.memberFormIds) {
                if (id == formId) {
                    RecallMission(m.id);
                    return;
                }
            }
        }
    }

    nlohmann::json Engine::ToJson() const {
        nlohmann::json j;
        j["tutorialDone"] = tutorialDone_;
        j["tutorialStep"] = tutorialStep_;
        j["guildMasterId"] = guildMasterId_;
        j["starterNpcId"] = starterNpcId_;
        j["orderRank"] = orderRank_;
        j["successes"] = successes_;
        j["nextRefreshDays"] = nextRefreshDays_;
        j["poolSeed"] = poolSeed_;
        j["showChanceDetails"] = showChanceDetails_;
        j["active"] = nlohmann::json::array();
        for (const auto& m : active_) {
            j["active"].push_back({ { "id", m.id }, { "offerId", m.offerId }, { "title", m.title },
                { "family", static_cast<int>(m.family) }, { "tier", m.tier }, { "members", m.memberFormIds },
                { "start", m.startGameDays }, { "end", m.endGameDays }, { "chance", m.successChance },
                { "goldSpent", m.goldSpent }, { "completed", m.completed }, { "success", m.success },
                { "claimed", m.claimed }, { "recalled", m.recalled }, { "goldLoot", m.goldLoot } });
        }
        j["injuries"] = nlohmann::json::array();
        for (const auto& r : injuries_) {
            j["injuries"].push_back({ { "formId", r.formId }, { "until", r.restUntilGameDays } });
        }
        return j;
    }

    void Engine::FromJson(const nlohmann::json& j) {
        tutorialDone_ = j.value("tutorialDone", false);
        tutorialStep_ = j.value("tutorialStep", tutorialDone_ ? 40 : 0);
        if (tutorialDone_ && tutorialStep_ < 10) {
            tutorialStep_ = 40;
        }
        guildMasterId_ = j.value("guildMasterId", 0u);
        starterNpcId_ = j.value("starterNpcId", 0u);
        orderRank_ = j.value("orderRank", 0);
        successes_ = j.value("successes", 0);
        nextRefreshDays_ = j.value("nextRefreshDays", 0.0f);
        poolSeed_ = j.value("poolSeed", 1u);
        showChanceDetails_ = j.value("showChanceDetails", false);
        active_.clear();
        if (j.contains("active")) {
            for (const auto& a : j["active"]) {
                ActiveMission m;
                m.id = a.value("id", "");
                m.offerId = a.value("offerId", "");
                m.title = a.value("title", "");
                m.family = static_cast<Family>(a.value("family", 0));
                m.tier = a.value("tier", 1);
                m.memberFormIds = a.value("members", std::vector<std::uint32_t>{});
                m.startGameDays = a.value("start", 0.0f);
                m.endGameDays = a.value("end", 0.0f);
                m.successChance = a.value("chance", 50.0f);
                m.goldSpent = a.value("goldSpent", 0);
                m.completed = a.value("completed", false);
                m.success = a.value("success", false);
                m.claimed = a.value("claimed", false);
                m.recalled = a.value("recalled", false);
                m.goldLoot = a.value("goldLoot", 0);
                active_.push_back(std::move(m));
            }
        }
        injuries_.clear();
        if (j.contains("injuries")) {
            for (const auto& r : j["injuries"]) {
                injuries_.push_back({ r.value("formId", 0u), r.value("until", 0.0f) });
            }
        }
        RefreshOffers(true);
    }
}
