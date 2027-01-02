#include "mission/Engine.h"

#include "Debug.h"
#include "game/BoardTalk.h"
#include "game/TutorialNotify.h"
#include "game/Depart.h"
#include "game/Mood.h"
#include "game/Nff.h"
#include "game/OutfitKit.h"
#include "game/Park.h"
#include "game/Rewards.h"
#include "game/Travel.h"
#include "game/Vacation.h"
#include "game/WantsWord.h"
#include "mission/Catalog.h"
#include "mission/Chance.h"
#include "mission/CharacterLevel.h"
#include "mission/Consumable.h"
#include "mission/ConsumableFormulas.h"
#include "mission/PhaseDelay.h"
#include "mission/Pins.h"
#include "mission/Progression.h"
#include "mission/Rest.h"
#include "mission/Score.h"
#include "mission/Scoring.h"
#include "mission/SkillFocus.h"
#include "model/FormRef.h"
#include "mutation/Apply.h"
#include "mutation/Bonds.h"
#include "mutation/Catalog.h"
#include "mutation/CatalogData.h"
#include "mutation/Cures.h"
#include "mutation/Ids.h"
#include "mutation/BeastForm.h"
#include "mutation/Beastblood.h"
#include "mutation/FaceTintApply.h"
#include "mutation/Hemomancy.h"
#include "mutation/OverlayApply.h"
#include "mutation/Roll.h"
#include "mutation/ScoreMods.h"
#include "mutation/SoftDeps.h"
#include "mutation/ViceApply.h"
#include "portrait/History.h"
#include "portrait/Settings.h"
#include "portrait/Stem.h"

#include <algorithm>
#include <chrono>
#include <cctype>
#include <format>
#include <random>
#include <unordered_set>

#include <RE/M/Misc.h>

namespace nffa::mission {
    namespace {
        // Logs a tick long enough to drop a frame, with its slowest step, at most once a minute.
        class TickTimer {
        public:
            // Ends the step that ran since the last call.
            void Step(const char* name) {
                const auto now = Clock::now();
                if (now - last_ > slowest_) {
                    slowest_ = now - last_;
                    name_ = name;
                }
                last_ = now;
            }

            ~TickTimer() {
                using Ms = std::chrono::duration<double, std::milli>;
                static Clock::time_point nextLog{};
                const auto now = Clock::now();
                if (now - start_ < std::chrono::milliseconds(10) || now < nextLog) {
                    return;
                }
                nextLog = now + std::chrono::minutes(1);
                logger::warn("Slow tick: {:.1f} ms, of which {} {:.1f} ms ({} followers)", Ms(now - start_).count(),
                    name_, Ms(slowest_).count(), game::EnumerateStoredFollowers().size());
            }

        private:
            using Clock = std::chrono::steady_clock;
            Clock::time_point start_ = Clock::now();
            Clock::time_point last_ = start_;
            Clock::duration slowest_{};
            const char* name_ = "";
        };

        std::string MintPortraitScope() {
            std::mt19937 rng(static_cast<std::uint32_t>(
                                 std::chrono::steady_clock::now().time_since_epoch().count()) ^
                             0xA50A17u);
            std::uniform_int_distribution<std::uint32_t> dist;
            return std::format("{:08x}{:08x}", dist(rng), dist(rng));
        }

        bool ValidPortraitScope(std::string_view scope) {
            if (scope.empty() || scope.size() > 32) {
                return false;
            }
            for (unsigned char c : scope) {
                if (!std::isxdigit(c) || std::isupper(c)) {
                    return false;
                }
            }
            return true;
        }

        nlohmann::json FormRefOrLegacy(std::uint32_t runtimeId) {
            auto ref = model::RefOfRuntimeId(runtimeId);
            if (!ref.empty()) {
                return ref;
            }
            return runtimeId;
        }

        std::uint32_t ParseMemberId(const nlohmann::json& j, SKSE::SerializationInterface* intf) {
            if (j.is_object()) {
                model::FormRef ref;
                from_json(j, ref);
                return model::ResolveRuntimeId(ref);
            }
            if (j.is_number_unsigned() || j.is_number_integer()) {
                auto id = j.get<std::uint32_t>();
                if (intf) {
                    std::uint32_t resolved = id;
                    if (intf->ResolveFormID(id, resolved)) {
                        return resolved;
                    }
                }
                return id;
            }
            return 0;
        }

        std::string FollowerDisplayName(std::uint32_t id) {
            auto* actor = game::ActorByFormId(id);
            if (const char* n = actor ? actor->GetDisplayFullName() : nullptr; n && n[0]) {
                return n;
            }
            return std::format("Follower {:08X}", id);
        }

        void CopyContractToReport(ReportEntry& report, const ActiveMission& m) {
            report.zone = m.zone;
            report.family = m.family;
            report.tier = m.tier;
            report.difficulty = m.difficulty;
            report.rarity = m.rarity;
            report.rewardTypes = m.rewardTypes;
            report.restId = m.restId;
        }

        // The portrait member mi had on at Dispatch, if this mission recorded one.
        void CopyPortraitToReport(MemberReport& mr, const ActiveMission& m, std::size_t mi) {
            if (m.memberPortraitRevs.size() != m.memberFormIds.size() || mi >= m.memberPortraitRevs.size()) {
                return;
            }
            mr.portraitRecorded = true;
            mr.portraitRev = m.memberPortraitRevs[mi];
        }

        nlohmann::json ConsumableJson(const StagedConsumable& c) {
            return { { "memberFormId", c.memberFormId }, { "name", c.name }, { "plugin", c.plugin },
                { "localId", c.localId }, { "formId", c.formId }, { "quality", c.quality },
                { "appropriateness", c.appropriateness }, { "power", c.power },
                { "match", AppropriatenessHint(c.appropriateness) }, { "treatMut", c.treatMut } };
        }

        std::vector<std::uint32_t> DedupeIds(const std::vector<std::uint32_t>& in) {
            std::vector<std::uint32_t> out;
            std::unordered_set<std::uint32_t> seen;
            for (auto id : in) {
                if (id && seen.insert(id).second) {
                    out.push_back(id);
                }
            }
            return out;
        }
    }

    Engine& Engine::Get() {
        static Engine e;
        return e;
    }

    float Engine::NowDays() const {
        auto* calendar = RE::Calendar::GetSingleton();
        return calendar ? calendar->GetCurrentGameTime() : 0.0f;
    }

    namespace {
        std::string NowGameTimestamp() {
            auto* cal = RE::Calendar::GetSingleton();
            if (!cal) {
                return {};
            }
            const int day = std::max(1, static_cast<int>(cal->GetDay()));
            const int hour = static_cast<int>(cal->GetHour()) % 24;
            const int minute = static_cast<int>(cal->GetMinutes()) % 60;
            return std::format("{} {}, {:02d}:{:02d}", day, cal->GetMonthName(), hour, minute);
        }
    }

    bool Engine::TutorialDone() const {
        std::lock_guard lock(mx_);
        return tutorialDone_;
    }

    int Engine::TutorialStep() const {
        std::lock_guard lock(mx_);
        return tutorialStep_;
    }

    std::uint32_t Engine::GuildMasterId() const {
        std::lock_guard lock(mx_);
        return starterNpcId_;
    }

    std::uint32_t Engine::StarterNpcId() const {
        std::lock_guard lock(mx_);
        return starterNpcId_;
    }

    bool Engine::TrackSera() const {
        std::lock_guard lock(mx_);
        return trackSera_;
    }

    void Engine::ApplyTrackSera() {
        const bool on = trackSera_;
        game::NotifyTrackSera(on ? "ShowTrack" : "HideTrack");
    }

    void Engine::SetTrackSera(bool v) {
        {
            std::lock_guard lock(mx_);
            if (trackSera_ == v) {
                return;
            }
            trackSera_ = v;
        }
        ApplyTrackSera();
    }

    int Engine::OrderRank() const {
        std::lock_guard lock(mx_);
        return orderRank_;
    }

    int Engine::Successes() const {
        std::lock_guard lock(mx_);
        return successes_;
    }

    int Engine::AdventureXp() const {
        std::lock_guard lock(mx_);
        return adventureXp_;
    }

    std::vector<MissionOffer> Engine::Offers() const {
        std::lock_guard lock(mx_);
        auto out = offers_;
        if (FirstMissionUnlocked()) {
            for (auto& o : out) {
                if (o.restId.empty()) {
                    ApplyFirstMission(o);
                }
            }
        }
        return out;
    }

    std::vector<ActiveMission> Engine::Active() const {
        std::lock_guard lock(mx_);
        return active_;
    }

    std::vector<ReportEntry> Engine::Reports() const {
        std::lock_guard lock(mx_);
        return reports_;
    }

    std::vector<InjuryRecord> Engine::Injuries() const {
        std::lock_guard lock(mx_);
        return injuries_;
    }

    int Engine::MutationChancePercent() const {
        std::lock_guard lock(mx_);
        return mutationChancePercent_;
    }

    void Engine::SetMutationChancePercent(int percent) {
        std::lock_guard lock(mx_);
        if (percent < 0) {
            mutationChancePercent_ = -1;
            return;
        }
        mutationChancePercent_ = std::clamp(percent, 0, 100);
    }

    float Engine::MutationWeightOverride(const std::string& mutName) const {
        std::lock_guard lock(mx_);
        auto it = mutationWeightOverrides_.find(mutName);
        return it == mutationWeightOverrides_.end() ? -1.0f : it->second;
    }

    void Engine::SetMutationWeightOverride(const std::string& mutName, float weight) {
        std::lock_guard lock(mx_);
        if (mutation::MutIdFromName(mutName) == mutation::MutId::None) {
            return;
        }
        if (weight < 0.0f) {
            mutationWeightOverrides_.erase(mutName);
            return;
        }
        mutationWeightOverrides_[mutName] = weight;
    }

    void Engine::ClearMutationWeightOverrides() {
        std::lock_guard lock(mx_);
        mutationWeightOverrides_.clear();
    }

    void Engine::SoloMutationWeight(const std::string& mutName, float weight) {
        std::lock_guard lock(mx_);
        if (mutation::MutIdFromName(mutName) == mutation::MutId::None) {
            return;
        }
        mutationWeightOverrides_.clear();
        for (const auto& def : mutation::MutationCatalog()) {
            if (!def.showInConfig) {
                continue;
            }
            mutationWeightOverrides_[mutation::MutIdName(def.id)] = 0.0f;
        }
        mutationWeightOverrides_[mutName] = std::max(0.0f, weight);
        mutationChancePercent_ = 100;
    }

    nlohmann::json Engine::MutationWeightConfigJson() const {
        std::lock_guard lock(mx_);
        nlohmann::json rows = nlohmann::json::array();
        for (const auto& def : mutation::MutationCatalog()) {
            if (!def.showInConfig) {
                continue;
            }
            const char* name = mutation::MutIdName(def.id);
            float over = -1.0f;
            auto it = mutationWeightOverrides_.find(name);
            if (it != mutationWeightOverrides_.end()) {
                over = it->second;
            }
            rows.push_back({
                { "id", name },
                { "label", def.label.empty() ? name : def.label },
                { "group", def.group },
                { "defaultWeight", def.weight },
                { "weight", over },
                { "minTier", def.minTier },
                { "onSuccess", def.onSuccess },
                { "onFail", def.onFail },
            });
        }
        return rows;
    }

    void Engine::ResetAll() {
        std::vector<RE::Actor*> guests;
        {
            std::lock_guard lock(mx_);
            for (const auto& [key, energy] : energyByKey_) {
                if (auto* actor = energy.inn.empty() ? nullptr : ActorFromKeyUnlocked(key)) {
                    guests.push_back(actor);
                }
            }
        }
        for (auto id : WipeState()) {
            game::CancelDepart(id);
            game::ReturnActorToNffHome(game::ActorByFormId(id));
        }
        game::ClearParked();
        // The next tick empties their slots.
        for (auto* actor : guests) {
            game::ReturnActorToNffHome(actor);
        }
        ApplyTrackSera();
        SyncRosterTrackUnlocked();
        SyncHaulReadyUnlocked();
    }

    void Engine::RevertForLoad() {
        game::RestoreWaitingOutfits({});
        game::RestoreWaitingEquips({});
        game::RestoreGearPins({});
        auto members = WipeState();
        for (auto id : members) {
            game::CancelDepart(id);
            // Parking turned AI off; the incoming save may not have them on a mission.
            // Do not relocate here: that finishes in a queued task, which runs after the load has
            // re-parked them and drops on-mission followers beside the player.
            if (auto* a = game::ActorByFormId(id)) {
                a->EnableAI(true);
            }
        }
        {
            std::lock_guard lock(mx_);
            revertedMembers_ = std::move(members);
        }
        game::ClearParked();
        ApplyTrackSera();
        SyncRosterTrackUnlocked();
        SyncHaulReadyUnlocked();
    }

    std::vector<std::uint32_t> Engine::WipeState() {
        std::vector<std::uint32_t> toReturn;
        {
            std::lock_guard lock(mx_);
            ReleaseDraftConsumablesUnlocked();
            for (auto& m : active_) {
                if (!m.completed) {
                    toReturn.insert(toReturn.end(), m.memberFormIds.begin(), m.memberFormIds.end());
                }
                // Return only pending packs; dispatched supplies are already spent.
                if (m.pending && !m.completed) {
                    ReturnConsumablesUnlocked(m.consumables);
                }
            }
            active_.clear();
            reports_.clear();
            injuries_.clear();
            offers_.clear();
            mutations_.clear();
            stats_ = {};
            orderRank_ = 0;
            successes_ = 0;
            adventureXp_ = 0;
            starterNpcId_ = 0;
            tutorialDone_ = false;
            tutorialStep_ = 0;
            nextRefreshDays_ = 0.0f;
            poolSeed_ = 1;
            nextMissionSeq_ = 1;
            trackSera_ = false;
            rosterTrackKeys_.clear();
            skillFocusByKey_.clear();
            charLevelProgressByKey_.clear();
            energyByKey_.clear();
            restTrip_.clear();
            restUntilDays_ = 0.0f;
            restMisses_ = 0;
            recipesFound_.clear();
            SyncRecipesUnlocked();
            portraitScope_.clear();
            // Keep mutationChancePercent_ — Config preference for testing.
            RefreshOffersUnlocked(true);
        }
        return toReturn;
    }

    std::string Engine::PortraitScope() const {
        std::lock_guard lock(mx_);
        return portraitScope_;
    }

    std::string Engine::EnsurePortraitScope() {
        std::lock_guard lock(mx_);
        if (!ValidPortraitScope(portraitScope_)) {
            portraitScope_ = MintPortraitScope();
        }
        return portraitScope_;
    }

    void Engine::SetTutorialDone(bool v) {
        std::lock_guard lock(mx_);
        tutorialDone_ = v;
        if (v) {
            if (tutorialStep_ < 10) {
                tutorialStep_ = 10;
            }
            RefreshOffersUnlocked(true);
        }
    }

    void Engine::SetTutorialStep(int step) {
        std::lock_guard lock(mx_);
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

    void Engine::SetStarterNpcId(std::uint32_t id) {
        {
            std::lock_guard lock(mx_);
            starterNpcId_ = id;
        }
        game::SyncBoardTalkToSera(id);
    }

    void Engine::ClearInjuryIfDueUnlocked() {
        const float now = NowDays();
        std::erase_if(injuries_, [&](const InjuryRecord& r) { return r.restUntilGameDays <= now; });
    }

    bool Engine::IsInjured(std::uint32_t formId) const {
        std::lock_guard lock(mx_);
        const float now = NowDays();
        for (const auto& r : injuries_) {
            if (r.formId == formId && r.restUntilGameDays > now) {
                return true;
            }
        }
        return false;
    }

    float Engine::InjuryRemainingHours(std::uint32_t formId) const {
        std::lock_guard lock(mx_);
        const float now = NowDays();
        for (const auto& r : injuries_) {
            if (r.formId == formId && r.restUntilGameDays > now) {
                return (r.restUntilGameDays - now) * 24.0f;
            }
        }
        return 0.0f;
    }

    float Engine::InjuryDone(std::uint32_t formId) const {
        std::lock_guard lock(mx_);
        const float now = NowDays();
        for (const auto& r : injuries_) {
            if (r.formId == formId && r.restUntilGameDays > now) {
                return r.days > 0.0f ? std::clamp(1.0f - (r.restUntilGameDays - now) / r.days, 0.0f, 1.0f) : 0.0f;
            }
        }
        return 0.0f;
    }

    bool Engine::HasUnclaimedLoot(std::uint32_t formId) const {
        std::lock_guard lock(mx_);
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

    void Engine::RefreshOffersUnlocked(bool force) {
        const float now = NowDays();
        if (!force && now < nextRefreshDays_ && !offers_.empty()) {
            return;
        }
        const int refreshes = RefreshesDue(now, nextRefreshDays_);
        poolSeed_ = static_cast<std::uint32_t>(now * 1000.0f) ^ static_cast<std::uint32_t>(successes_ * 97);
        if (poolSeed_ == 0) {
            poolSeed_ = 1;
        }
        // The R&R card stays up through refreshes, unless it was taken.
        if (restUntilDays_ <= now || std::ranges::contains(takenOffers_, "rest-" + restTrip_)) {
            restTrip_.clear();
        }
        takenOffers_.clear();
        offers_ = BuildPool(orderRank_, poolSeed_);
        nextRefreshDays_ = now + kRefreshDays;
        if (restTrip_.empty() && successes_ > 0) {
            std::vector<std::string> running;
            for (const auto& m : active_) {
                running.push_back(m.restId);
            }
            if (const auto* trip = RollRestTrip(poolSeed_, running, refreshes, restMisses_)) {
                logger::info("R&R card: {} (after {} refreshes without one)", trip->id, restMisses_ + refreshes - 1);
                restTrip_ = trip->id;
                restUntilDays_ = now + kRestOfferDays;
                restMisses_ = 0;
                Notify(std::format("R&R trip on the board for half a day: {}", trip->title));
            } else {
                restMisses_ += refreshes;
            }
        }
        PostRestUnlocked();
    }

    void Engine::PostRestUnlocked() {
        const auto* trip = FindRestTrip(restTrip_);
        if (!trip) {
            return;
        }
        auto offer = RestOffer(*trip);
        const auto here = [&](const MissionOffer& o) { return o.id == offer.id; };
        if (!std::ranges::contains(takenOffers_, offer.id) && std::ranges::none_of(offers_, here)) {
            offers_.insert(offers_.begin(), std::move(offer));
        }
    }

    void Engine::RefreshOffers(bool force) {
        std::lock_guard lock(mx_);
        RefreshOffersUnlocked(force);
    }

    bool Engine::TakeOfferUnlocked(const std::string& offerId) {
        if (std::erase_if(offers_, [&](const MissionOffer& o) { return o.id == offerId; }) == 0) {
            return false;
        }
        takenOffers_.push_back(offerId);
        return true;
    }

    void Engine::ReturnOfferUnlocked(const std::string& offerId) {
        // Not in takenOffers_: the board rerolled since it was staged, so the offer has expired.
        const auto taken = std::find(takenOffers_.begin(), takenOffers_.end(), offerId);
        if (taken == takenOffers_.end()) {
            return;
        }
        if (offerId.starts_with("rest-")) {
            takenOffers_.erase(taken);
            PostRestUnlocked();
            return;
        }
        const auto pool = BuildPool(orderRank_, poolSeed_ ? poolSeed_ : 1);
        const auto at = std::ranges::find_if(pool, [&](const MissionOffer& o) { return o.id == offerId; });
        if (at == pool.end()) {
            return;
        }
        takenOffers_.erase(taken);
        // Back in its old slot: before the first offer that comes after it in the pool.
        auto pos = offers_.end();
        for (auto it = std::next(at); it != pool.end() && pos == offers_.end(); ++it) {
            pos = std::ranges::find_if(offers_, [&](const MissionOffer& o) { return o.id == it->id; });
        }
        offers_.insert(pos, *at);
    }

    bool Engine::SkipOffer(const std::string& offerId) {
        std::lock_guard lock(mx_);
        if (!TakeOfferUnlocked(offerId)) {
            return false;
        }
        stats::Count(stats_, {}, "offersSkipped", NowDays());
        return true;
    }

    void Engine::CountStat(const std::string& followerKey, const std::string& name) {
        std::lock_guard lock(mx_);
        stats::Count(stats_, followerKey, name, NowDays());
    }

    void Engine::CountStat(std::uint32_t formId, const std::string& name) {
        std::lock_guard lock(mx_);
        CountStat(ActorKeyUnlocked(formId), name);
    }

    void Engine::CountPortraitSaved(const std::string& stem, bool importedPose) {
        std::lock_guard lock(mx_);
        std::string key;
        for (auto* a : game::EnumerateStoredFollowers()) {
            const auto ref = a ? model::RefOf(a) : model::FormRef{};
            if (!ref.empty() && ref.stem() == stem) {
                key = ref.key();
                break;
            }
        }
        CountStat(key, "portraitsSaved");
        if (importedPose) {
            CountStat(key, "boothCustomPosePhotos");
        }
    }

    stats::MissionRecord Engine::MissionRecordUnlocked(const ActiveMission& m, const char* outcome) const {
        stats::MissionRecord rec;
        rec.id = m.id;
        rec.title = m.title;
        rec.zone = m.zone;
        rec.family = FamilyName(m.family);
        rec.tier = m.tier;
        rec.difficulty = m.difficulty;
        rec.rarity = m.rarity;
        rec.tags = m.tags;
        rec.outcome = outcome;
        rec.chance = m.successChance;
        rec.started = m.startGameDays;
        rec.ended = NowDays();
        rec.delayHours = m.delayOutbound + m.delayWork + m.delayReturn;
        for (const auto& setback : { m.setbackOutbound, m.setbackWork, m.setbackReturn }) {
            if (!setback.empty()) {
                rec.setbacks.push_back(setback);
            }
        }
        rec.goldSpent = m.goldSpent;
        rec.orderLevel = orderRank_;
        rec.customTraitOdds = mutationChancePercent_ >= 0 || !mutationWeightOverrides_.empty();
        for (auto id : m.memberFormIds) {
            stats::MemberRecord mr;
            mr.key = ActorKeyUnlocked(id);
            mr.name = FollowerDisplayName(id);
            const auto* actor = game::ActorByFormId(id);
            mr.level = actor ? actor->GetLevel() : 0;
            mr.xp = 0.0f;
            rec.members.push_back(std::move(mr));
        }
        return rec;
    }

    bool Engine::FirstMissionUnlocked() const {
        // Every dispatched mission lands in stats_.missions when it ends (never pruned, backfilled for
        // old saves); one cancelled while still staged only counts missionsCancelled, so it keeps the cut.
        // Not reports_: cancels add one there, and it is capped.
        return active_.empty() && stats_.missions.empty() && successes_ == 0;
    }

    std::optional<MissionOffer> Engine::FindOfferUnlocked(const std::string& id) const {
        for (const auto& o : offers_) {
            if (o.id == id) {
                auto copy = o;
                if (copy.restId.empty() && FirstMissionUnlocked()) {
                    ApplyFirstMission(copy);
                }
                return copy;
            }
        }
        return std::nullopt;
    }

    ActiveMission* Engine::FindActiveUnlocked(const std::string& id) {
        for (auto& m : active_) {
            if (m.id == id) {
                return &m;
            }
        }
        return nullptr;
    }

    std::int32_t Engine::ChargeGold(const MissionOffer& offer, std::int32_t& goldSpentOut) {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player) {
            return -1;
        }
        const std::int32_t gold = std::max(0, offer.baseGold);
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

    std::string Engine::ActorKeyUnlocked(std::uint32_t formId) const {
        auto ref = model::RefOfRuntimeId(formId);
        return ref.empty() ? std::string{} : ref.key();
    }

    float Engine::TraitFactorUnlocked(std::uint32_t formId, const MissionOffer& offer) const {
        const auto key = ActorKeyUnlocked(formId);
        const auto it = key.empty() ? mutations_.followers.end() : mutations_.followers.find(key);
        const auto* st = it != mutations_.followers.end() ? &it->second : nullptr;
        return mutation::MemberPowerFactor(mutation::MemberScoreMod(st, offer.family, offer.tags, NowDays()));
    }

    nlohmann::json Engine::RosterAdjustmentsUnlocked(const MissionOffer& offer,
        const std::vector<std::uint32_t>& memberIds) const {
        constexpr std::size_t kTeamMax = 3;
        auto arr = nlohmann::json::array();
        const auto now = NowDays();
        const float teamBoon = TeamBoonUnlocked(memberIds);
        const auto cfg = CurrentScoring();
        for (auto* actor : game::EnumerateStoredFollowers()) {
            if (!actor) {
                continue;
            }
            const auto id = actor->GetFormID();
            const auto key = ActorKeyUnlocked(id);
            const auto it = key.empty() ? mutations_.followers.end() : mutations_.followers.find(key);
            const auto* st = it != mutations_.followers.end() ? &it->second : nullptr;
            const auto mod = mutation::MemberScoreMod(st, offer.family, offer.tags, now);

            auto traits = nlohmann::json::array();
            for (const auto& r : mod.reasons) {
                // Traits are discovered by talking: don't name one they haven't told the player about.
                const bool untold = st && r.id != mutation::MutId::None &&
                                    std::any_of(st->pendingTalks.begin(), st->pendingTalks.end(), [&](const auto& t) {
                                        return t.kind == mutation::TalkKind::Mutation && t.mutId == r.id;
                                    });
                const char* name = r.id == mutation::MutId::None ? "Withdrawal" : mutation::MutIdName(r.id);
                traits.push_back({ { "id", untold ? "Untold" : name }, { "mult", r.mult } });
            }

            // Once the team is full nobody else can join, so only its members have bonds that count.
            const bool onTeam = std::find(memberIds.begin(), memberIds.end(), id) != memberIds.end();
            auto bonds = nlohmann::json::array();
            float bondBonus = 0.0f;
            if (!key.empty() && (onTeam || memberIds.size() < kTeamMax)) {
                for (auto other : memberIds) {
                    const auto otherKey = other == id ? std::string{} : ActorKeyUnlocked(other);
                    const auto* edge = otherKey.empty() ? nullptr : mutations_.FindBond(key, otherKey);
                    const float bonus = edge ? mutation::BondPairBonus(*edge) : 0.0f;
                    if (bonus == 0.0f) {
                        continue;
                    }
                    bondBonus += bonus;
                    auto* otherActor = game::ActorByFormId(other);
                    const char* name = otherActor ? otherActor->GetDisplayFullName() : nullptr;
                    bonds.push_back({ { "name", name ? name : "" }, { "kind", mutation::RelKindName(edge->kind) },
                        { "level", std::max(1, edge->level) }, { "bonus", bonus } });
                }
            }
            const float drain = DrainForUnlocked(id, offer, std::max(teamBoon, TeamBoonUnlocked({ id })));
            const auto rested = energyByKey_.find(key);
            const float energy = rested != energyByKey_.end() ? rested->second.value : kFullEnergy;
            const float strain = drain > 0.0f ? Strain(energy, cfg->stamina) : 0.0f;
            arr.push_back({ { "formId", id }, { "traitMult", mutation::MemberPowerFactor(mod) },
                { "traits", std::move(traits) }, { "traitsCapped", mod.capped },
                { "bondMult", mutation::BondMultiplier(bondBonus) }, { "bonds", std::move(bonds) },
                { "drain", drain }, { "leaveDays", drain >= energy ? LeaveDays(drain - energy, cfg->stamina) : 0.0f },
                { "tiredInjury", StrainInjury(strain, cfg->stamina) },
                // Config's own mutation chance replaces this one too.
                { "tiredChange", mutationChancePercent_ >= 0 ? 0.0f : StrainChange(strain, cfg->stamina) } });
        }
        return arr;
    }

    MissionOffer Engine::OfferSnapshotFromActive(const ActiveMission& m) const {
        MissionOffer o;
        o.id = m.offerId;
        o.title = m.title;
        o.zone = m.zone;
        o.family = m.family;
        o.tier = m.tier;
        o.durationHours = m.workHours > 0.0f ? m.workHours : std::max(1.0f, m.durationHours);
        o.requirement = m.requirement;
        o.demands = m.demands;
        o.baseGold = m.baseGold;
        o.tags = m.tags;
        o.difficulty = m.difficulty;
        o.rarity = m.rarity;
        o.rewardTypes = m.rewardTypes;
        o.firstMission = m.firstMission;
        o.restId = m.restId;
        return o;
    }

    float Engine::ConsumablePowerForMember(const std::vector<StagedConsumable>& consumables,
        std::uint32_t memberFormId) const {
        for (const auto& c : consumables) {
            if (c.memberFormId == memberFormId) {
                return c.power;
            }
        }
        return 0.0f;
    }

    std::vector<StagedConsumable> Engine::DraftConsumablesForMembers(
        const std::vector<std::uint32_t>& memberIds) const {
        std::vector<StagedConsumable> out;
        for (auto id : memberIds) {
            auto it = draftConsumables_.find(id);
            if (it != draftConsumables_.end()) {
                out.push_back(it->second);
            }
        }
        return out;
    }

    void Engine::ReturnConsumablesUnlocked(std::vector<StagedConsumable>& items) {
        for (auto& item : items) {
            ReturnConsumableToPlayer(item);
        }
        items.clear();
    }

    void Engine::ReleaseDraftConsumablesUnlocked() {
        for (auto& [id, item] : draftConsumables_) {
            (void)id;
            ReturnConsumableToPlayer(item);
        }
        draftConsumables_.clear();
        draftOfferId_.clear();
    }

    void Engine::ReleaseDraftConsumables() {
        std::lock_guard lock(mx_);
        ReleaseDraftConsumablesUnlocked();
    }

    void Engine::PruneConsumablesToMembers(std::vector<StagedConsumable>& items,
        const std::vector<std::uint32_t>& memberIds, bool returnRemoved) {
        std::unordered_set<std::uint32_t> keep(memberIds.begin(), memberIds.end());
        std::vector<StagedConsumable> kept;
        kept.reserve(items.size());
        for (auto& item : items) {
            if (keep.contains(item.memberFormId)) {
                kept.push_back(std::move(item));
            } else if (returnRemoved) {
                ReturnConsumableToPlayer(item);
            }
        }
        items = std::move(kept);
    }

    nlohmann::json Engine::DraftConsumablesJson() const {
        std::lock_guard lock(mx_);
        nlohmann::json arr = nlohmann::json::array();
        for (const auto& [id, c] : draftConsumables_) {
            (void)id;
            arr.push_back(ConsumableJson(c));
        }
        return nlohmann::json{ { "offerId", draftOfferId_ }, { "items", std::move(arr) } };
    }

    nlohmann::json Engine::PreviewAgainstOfferUnlocked(const MissionOffer& offer,
        const std::vector<std::uint32_t>& memberIds, const std::vector<StagedConsumable>& consumables) {
        nlohmann::json j;
        if (!offer.restId.empty()) {
            auto packed = nlohmann::json::array();
            for (const auto& c : consumables) {
                if (std::ranges::contains(memberIds, c.memberFormId)) {
                    packed.push_back(ConsumableJson(c));
                }
            }
            return { { "offerId", offer.id }, { "restId", offer.restId }, { "firstMission", false },
                { "teamPower", 0.0f }, { "requirement", 0.0f }, { "requiredPower", 0.0f },
                { "successChance", memberIds.empty() ? 0.0f : 100.0f }, { "consumablePower", 0.0f },
                { "consumables", std::move(packed) }, { "workHours", offer.durationHours }, { "travelHours", 0.0f },
                { "durationHours", offer.durationHours }, { "demands", nlohmann::json::array() } };
        }
        std::vector<RE::Actor*> actors;
        std::vector<MemberPower> powers;
        std::vector<Kit> gear;
        float consumablePower = 0.0f;
        nlohmann::json consJson = nlohmann::json::array();
        for (auto id : memberIds) {
            auto* a = game::ActorByFormId(id);
            actors.push_back(a);
            auto mp = ScoreMember(a, offer.family, gear.emplace_back(game::MissionKit(a)));
            mp.consumable = ConsumablePowerForMember(consumables, id);
            mp.total = (mp.total + mp.consumable) * TraitFactorUnlocked(id, offer);
            consumablePower += mp.consumable;
            powers.push_back(mp);
        }
        for (const auto& c : consumables) {
            bool onTeam = false;
            for (auto id : memberIds) {
                if (id == c.memberFormId) {
                    onTeam = true;
                    break;
                }
            }
            if (!onTeam) {
                continue;
            }
            consJson.push_back(ConsumableJson(c));
        }
        float teamPower = TeamPower(powers);
        std::vector<std::string> keys;
        for (auto id : memberIds) {
            keys.push_back(ActorKeyUnlocked(id));
        }
        teamPower *= mutation::BondTeamMultiplier(mutations_, keys);
        const auto cfg = CurrentScoring();
        auto demands = nlohmann::json::array();
        int unmet = 0;
        for (const auto& d : offer.demands) {
            const bool met = DemandMet(actors, gear, d);
            unmet += met ? 0 : 1;
            demands.push_back({ { "label", d.label }, { "minimum", d.minimum }, { "met", met } });
        }
        const float requiredPower = RequiredPower(offer.requirement, unmet, cfg->team);
        // Empty roster is 0% — do not apply the SuccessChance floor (that is for underpowered teams).
        const float successChance = powers.empty() ? 0.0f : SuccessChance(teamPower, requiredPower, cfg->odds);
        // Offers already carry durationScale in their work hours; travel is scaled here.
        const float workHours = offer.durationHours;
        // The first mission is one hour all told, so no travel.
        const float travelHours = offer.firstMission
            ? 0.0f
            : game::RoundTripTravelHours(memberIds, offer.zone) * cfg->mission.durationScale;
        const float totalHours = workHours + travelHours;
        j["offerId"] = offer.id;
        j["firstMission"] = offer.firstMission;
        j["teamPower"] = teamPower;
        j["requirement"] = offer.requirement;
        j["requiredPower"] = requiredPower;
        j["successChance"] = successChance;
        j["consumablePower"] = consumablePower;
        j["consumables"] = std::move(consJson);
        j["workHours"] = workHours;
        j["travelHours"] = travelHours;
        j["durationHours"] = totalHours;
        j["demands"] = std::move(demands);
        j["energyBoon"] = offer.firstMission ? 0.0f : TeamBoonUnlocked(memberIds);
        return j;
    }

    nlohmann::json Engine::PreviewTeamUnlocked(const std::string& offerId, const std::vector<std::uint32_t>& memberIds) {
        nlohmann::json j;
        const auto offer = FindOfferUnlocked(offerId);
        if (!offer) {
            j["error"] = "unknown offer";
            return j;
        }
        // Offer switch: drop draft escrow for a different contract.
        if (!draftOfferId_.empty() && draftOfferId_ != offerId) {
            ReleaseDraftConsumablesUnlocked();
        }
        draftOfferId_ = offerId;
        j = PreviewAgainstOfferUnlocked(*offer, memberIds, DraftConsumablesForMembers(memberIds));
        j["roster"] = RosterAdjustmentsUnlocked(*offer, memberIds);
        return j;
    }

    nlohmann::json Engine::PreviewPendingUnlocked(const std::string& missionId,
        const std::vector<std::uint32_t>& memberIds) {
        nlohmann::json j;
        auto* m = FindActiveUnlocked(missionId);
        if (!m || !m->pending || m->completed) {
            j["error"] = "not a pending mission";
            return j;
        }
        const auto offer = OfferSnapshotFromActive(*m);
        j = PreviewAgainstOfferUnlocked(offer, memberIds, m->consumables);
        j["roster"] = RosterAdjustmentsUnlocked(offer, memberIds);
        return j;
    }

    nlohmann::json Engine::PreviewTeam(const std::string& offerId, const std::vector<std::uint32_t>& memberIds) {
        std::lock_guard lock(mx_);
        SyncCursesUnlocked();
        return PreviewTeamUnlocked(offerId, memberIds);
    }

    nlohmann::json Engine::PreviewPending(const std::string& missionId, const std::vector<std::uint32_t>& memberIds) {
        std::lock_guard lock(mx_);
        SyncCursesUnlocked();
        return PreviewPendingUnlocked(missionId, memberIds);
    }

    std::string Engine::StartMission(const std::string& offerId, const std::vector<std::uint32_t>& memberIds) {
        auto unique = DedupeIds(memberIds);
        {
            std::lock_guard lock(mx_);
            if (!tutorialDone_) {
                return "Complete the tutorial first";
            }
            if (active_.size() >= 3) {
                return "Already have 3 missions running";
            }
            if (unique.empty() || unique.size() > 3) {
                return "Select 1 to 3 followers";
            }
            const auto offer = FindOfferUnlocked(offerId);
            if (!offer) {
                return "Mission not available";
            }
            for (auto id : unique) {
                if (auto why = MemberBlockUnlocked(id, {}, !offer->restId.empty()); !why.empty()) {
                    return why;
                }
            }

            auto preview = PreviewTeamUnlocked(offerId, unique);
            const float totalHours = preview.value("durationHours", offer->durationHours);
            ActiveMission staged;
            staged.id = std::format("m-{}", nextMissionSeq_++);
            staged.offerId = offer->id;
            staged.title = offer->title;
            staged.family = offer->family;
            staged.tier = offer->tier;
            staged.tags = offer->tags;
            staged.difficulty = offer->difficulty;
            staged.rarity = offer->rarity;
            staged.rewardTypes = offer->rewardTypes;
            staged.zone = offer->zone;
            staged.requirement = offer->requirement;
            staged.workHours = offer->durationHours;
            staged.baseGold = offer->baseGold;
            staged.demands = offer->demands;
            staged.firstMission = offer->firstMission;
            staged.restId = offer->restId;
            staged.memberFormIds = unique;
            // Clock + gold charge start on Dispatch (ActivatePendingMissions); keep duration for then.
            staged.durationHours = totalHours;
            staged.oneWayHours = std::max(0.0f, (totalHours - staged.workHours) * 0.5f);
            staged.startGameDays = 0.0f;
            staged.endGameDays = 0.0f;
            staged.pending = true;
            staged.successChance = preview.value("successChance", 50.0f);
            staged.goldSpent = 0;
            // Move matching draft escrow onto the pending mission; return leftovers.
            staged.consumables = DraftConsumablesForMembers(unique);
            for (const auto& c : staged.consumables) {
                draftConsumables_.erase(c.memberFormId);
            }
            ReleaseDraftConsumablesUnlocked();

            active_.push_back(staged);
            TakeOfferUnlocked(offerId);
            if (tutorialStep_ == 20) {
                tutorialStep_ = 30;
            }
        }
        return "ok";
    }

    void Engine::RefreshPendingOddsUnlocked() {
        for (auto& m : active_) {
            if (!m.pending || m.completed || m.memberFormIds.empty() ||
                std::ranges::any_of(m.memberFormIds, [](auto id) { return !game::ActorByFormId(id); })) {
                continue;
            }
            const auto preview =
                PreviewAgainstOfferUnlocked(OfferSnapshotFromActive(m), m.memberFormIds, m.consumables);
            m.successChance = preview.value("successChance", m.successChance);
        }
    }

    void Engine::RefreshPendingOdds() {
        std::lock_guard lock(mx_);
        RefreshPendingOddsUnlocked();
    }

    void Engine::ReloadScoring() {
        std::vector<std::string> warnings;
        LoadScoringFile(portrait::GameDir() / "Data" / "SKSE" / "Plugins" / "NFFAdventures" / "scoring.json",
            warnings);
        for (const auto& w : warnings) {
            logger::warn("scoring.json: {}", w);
        }
        const auto cfg = CurrentScoring();
        std::lock_guard lock(mx_);
        for (auto& offer : offers_) {
            if (offer.restId.empty()) {
                offer.requirement = RequirementFor(offer.tier, offer.difficulty, cfg->mission);
            }
        }
        // Staged missions too; dispatched ones keep the odds they left with.
        for (auto& m : active_) {
            if (m.pending && !m.completed && m.restId.empty()) {
                m.requirement = RequirementFor(m.tier, m.difficulty, cfg->mission);
                if (m.firstMission) {
                    m.requirement = std::round(m.requirement * kFirstMissionPowerFactor);
                }
            }
        }
        game::RefreshGearSets();
    }

    std::string Engine::UpdatePendingMissionUnlocked(const std::string& missionId,
        const std::vector<std::uint32_t>& memberIds) {
        auto unique = DedupeIds(memberIds);
        if (unique.empty() || unique.size() > 3) {
            return "Select 1 to 3 followers";
        }
        auto* m = FindActiveUnlocked(missionId);
        if (!m || !m->pending || m->completed) {
            return "Not a pending mission";
        }
        for (auto id : unique) {
            if (auto why = MemberBlockUnlocked(id, m->id, !m->restId.empty()); !why.empty()) {
                return why;
            }
        }

        PruneConsumablesToMembers(m->consumables, unique, true);
        auto preview = PreviewAgainstOfferUnlocked(OfferSnapshotFromActive(*m), unique, m->consumables);
        m->memberFormIds = unique;
        m->durationHours = preview.value("durationHours", m->workHours);
        m->oneWayHours = std::max(0.0f, (m->durationHours - m->workHours) * 0.5f);
        m->successChance = preview.value("successChance", m->successChance);
        return "ok";
    }

    std::string Engine::UpdatePendingMission(const std::string& missionId,
        const std::vector<std::uint32_t>& memberIds) {
        std::lock_guard lock(mx_);
        return UpdatePendingMissionUnlocked(missionId, memberIds);
    }

    bool Engine::AwayUnlocked(std::uint32_t formId) const {
        return formId != 0 && std::ranges::any_of(active_, [formId](const ActiveMission& m) {
            return !m.completed && !m.pending && std::ranges::contains(m.memberFormIds, formId);
        });
    }

    std::string Engine::MemberBlockUnlocked(std::uint32_t formId, const std::string& exceptMission,
        bool onTrip) const {
        auto* a = game::ActorByFormId(formId);
        if (!a || !game::IsNffFollower(a)) {
            return "Invalid follower";
        }
        if (game::IsInPlayerParty(a)) {
            return "Dismiss followers from your party first";
        }
        const float now = NowDays();
        if (std::ranges::any_of(injuries_,
                [&](const InjuryRecord& r) { return r.formId == formId && r.restUntilGameDays > now; })) {
            return "A follower is still resting";
        }
        if (const auto it = energyByKey_.find(ActorKeyUnlocked(formId));
            !onTrip && it != energyByKey_.end() && it->second.OnLeave(now)) {
            return "A follower is on leave";
        }
        for (const auto& m : active_) {
            if (m.id == exceptMission || !std::ranges::contains(m.memberFormIds, formId)) {
                continue;
            }
            if (!m.completed) {
                return "Follower already on a mission";
            }
            if (m.success && !m.claimed) {
                return "Claim prior rewards before sending again";
            }
        }
        return {};
    }

    float Engine::TeamBoonUnlocked(const std::vector<std::uint32_t>& memberIds) const {
        float best = 0.0f;
        for (auto id : memberIds) {
            if (const auto it = energyByKey_.find(ActorKeyUnlocked(id)); it != energyByKey_.end()) {
                best = std::max(best, it->second.Boon());
            }
        }
        return best;
    }

    float Engine::DrainForUnlocked(std::uint32_t formId, const MissionOffer& offer, float boonPercent) const {
        auto* actor = game::ActorByFormId(formId);
        auto* av = actor ? actor->AsActorValueOwner() : nullptr;
        if (!av || offer.firstMission || !offer.restId.empty()) {
            return 0.0f;
        }
        const float drain = MissionDrain(offer.tier, offer.difficulty,
            av->GetPermanentActorValue(RE::ActorValue::kStamina), CurrentScoring()->stamina);
        return WithBoon(drain, boonPercent);
    }

    Engine::EnergyView Engine::EnergyOf(std::uint32_t formId) const {
        std::lock_guard lock(mx_);
        EnergyView view;
        const auto it = energyByKey_.find(ActorKeyUnlocked(formId));
        if (it == energyByKey_.end()) {
            return view;
        }
        const float now = NowDays();
        view.value = it->second.value;
        view.boonPercent = it->second.Boon();
        view.boonMissions = it->second.boonMissions;
        view.tired = Strain(view.value, CurrentScoring()->stamina) > 0.0f;
        // Out on a trip, the rest of their leave only counts if they are called home early.
        if (it->second.OnLeave(now) && !AwayUnlocked(formId)) {
            view.leaveHours = (it->second.leaveUntil - now) * 24.0f;
            const float days = it->second.leaveDays > 0.0f ? it->second.leaveDays : CurrentScoring()->stamina.leaveDays;
            const float total = std::max(days * 24.0f, 1.0f);
            view.leaveDone = std::clamp(1.0f - view.leaveHours / total, 0.0f, 1.0f);
            const auto* inn = FindInn(it->second.inn);
            view.leaveAt = inn ? inn->name : "home";
        }
        return view;
    }

    std::string Engine::BeginLeaveUnlocked(std::uint32_t formId, const std::string& key, Energy& energy,
        float endedDays, float days) {
        const float now = NowDays();
        energy.inn.clear();
        energy.leaveDays = days;
        energy.leaveUntil = endedDays + days;
        energy.round = false;
        CountStat(key, "vacations");
        if (!energy.OnLeave(now)) {
            // Slept through all of it.
            energy.value = kFullEnergy;
            energy.leaveUntil = energy.leaveDays = 0.0f;
            return {};
        }
        auto* actor = game::ActorByFormId(formId);
        std::string where = "home";
        // Sera stays where hauls get settled.
        if (actor && formId != starterNpcId_ && !game::IsInPlayerParty(actor)) {
            std::map<std::string, int> guests;
            std::map<std::string, int> company;
            for (const auto& [other, e] : energyByKey_) {
                if (other == key || e.inn.empty()) {
                    continue;
                }
                ++guests[e.inn];
                // Someone whose leave is over is only there until nobody watches.
                if (e.OnLeave(now)) {
                    company[e.inn] += mutation::LeaveCompany(mutations_.FindBond(key, other));
                }
            }
            std::uint32_t seed = static_cast<std::uint32_t>(now * 1e4f);
            for (unsigned char c : key) {
                seed = seed * 131u + c;
            }
            std::mt19937 rng(seed);
            const auto* avoid = game::PlayerInn();
            const auto* inn = PickInn(guests, company, avoid ? avoid->id : "", rng);
            if (inn && game::SendToInn(actor, *inn)) {
                energy.inn = inn->id;
                where = inn->name;
            }
        }
        logger::info("Leave: {} worn out, until day {:.2f} at {}", key, energy.leaveUntil, where);
        return where;
    }

    void Engine::EndLeaveUnlocked(const std::string& key, Energy& energy) {
        energy.value = kFullEnergy;
        energy.leaveUntil = energy.leaveDays = 0.0f;
        energy.round = false;
        auto* actor = ActorFromKeyUnlocked(key);
        if (const char* name = actor ? actor->GetDisplayFullName() : nullptr; name && name[0]) {
            Notify(std::format("{} is rested and back from leave", name));
        }
        logger::info("Leave: {} is over", key);
    }

    bool Engine::BuyRound(RE::Actor* guest) {
        if (!guest) {
            return false;
        }
        std::lock_guard lock(mx_);
        const auto key = ActorKeyUnlocked(guest->GetFormID());
        const auto it = energyByKey_.find(key);
        const float now = NowDays();
        // Also when a save kept the dialogue option longer than the leave.
        if (it == energyByKey_.end() || !it->second.OnLeave(now) || it->second.inn.empty() || it->second.round) {
            game::SetWantsRound(guest, false);
            return false;
        }
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player || player->GetGoldAmount() < kRoundGold) {
            return false;
        }
        player->RemoveItem(RE::TESForm::LookupByID<RE::TESBoundObject>(0xF), kRoundGold, RE::ITEM_REMOVE_REASON::kRemove,
            nullptr, nullptr);
        auto& energy = it->second;
        energy.round = true;
        energy.leaveUntil = std::max(now, energy.leaveUntil - kRoundDays);
        game::SetWantsRound(guest, false);
        CountStat(key, "roundsBought");
        logger::info("Leave: a round for {}, now until day {:.2f}", key, energy.leaveUntil);
        const char* name = guest->GetDisplayFullName();
        Notify(std::format("{} will be back a day sooner", name && name[0] ? name : "Your follower"));
        return true;
    }

    void Engine::TickEnergyUnlocked() {
        const float now = NowDays();
        const auto cfg = CurrentScoring();
        std::vector<game::InnGuest> guests;
        std::vector<std::uint32_t> happy;
        for (auto& [key, energy] : energyByKey_) {
            auto* actor = ActorFromKeyUnlocked(key);
            if (actor && energy.Boon() > 0.0f) {
                happy.push_back(actor->GetFormID());
            }
            const bool inParty = actor && game::IsInPlayerParty(actor);
            const auto id = actor ? actor->GetFormID() : 0u;
            const bool away = AwayUnlocked(id);
            if (energy.leaveUntil > 0.0f) {
                energy.updatedDays = now;
                // Away means on a trip: that gives them their energy back itself.
                if (!away && !energy.OnLeave(now)) {
                    EndLeaveUnlocked(key, energy);
                }
            } else {
                PassTime(energy, now, actor && !inParty && !away && !game::IsOnLotdDig(actor), cfg->stamina);
            }
            if (energy.inn.empty()) {
                continue;
            }
            if (inParty || away) {
                energy.inn.clear();  // they left with someone
            } else if (energy.leaveUntil <= 0.0f && actor && !actor->Is3DLoaded()) {
                // Leave is over: home, but never out from under the player's eyes. Without an NFF home a return
                // would drop them next to the player, so they only check out and their own packages take over.
                energy.inn.clear();
                if (game::NffHomeAnchor(actor)) {
                    game::BeginMissionReturn({ id });
                } else {
                    logger::info("Leave: {} has no NFF home, checks out where they are", key);
                }
            } else if (const auto* inn = FindInn(energy.inn); inn && actor) {
                guests.push_back({ id, inn, energy.OnLeave(now) && !energy.round });
            }
        }
        std::erase_if(energyByKey_, [](const auto& row) { return row.second.Forgettable(); });
        game::SyncInnGuests(guests);
        game::SyncHappyFaces(happy);
    }

    std::string Engine::DebugSetEnergy(std::uint32_t formId, float percent) {
        std::lock_guard lock(mx_);
        const auto key = ActorKeyUnlocked(formId);
        if (key.empty()) {
            return "Invalid follower";
        }
        if (auto why = MemberBlockUnlocked(formId, {}, false); !why.empty()) {
            return why;
        }
        auto& energy = energyByKey_[key];
        energy.value = std::clamp(percent, 0.0f, kFullEnergy);
        energy.updatedDays = NowDays();
        if (energy.value <= 0.0f) {
            BeginLeaveUnlocked(formId, key, energy, NowDays(), LeaveDays(0.0f, CurrentScoring()->stamina));
        }
        return "ok";
    }

    std::string Engine::DebugEndLeave() {
        std::lock_guard lock(mx_);
        int n = 0;
        for (auto& [_, energy] : energyByKey_) {
            if (energy.leaveUntil > 0.0f) {
                energy.leaveUntil = std::min(energy.leaveUntil, NowDays());
                ++n;
            }
        }
        return n ? "ok" : "Nobody is on leave";
    }

    std::string Engine::DebugPostRest() {
        std::lock_guard lock(mx_);
        const auto trips = RestTrips();
        std::size_t next = 0;
        for (std::size_t i = 0; i < trips.size(); ++i) {
            if (restTrip_ == trips[i].id) {
                next = (i + 1) % trips.size();
            }
        }
        const std::string tripId = trips[next].id;
        std::erase_if(offers_, [](const MissionOffer& o) { return !o.restId.empty(); });
        std::erase(takenOffers_, "rest-" + tripId);
        restTrip_ = tripId;
        restUntilDays_ = NowDays() + kRestOfferDays;
        PostRestUnlocked();
        return "ok";
    }

    bool Engine::RecipesMissing() const {
        std::lock_guard lock(mx_);
        return std::ranges::any_of(mutation::CureCatalog(), [&](const mutation::CureDef& c) {
            return c.recipeSlot >= 0 && !std::ranges::contains(recipesFound_, c.recipeSlot);
        });
    }

    void Engine::SyncCursesUnlocked() {
        std::map<std::string, RE::Actor*> who;
        for (auto* actor : game::EnumerateStoredFollowers()) {
            who.emplace(ActorKeyUnlocked(actor->GetFormID()), actor);
        }
        // Also those NFF no longer lists.
        for (const auto& [key, st] : mutations_.followers) {
            if (st.Has(mutation::MutId::CursedTrophy) && !who.contains(key)) {
                who.emplace(key, ActorFromKeyUnlocked(key));
            }
        }
        bool changed = false;
        for (const auto& [key, actor] : who) {
            if (!mutation::SyncCursedWeapon(actor, mutations_, key)) {
                continue;
            }
            changed = true;
            const bool cursed = mutations_.followers[key].Has(mutation::MutId::CursedTrophy);
            if (cursed) {
                CountStat(key, "cursesPassedOn");
            }
            const char* name = actor->GetDisplayFullName();
            mutations_.PushHistory({ NowDays(), NowGameTimestamp(), "", true, name && name[0] ? name : key, key, "mut",
                cursed ? "CursedTrophy" : "CursedTrophy lifted" });
        }
        if (changed) {
            SyncTalkTrackUnlocked();
        }
    }

    void Engine::SyncRecipesUnlocked() {
        for (int slot = 0; slot < mutation::kMaxCureSlots; ++slot) {
            game::SetRecipeKnown(mutation::CureGlobalId(slot), std::ranges::contains(recipesFound_, slot));
        }
    }

    nlohmann::json Engine::CureRowsUnlocked(std::uint32_t memberFormId) const {
        auto rows = nlohmann::json::array();
        const auto it = mutations_.followers.find(ActorKeyUnlocked(memberFormId));
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* data = RE::TESDataHandler::GetSingleton();
        if (it == mutations_.followers.end() || !player || !data) {
            return rows;
        }
        const auto carried = player->GetInventoryCounts([](RE::TESBoundObject& o) { return o.IsMagicItem(); });
        auto missing = nlohmann::json::array();
        for (auto id : it->second.muts) {
            if (!it->second.HasTold(id)) {
                continue;
            }
            for (const auto& cure : mutation::CureCatalog()) {
                // Not LookupForm<TESBoundObject>: it wants an exact form type, so a base class never matches.
                auto* found = std::ranges::contains(cure.removes, id) ? data->LookupForm(cure.localId, cure.plugin)
                                                                      : nullptr;
                auto* form = found ? found->As<RE::TESBoundObject>() : nullptr;
                if (!form) {
                    continue;
                }
                const auto have = carried.find(form);
                const int count = have != carried.end() ? have->second : 0;
                const char* name = form->GetName();
                nlohmann::json row{ { "name", name && name[0] ? name : cure.name.c_str() },
                    { "kind", ConsumableKindName(form) }, { "count", count }, { "formId", form->GetFormID() },
                    { "plugin", cure.plugin }, { "localId", cure.localId },
                    { "treatMut", mutation::MutIdName(id) },
                    { "recipeMissing",
                        cure.recipeSlot >= 0 && !std::ranges::contains(recipesFound_, cure.recipeSlot) } };
                (count > 0 ? rows : missing).push_back(std::move(row));
            }
        }
        rows.insert(rows.end(), missing.begin(), missing.end());
        return rows;
    }

    std::string Engine::PackCureUnlocked(RE::TESForm* form, std::uint32_t memberFormId, const std::string& treatMut,
        StagedConsumable& out) const {
        const auto id = mutation::MutIdFromName(treatMut);
        const auto it = mutations_.followers.find(ActorKeyUnlocked(memberFormId));
        if (id == mutation::MutId::None || it == mutations_.followers.end() || !it->second.HasTold(id)) {
            return "They have nothing that cures";
        }
        const auto ref = model::RefOf(form);
        if (!mutation::FindCure(ref.plugin, ref.localId, id)) {
            return "That won't cure it";
        }
        if (!FillStagedConsumable(form, memberFormId, Family::Social, {}, out)) {
            return "Could not pack that item";
        }
        out.treatMut = mutation::MutIdName(id);
        out.quality = out.appropriateness = out.power = 0.0f;
        return "ok";
    }

    nlohmann::json Engine::ListPlayerConsumables(const std::string& offerId, const std::string& missionId,
        std::uint32_t memberFormId) {
        std::lock_guard lock(mx_);
        if (!missionId.empty()) {
            auto* m = FindActiveUnlocked(missionId);
            if (!m || !m->pending || m->completed) {
                return nlohmann::json::array();
            }
            return m->restId.empty() ? PlayerConsumablesJson(m->family, m->demands) : CureRowsUnlocked(memberFormId);
        }
        const auto offer = FindOfferUnlocked(offerId);
        if (!offer) {
            return nlohmann::json::array();
        }
        return offer->restId.empty() ? PlayerConsumablesJson(offer->family, offer->demands)
                                     : CureRowsUnlocked(memberFormId);
    }

    std::string Engine::SetConsumable(const std::string& offerId, const std::string& missionId,
        std::uint32_t memberFormId, const std::string& plugin, std::uint32_t localId,
        std::uint32_t formId, const std::string& treatMut) {
        std::lock_guard lock(mx_);
        if (memberFormId == 0 || (formId == 0 && (plugin.empty() || localId == 0))) {
            return "Invalid consumable";
        }
        RE::TESForm* form = formId ? RE::TESForm::LookupByID(formId) : nullptr;
        if (!form && !plugin.empty() && localId != 0) {
            model::FormRef ref;
            ref.plugin = plugin;
            ref.localId = localId & 0xFFFFFFu;
            form = model::Resolve(ref);
        }
        if (!IsPackableConsumable(form)) {
            return "That item cannot be packed";
        }

        if (!missionId.empty()) {
            auto* m = FindActiveUnlocked(missionId);
            if (!m || !m->pending || m->completed) {
                return "Not a pending mission";
            }
            bool onTeam = false;
            for (auto id : m->memberFormIds) {
                if (id == memberFormId) {
                    onTeam = true;
                    break;
                }
            }
            if (!onTeam) {
                return "Follower is not on this team";
            }
            StagedConsumable staged;
            if (!m->restId.empty()) {
                if (auto why = PackCureUnlocked(form, memberFormId, treatMut, staged); why != "ok") {
                    return why;
                }
            } else if (!FillStagedConsumable(form, memberFormId, m->family, m->demands, staged)) {
                return "Could not pack that item";
            }
            if (!TakeConsumableFromPlayer(form)) {
                return "You do not have that item";
            }
            for (auto it = m->consumables.begin(); it != m->consumables.end(); ++it) {
                if (it->memberFormId == memberFormId) {
                    ReturnConsumableToPlayer(*it);
                    m->consumables.erase(it);
                    break;
                }
            }
            m->consumables.push_back(std::move(staged));
            auto preview = PreviewAgainstOfferUnlocked(OfferSnapshotFromActive(*m), m->memberFormIds, m->consumables);
            m->successChance = preview.value("successChance", m->successChance);
            return "ok";
        }

        const auto offer = FindOfferUnlocked(offerId);
        if (!offer) {
            return "Mission not available";
        }
        if (!draftOfferId_.empty() && draftOfferId_ != offerId) {
            ReleaseDraftConsumablesUnlocked();
        }
        draftOfferId_ = offerId;
        StagedConsumable staged;
        if (!offer->restId.empty()) {
            if (auto why = PackCureUnlocked(form, memberFormId, treatMut, staged); why != "ok") {
                return why;
            }
        } else if (!FillStagedConsumable(form, memberFormId, offer->family, offer->demands, staged)) {
            return "Could not pack that item";
        }
        if (!TakeConsumableFromPlayer(form)) {
            return "You do not have that item";
        }
        auto old = draftConsumables_.find(memberFormId);
        if (old != draftConsumables_.end()) {
            ReturnConsumableToPlayer(old->second);
        }
        draftConsumables_[memberFormId] = std::move(staged);
        return "ok";
    }

    std::string Engine::ClearConsumable(const std::string& offerId, const std::string& missionId,
        std::uint32_t memberFormId) {
        std::lock_guard lock(mx_);
        if (memberFormId == 0) {
            return "Invalid follower";
        }
        if (!missionId.empty()) {
            auto* m = FindActiveUnlocked(missionId);
            if (!m || !m->pending || m->completed) {
                return "Not a pending mission";
            }
            for (auto it = m->consumables.begin(); it != m->consumables.end(); ++it) {
                if (it->memberFormId == memberFormId) {
                    ReturnConsumableToPlayer(*it);
                    m->consumables.erase(it);
                    auto preview =
                        PreviewAgainstOfferUnlocked(OfferSnapshotFromActive(*m), m->memberFormIds, m->consumables);
                    m->successChance = preview.value("successChance", m->successChance);
                    return "ok";
                }
            }
            return "ok";
        }
        if (!offerId.empty() && !draftOfferId_.empty() && draftOfferId_ != offerId) {
            return "ok";
        }
        auto it = draftConsumables_.find(memberFormId);
        if (it != draftConsumables_.end()) {
            ReturnConsumableToPlayer(it->second);
            draftConsumables_.erase(it);
        }
        if (draftConsumables_.empty()) {
            // Keep offer id so a later pack still scopes correctly.
        }
        return "ok";
    }

    void Engine::ActivatePendingMissionsUnlocked(
        std::vector<std::pair<std::vector<std::uint32_t>, std::string>>* outDeparts) {
        // Gear may have changed since they were staged; the odds are fixed from here on.
        RefreshPendingOddsUnlocked();
        // Reports show the portrait each member had when sent. ActiveRoot() would take mx_.
        if (!ValidPortraitScope(portraitScope_)) {
            portraitScope_ = MintPortraitScope();
        }
        const auto portraitRoot = portrait::ScopedRoot(portrait::Settings::Get().outputRoot, portraitScope_);
        const float now = NowDays();
        for (auto& m : active_) {
            if (!m.pending || m.completed) {
                continue;
            }
            float hours = m.durationHours;
            if (hours <= 0.0f && m.endGameDays > m.startGameDays) {
                hours = (m.endGameDays - m.startGameDays) * 24.0f;
            }
            if (hours <= 0.0f) {
                hours = 6.0f;
            }
            if (m.workHours <= 0.0f) {
                m.workHours = hours;
            }
            // Best-case total was work + 2*oneWay; recover one-way before baking delays.
            if (m.oneWayHours <= 0.0f) {
                m.oneWayHours = std::max(0.0f, (hours - m.workHours) * 0.5f);
            }

            std::uint32_t seed = static_cast<std::uint32_t>(now * 1e5f);
            for (unsigned char c : m.id) {
                seed = seed * 131u + c;
            }
            std::mt19937 rng(seed);
            // The first mission promises one hour, so it skips setbacks. R&R trips have none either.
            const auto roll = [&](float base, MissionPhase phase) {
                return m.firstMission || !m.restId.empty() ? PhaseDelayRoll{} : RollPhaseDelay(m.tier, base, phase, rng);
            };
            const auto outDelay = roll(m.oneWayHours, MissionPhase::Outbound);
            const auto workDelay = roll(m.workHours, MissionPhase::Working);
            const auto retDelay = roll(m.oneWayHours, MissionPhase::Returning);
            m.delayOutbound = outDelay.hours;
            m.delayWork = workDelay.hours;
            m.delayReturn = retDelay.hours;
            m.setbackOutbound = outDelay.label.empty() ? "" : std::string(outDelay.label);
            m.setbackWork = workDelay.label.empty() ? "" : std::string(workDelay.label);
            m.setbackReturn = retDelay.label.empty() ? "" : std::string(retDelay.label);

            PhaseClock clock;
            clock.oneWayHours = m.oneWayHours;
            clock.workHours = m.workHours;
            clock.delayOutbound = m.delayOutbound;
            clock.delayWork = m.delayWork;
            clock.delayReturn = m.delayReturn;
            hours = clock.ActualDurationHours();
            if (hours <= 0.0f) {
                hours = 6.0f;
            }
            m.durationHours = hours;
            m.startGameDays = now;
            m.endGameDays = now + hours / 24.0f;
            if (outDeparts) {
                outDeparts->emplace_back(m.memberFormIds, m.zone);
            }
            m.memberPortraitRevs.clear();
            m.memberDrain.clear();
            m.memberStrain.clear();
            if (!m.restId.empty()) {
                stats::Count(stats_, {}, "restGoldSpent", now, m.goldSpent);
            }
            const auto contract = OfferSnapshotFromActive(m);
            const float boon = TeamBoonUnlocked(m.memberFormIds);
            std::vector<Energy*> team;
            for (auto id : m.memberFormIds) {
                const auto key = ActorKeyUnlocked(id);
                const auto it = energyByKey_.find(key);
                auto* energy = it != energyByKey_.end() ? &it->second : nullptr;
                team.push_back(energy);
                const float drain = DrainForUnlocked(id, contract, boon);
                const float strain = energy && drain > 0.0f ? Strain(energy->value, CurrentScoring()->stamina) : 0.0f;
                if (strain > 0.0f) {
                    CountStat(key, "tiredMissions");
                }
                m.memberDrain.push_back(drain);
                m.memberStrain.push_back(strain);
                m.memberPortraitRevs.push_back(portrait::LatestRev(portraitRoot, portrait::StemForId(id)));
            }
            // Only a mission that costs energy uses up a boon: not the first one, a trip, or with energy turned off.
            if (boon > 0.0f && !m.firstMission && m.restId.empty() && CurrentScoring()->stamina.drainScale > 0.0f) {
                if (auto* giver = BoonGiver(team)) {
                    UseBoon(*giver);
                }
                stats::Count(stats_, {}, "boonMissions", now);
                logger::info("Boon: {} costs {:.0f}% less energy", m.id, boon);
            }
            m.pending = false;
        }
    }

    std::string Engine::ActivatePendingMissions() {
        std::vector<std::pair<std::vector<std::uint32_t>, std::string>> departs;
        {
            std::lock_guard lock(mx_);
            std::int32_t need = 0;
            for (const auto& m : active_) {
                if (!m.pending || m.completed) {
                    continue;
                }
                // Legacy pending already charged at Plan; new pending charge here.
                if (m.goldSpent <= 0) {
                    need += std::max(0, m.baseGold);
                }
            }
            auto* player = RE::PlayerCharacter::GetSingleton();
            if (need > 0 && (!player || player->GetGoldAmount() < need)) {
                return "Not enough gold";
            }
            for (auto& m : active_) {
                if (!m.pending || m.completed || m.goldSpent > 0) {
                    continue;
                }
                std::int32_t spent = 0;
                if (ChargeGold(OfferSnapshotFromActive(m), spent) < 0) {
                    return "Not enough gold";
                }
                m.goldSpent = spent;
            }
            // Never dispatch while mid Beast Form — revert first.
            mutation::RevertAllBeastForms(mutations_, [this](const std::string& key) -> RE::Actor* {
                return ActorFromKeyUnlocked(key);
            });
            ActivatePendingMissionsUnlocked(&departs);
        }
        for (const auto& [members, zone] : departs) {
            game::BeginMissionDepart(members, zone);
        }
        return "ok";
    }

    bool Engine::RomanceOkUnlocked(RE::Actor* a, RE::Actor* b, const std::string& keyA, const std::string& keyB) {
        // Attraction: opposite/same sex defaults allow both until we read TESNPC sex.
        if (!a || !b) {
            return true;
        }
        const auto likes = [](const mutation::FollowerState& st, RE::Actor* other) {
            const auto sex = other->GetActorBase() ? other->GetActorBase()->GetSex() : RE::SEX::kNone;
            return sex == RE::SEX::kMale ? st.attractionToMen : sex == RE::SEX::kFemale ? st.attractionToWomen : true;
        };
        return likes(mutations_.Ensure(keyA), b) && likes(mutations_.Ensure(keyB), a);
    }

    void Engine::AfterBondUnlocked(RE::Actor* a, RE::Actor* b, const std::string& keyA, const std::string& keyB,
        const mutation::BondBumpResult& bump, mutation::RelKind kindBefore, const std::string& title, bool success,
        std::mt19937& rng, stats::MissionRecord* record) {
        if (bump.kindChanged || bump.levelChanged) {
            if (record) {
                record->bonds.push_back(
                    { keyA, keyB, mutation::RelKindName(kindBefore), mutation::RelKindName(bump.kind), bump.level });
            }
            const auto nameOf = [](RE::Actor* actor, const std::string& key) {
                const char* name = actor && actor->GetActorBase() ? actor->GetActorBase()->GetName() : nullptr;
                return std::string(name ? name : key.c_str());
            };
            mutations_.PushHistory({ NowDays(), NowGameTimestamp(), title, success,
                std::format("{} + {}", nameOf(a, keyA), nameOf(b, keyB)), keyA, "bond",
                std::format("{} Lv{}", mutation::RelKindName(bump.kind), bump.level) });
        }
        if (bump.kindChanged && bump.kind == mutation::RelKind::Married) {
            mutation::GrantMarriageRings(a, b);
            for (const auto& key : { keyA, keyB }) {
                const auto variant = static_cast<std::uint8_t>(rng() & 1u);
                mutations_.Ensure(key).pendingTalks.push_back(
                    mutation::PendingTalk{ mutation::TalkKind::Marriage, mutation::MutId::None, variant });
            }
        }
    }

    std::string Engine::WarmBondsUnlocked(const ActiveMission& m, const std::vector<std::string>& keys,
        std::mt19937& rng) {
        using mutation::RelKind;
        struct Pair {
            std::size_t a = 0;
            std::size_t b = 0;
        };
        std::vector<Pair> pairs;
        for (std::size_t i = 0; i < keys.size(); ++i) {
            for (std::size_t j = i + 1; j < keys.size(); ++j) {
                if (!keys[i].empty() && !keys[j].empty()) {
                    pairs.push_back({ i, j });
                }
            }
        }
        const auto actor = [&](std::size_t i) { return game::ActorByFormId(m.memberFormIds[i]); };
        const auto willing = [&](const Pair& p) {
            return RomanceOkUnlocked(actor(p.a), actor(p.b), keys[p.a], keys[p.b]);
        };
        std::uniform_real_distribution<float> uni(0.0f, 1.0f);

        bool sparked = false;
        if (m.restId == kSparkTrip && uni(rng) < kSparkChance) {
            std::vector<Pair> open;
            std::ranges::copy_if(pairs, std::back_inserter(open), [&](const Pair& p) {
                return !mutation::InRomance(mutations_.FindBond(keys[p.a], keys[p.b])) && willing(p);
            });
            if (!open.empty()) {
                const auto p = open[rng() % open.size()];
                const auto* edge = mutations_.FindBond(keys[p.a], keys[p.b]);
                const auto before = edge ? edge->kind : RelKind::None;
                const auto bump = mutation::SparkRomance(mutations_, keys[p.a], keys[p.b]);
                AfterBondUnlocked(actor(p.a), actor(p.b), keys[p.a], keys[p.b], bump, before, m.title, true, rng, nullptr);
                stats::Count(stats_, {}, "tripRomances", NowDays());
                sparked = true;
            }
        }
        bool madeUp = false;
        bool inLove = false;
        for (const auto& p : pairs) {
            const auto* edge = mutations_.FindBond(keys[p.a], keys[p.b]);
            const auto before = edge ? edge->kind : RelKind::None;
            const auto bump = mutation::WarmBond(mutations_, keys[p.a], keys[p.b], kRestBond,
                willing(p) && uni(rng) < mutation::kRomanceChance);
            AfterBondUnlocked(actor(p.a), actor(p.b), keys[p.a], keys[p.b], bump, before, m.title, true, rng, nullptr);
            madeUp |= before == RelKind::Rival && bump.kindChanged;
            inLove |= bump.kindChanged && (bump.kind == RelKind::Lover || bump.kind == RelKind::Married);
        }
        // Hints only: who feels what is for the player to find out.
        return sparked ? "Two of them woke up holding hands, and neither has let go yet."
             : inLove  ? "Two of them took the long way home."
             : madeUp  ? "Two old rivals came back laughing at the same joke."
                       : "";
    }

    void Engine::CompleteMissionUnlocked(ActiveMission& m, bool success, bool forced) {
        if (m.completed) {
            return;
        }
        if (!m.restId.empty()) {
            CompleteRestUnlocked(m);
            return;
        }
        m.completed = true;
        m.success = success;
        m.recalled = false;

        // Whoever this wore out goes straight on leave; the others go home. Dated to when it ended, so what they
        // rested since then counts when the player slept through the return.
        std::vector<std::uint32_t> goingHome;
        std::vector<std::string> leaveAt(m.memberFormIds.size());
        const float ended = std::min(NowDays(), m.endGameDays);
        const auto stamina = CurrentScoring()->stamina;
        const auto strainOf = [&](std::size_t mi) { return mi < m.memberStrain.size() ? m.memberStrain[mi] : 0.0f; };
        // Failing hurts; being tired adds to that, and can hurt even when it went well.
        std::vector<bool> injured(m.memberFormIds.size());
        const float injuryDays = (12.0f + static_cast<float>(m.tier) * 8.0f) / 24.0f;
        std::mt19937 injuryRng(static_cast<std::uint32_t>(NowDays() * 10000));
        std::uniform_real_distribution<float> injuryRoll(0.0f, 1.0f);
        for (std::size_t mi = 0; mi < m.memberFormIds.size(); ++mi) {
            const auto id = m.memberFormIds[mi];
            injured[mi] = injuryRoll(injuryRng) < (success ? 0.0f : 0.25f + 0.08f * static_cast<float>(m.tier)) +
                                                      StrainInjury(strainOf(mi), stamina) / 100.0f;
            const auto key = ActorKeyUnlocked(id);
            const float drain = m.memberDrain.size() == m.memberFormIds.size() ? m.memberDrain[mi] : 0.0f;
            bool wornOut = false;
            if (!key.empty() && drain > 0.0f) {
                auto& energy = energyByKey_[key];
                if (const auto overdraft = SpendEnergy(energy, drain, ended)) {
                    wornOut = true;
                    // Hurt on top of worn out: they get over that at the inn, so it adds to the leave.
                    leaveAt[mi] = BeginLeaveUnlocked(id, key, energy, ended,
                        LeaveDays(*overdraft, stamina) + (injured[mi] ? injuryDays : 0.0f));
                    if (!energy.inn.empty()) {
                        continue;
                    }
                }
            }
            if (injured[mi] && !wornOut) {
                injuries_.push_back({ id, NowDays() + injuryDays, injuryDays });
            }
            goingHome.push_back(id);
        }
        game::BeginMissionReturn(goingHome);

        const std::vector<std::string>& tags = m.tags;

        // Filled in as the outcome is worked out below.
        auto record = MissionRecordUnlocked(m, success ? stats::kSuccess : stats::kFailure);
        record.forced = forced;
        record.supplies = static_cast<int>(m.consumables.size());
        for (std::size_t mi = 0; mi < injured.size(); ++mi) {
            record.members[mi].injured = injured[mi];
        }

        std::vector<std::string> keys;
        keys.reserve(m.memberFormIds.size());
        for (auto id : m.memberFormIds) {
            keys.push_back(ActorKeyUnlocked(id));
        }

        // Snapshot pending-talk depth before bonds/mutations so "wants talk" catches new reveals only.
        std::vector<std::size_t> talkCountBefore;
        talkCountBefore.reserve(m.memberFormIds.size());
        for (const auto& key : keys) {
            talkCountBefore.push_back(key.empty() ? 0 : mutations_.Ensure(key).pendingTalks.size());
        }

        // Bonds for every pair.
        std::mt19937 bondRng(static_cast<std::uint32_t>(NowDays() * 100000) ^ (m.tier * 17u));
        std::uniform_real_distribution<float> uni(0.0f, 1.0f);
        for (std::size_t i = 0; i < keys.size(); ++i) {
            if (keys[i].empty()) {
                continue;
            }
            for (std::size_t j = i + 1; j < keys.size(); ++j) {
                if (keys[j].empty()) {
                    continue;
                }
                auto* a = game::ActorByFormId(m.memberFormIds[i]);
                auto* b = game::ActorByFormId(m.memberFormIds[j]);
                const int lvlA = a ? a->GetLevel() : 1;
                const int lvlB = b ? b->GetLevel() : 1;
                const bool mentor = std::abs(lvlA - lvlB) >= 10;
                const float points = mutation::BondPointsForMission(success, mentor);

                const bool romance =
                    RomanceOkUnlocked(a, b, keys[i], keys[j]) && uni(bondRng) < mutation::kRomanceChance;
                const bool preferRival = uni(bondRng) < 0.12f;
                const auto* edge = mutations_.FindBond(keys[i], keys[j]);
                const auto kindBefore = edge ? edge->kind : mutation::RelKind::None;
                const auto bump = mutation::BumpBond(mutations_, keys[i], keys[j], points, romance,
                    preferRival);
                AfterBondUnlocked(a, b, keys[i], keys[j], bump, kindBefore, m.title, success, bondRng, &record);
            }
        }
        // Third-wheel jealousy: nick the couple's affinity.
        if (mutation::HasThirdWheel(mutations_, keys)) {
            for (std::size_t i = 0; i < 3; ++i) {
                for (std::size_t j = i + 1; j < 3; ++j) {
                    if (auto* e = mutations_.FindBond(keys[i], keys[j]); mutation::InRomance(e) && !e->locked) {
                        e->affinity -= 4.0f;
                    }
                }
            }
        }

        std::string cryptic;
        std::uint32_t seedBase = static_cast<std::uint32_t>(NowDays() * 10000) ^ static_cast<std::uint32_t>(m.tier * 31);
        for (std::size_t mi = 0; mi < m.memberFormIds.size(); ++mi) {
            const auto& key = keys[mi];
            if (key.empty()) {
                continue;
            }
            auto& st = mutations_.Ensure(key);
            // Silent Heavy/Gaunt heal toward baseline before any new roll this return.
            const bool bodyDecayed = st.DecayBodyTowardBaseline();
            mutation::RollContext ctx;
            ctx.family = m.family;
            ctx.tier = m.tier;
            ctx.success = success;
            ctx.offerTags = tags;
            ctx.rngSeed = seedBase + static_cast<std::uint32_t>(mi) * 97u;
            ctx.maxMuts = 2;
            ctx.cursedTaken = mutation::CursedTaken(mutations_);
            ctx.tiredChance = StrainChange(strainOf(mi), stamina) / 100.0f;
            if (mutationChancePercent_ >= 0) {
                ctx.anyChanceOverride = static_cast<float>(mutationChancePercent_) / 100.0f;
                // At 100%, also force the second-mut roll so testing overlays is fast.
                if (mutationChancePercent_ >= 100) {
                    ctx.secondChanceOverride = 1.0f;
                }
            }
            for (const auto& [name, w] : mutationWeightOverrides_) {
                const auto id = mutation::MutIdFromName(name);
                if (id != mutation::MutId::None) {
                    ctx.weightOverrides[id] = w;
                }
            }
            // Solo (one positive weight): skip the second mut so you get exactly that change.
            if (!ctx.weightOverrides.empty()) {
                int positive = 0;
                for (const auto& [_, w] : ctx.weightOverrides) {
                    if (w > 0.0f) {
                        ++positive;
                    }
                }
                if (positive == 1) {
                    ctx.maxMuts = 1;
                    ctx.secondChanceOverride = 0.0f;
                }
            }
            auto rolled = mutation::RollForFollower(st, ctx);
            for (auto id : rolled.applied) {
                record.members[mi].traits.emplace_back(mutation::MutIdName(id));
            }
            if (!rolled.reportFragment.empty() && cryptic.empty()) {
                cryptic = rolled.reportFragment;
            }

            // VampireReal + Sacrosanct: nightlife/undead successes can unlock the next hemomancy spell.
            bool hemoAdvanced = false;
            std::string hemoSpell;
            if (success && mutation::Deps().sacrosanct &&
                (st.Has(mutation::MutId::VampireReal) || st.Has(mutation::MutId::VampireCosmetic))) {
                hemoAdvanced = mutation::TryAdvanceHemomancy(st, success, tags,
                    seedBase + static_cast<std::uint32_t>(mi) * 131u + 17u, &hemoSpell);
                if (hemoAdvanced && cryptic.empty()) {
                    cryptic = "There's a copper tang when they pass.";
                }
            }

            // WereReal + Growl: wilderness successes can unlock the next Beastblood gift.
            bool beastAdvanced = false;
            std::string beastSpell;
            if (success && mutation::Deps().growl &&
                (st.Has(mutation::MutId::WereReal) || st.Has(mutation::MutId::WereCosmetic))) {
                beastAdvanced = mutation::TryAdvanceBeastblood(st, success, tags,
                    seedBase + static_cast<std::uint32_t>(mi) * 191u + 23u, &beastSpell);
                if (beastAdvanced && cryptic.empty()) {
                    cryptic = "There's a wild heat when they pass.";
                }
            }

            auto* actor = game::ActorByFormId(m.memberFormIds[mi]);
            if (bodyDecayed || !rolled.applied.empty() || hemoAdvanced || beastAdvanced) {
                mutation::ApplyFollower(actor, st);
            }
            if (!rolled.applied.empty()) {
                std::string detail;
                for (std::size_t k = 0; k < rolled.applied.size(); ++k) {
                    if (k) {
                        detail += ", ";
                    }
                    detail += mutation::MutIdName(rolled.applied[k]);
                }
                const char* who = actor && actor->GetDisplayFullName() ? actor->GetDisplayFullName() : key.c_str();
                mutations_.PushHistory({ NowDays(), NowGameTimestamp(), m.title, success, who, key, "mut", detail });
            }
            if (hemoAdvanced) {
                const char* who = actor && actor->GetDisplayFullName() ? actor->GetDisplayFullName() : key.c_str();
                mutations_.PushHistory({ NowDays(), NowGameTimestamp(), m.title, success, who, key, "hemomancy",
                    hemoSpell.empty() ? std::format("rank {}", st.vampHemomancyRank) : hemoSpell });
            }
            if (beastAdvanced) {
                const char* who = actor && actor->GetDisplayFullName() ? actor->GetDisplayFullName() : key.c_str();
                mutations_.PushHistory({ NowDays(), NowGameTimestamp(), m.title, success, who, key, "beastblood",
                    beastSpell.empty() ? std::format("rank {}", st.wereBeastbloodRank) : beastSpell });
            }
        }

        ReportEntry report;
        report.missionId = m.id;
        report.title = m.title;
        report.success = success;
        report.claimed = false;
        report.whenGameDays = NowDays();
        report.members = m.memberFormIds;
        report.adventureLevelBefore = orderRank_;
        report.adventureLevelAfter = orderRank_;
        CopyContractToReport(report, m);

        report.memberDetails.reserve(m.memberFormIds.size());
        for (std::size_t mi = 0; mi < m.memberFormIds.size(); ++mi) {
            const auto id = m.memberFormIds[mi];
            MemberReport mr;
            mr.formId = id;
            mr.name = FollowerDisplayName(id);
            CopyPortraitToReport(mr, m, mi);
            mr.leaveAt = leaveAt[mi];
            mr.injured = injured[mi];
            if (!mr.leaveAt.empty()) {
                Notify(mr.leaveAt == "home" ? std::format("{} is worn out and rests at home", mr.name)
                                            : std::format("{} is worn out, on leave at {}", mr.name, mr.leaveAt));
            } else if (mr.injured && success) {
                Notify(std::format("{} was too tired and got hurt", mr.name));
            }
            const auto& key = keys[mi];
            if (!key.empty()) {
                const auto& st = mutations_.Ensure(key);
                mr.wantsTalk = st.pendingTalks.size() > talkCountBefore[mi];
            }
            report.memberDetails.push_back(std::move(mr));
        }

        if (success) {
            // A win pays in full whatever the odds were: failing and getting nothing is the price of a long shot.
            constexpr float perf = 1.0f;
            auto types = m.rewardTypes;
            if (types.empty()) {
                types = { RewardType::Gold, RewardType::Collectables, RewardType::Smithing };
            }
            std::uint32_t haulSeed = 2166136261u;
            for (unsigned char c : m.id) {
                haulSeed ^= c;
                haulSeed *= 16777619u;
            }
            haulSeed ^= static_cast<std::uint32_t>(NowDays() * 100000.0f);
            haulSeed ^= successes_ * 2654435761u;
            if (!m.memberFormIds.empty()) {
                haulSeed ^= m.memberFormIds.front();
            }
            game::BuildHaul(m.tier, m.rarity > 0 ? m.rarity : m.tier, types, perf, m.family, m, haulSeed);
            // Every alchemy contract teaches a cure recipe until they are all known.
            if (std::ranges::contains(types, RewardType::Alchemy)) {
                std::vector<mutation::MutId> told;
                for (const auto& [_, st] : mutations_.followers) {
                    std::ranges::copy_if(st.muts, std::back_inserter(told), [&](auto id) { return st.HasTold(id); });
                }
                if (const int slot = PickRecipe(mutation::CureCatalog(), recipesFound_, told, haulSeed); slot >= 0) {
                    recipesFound_.push_back(slot);
                    SyncRecipesUnlocked();
                    m.loot.push_back({ mutation::kCurePlugin, mutation::CureNoteId(slot), 1, "Recipe" });
                    stats::Count(stats_, {}, "recipesFound", NowDays());
                    logger::info("Recipe slot {} found", slot);
                }
            }
            const auto goldBeforeGambling = m.goldLoot;
            m.goldLoot = mutation::GamblingSkim(mutations_, m.memberFormIds, m.goldLoot);
            record.goldGambled = goldBeforeGambling - m.goldLoot;
            record.goldLoot = m.goldLoot;
            record.lootValue = game::HaulValueByCategory(m);
            for (const auto& item : m.loot) {
                record.loot[item.category.empty() ? "Loot" : item.category] += item.count;
                if (item.critical && !item.customName.empty()) {
                    record.relics.push_back(item.customName);
                }
            }
            const bool trainingReward =
                std::find(types.begin(), types.end(), RewardType::Experience) != types.end();
            float xpScale = SkillXpScale(trainingReward) * CurrentScoring()->loot.trainingScale;
            if (trainingReward) {
                xpScale *= RarityTrainingFactor(m.rarity > 0 ? m.rarity : m.tier, CurrentScoring()->loot);
            }
            for (std::size_t mi = 0; mi < m.memberFormIds.size(); ++mi) {
                auto* actor = game::ActorByFormId(m.memberFormIds[mi]);
                RE::ActorValue focusAv = RE::ActorValue::kNone;
                const auto focusKey = EnsureSkillFocusUnlocked(m.memberFormIds[mi]);
                if (!focusKey.empty()) {
                    focusAv = static_cast<RE::ActorValue>(SkillFocusActorValue(focusKey));
                }
                auto gains = game::ApplySkillXp(actor, m.family, m.tier, perf, focusAv, xpScale);
                auto& memberRecord = record.members[mi];
                for (const auto& g : gains) {
                    memberRecord.skills[g.skill] += g.amount;
                }
                const auto actorKey = ActorKeyUnlocked(m.memberFormIds[mi]);
                if (!actorKey.empty()) {
                    auto* player = RE::PlayerCharacter::GetSingleton();
                    const int actorLvl = actor ? static_cast<int>(actor->GetLevel()) : 0;
                    const int playerLvl = player ? static_cast<int>(player->GetLevel()) : 0;
                    const int deficit = std::max(0, playerLvl - actorLvl);
                    auto& progress = charLevelProgressByKey_[actorKey];
                    memberRecord.xp = CharLevelProgressFromGains(gains) * CharLevelCatchupMult(deficit);
                    progress += memberRecord.xp;
                    if (deficit > 0) {
                        const int want = TrySpendCharLevelProgress(progress, CharLevelMaxGainsPerMission(deficit));
                        if (want > 0) {
                            const int leveled = game::ApplyCharacterLevel(actor, want);
                            memberRecord.levelsGained = leveled;
                            memberRecord.level = actor ? actor->GetLevel() : 0;
                            if (leveled < want) {
                                progress += kCharLevelProgressThreshold * static_cast<float>(want - leveled);
                            }
                            if (mi < report.memberDetails.size()) {
                                report.memberDetails[mi].levelsGained = leveled;
                            }
                        }
                    }
                }
                if (mi < report.memberDetails.size()) {
                    report.memberDetails[mi].skills = std::move(gains);
                }
            }
            // Spell learning is independent of the Experience reward flag — training on the road.
            for (std::size_t mi = 0; mi < m.memberFormIds.size(); ++mi) {
                auto* actor = game::ActorByFormId(m.memberFormIds[mi]);
                RE::ActorValue preferSchool = RE::ActorValue::kNone;
                const auto focusKey = EnsureSkillFocusUnlocked(m.memberFormIds[mi]);
                if (IsMagicSchoolFocus(focusKey)) {
                    preferSchool = static_cast<RE::ActorValue>(SkillFocusActorValue(focusKey));
                }
                const auto spellSeed = seedBase + static_cast<std::uint32_t>(mi) * 211u + 41u;
                auto learned = game::TryTeachMissionSpell(actor, preferSchool, spellSeed);
                if (!learned.empty()) {
                    record.members[mi].spells.push_back(learned);
                }
                if (!learned.empty() && mi < report.memberDetails.size()) {
                    report.memberDetails[mi].learnedSpells.push_back(std::move(learned));
                }
            }
            ++successes_;
            const int xpGain = MissionAdventureXp(m.tier, m.difficulty > 0 ? m.difficulty : m.tier, perf);
            const int prevLevel = orderRank_;
            const int prevTier = MaxTier(prevLevel);
            adventureXp_ += xpGain;
            orderRank_ = LevelFromXp(adventureXp_);
            const int newTier = MaxTier(orderRank_);
            record.xp = xpGain;
            record.orderLevel = orderRank_;
            report.adventureXpGain = xpGain;
            report.adventureLevelBefore = prevLevel;
            report.adventureLevelAfter = orderRank_;
            report.goldLoot = m.goldLoot;
            if (auto* data = RE::TESDataHandler::GetSingleton()) {
                for (const auto& item : m.loot) {
                    LootLine line;
                    line.count = item.count;
                    if (item.critical && !item.customName.empty()) {
                        line.category = "Critical Success";
                        line.name = item.customName;
                    } else {
                        line.category = item.category.empty() ? "Loot" : item.category;
                        auto* form = data->LookupForm(item.localId, item.plugin);
                        const char* name = form ? form->GetName() : nullptr;
                        line.name = name && name[0] ? name : std::format("{}:{:06X}", item.plugin, item.localId);
                    }
                    report.loot.push_back(std::move(line));
                }
            }
            if (orderRank_ > prevLevel) {
                if (newTier > prevTier) {
                    Notify(std::format("Adventure level {} - Tier {} contracts unlocked", orderRank_, newTier));
                } else {
                    Notify(std::format("Adventure level {}", orderRank_));
                }
            }
            Notify(std::format("Mission complete: {} (+{} XP)", m.title, xpGain));
            // Park loot in the shared Order Haul chest as soon as the team returns.
            if (auto* chest = game::HaulChest(); chest && !m.haulDeposited) {
                game::GiveStagedToContainer(chest, m, false);
                m.haulDeposited = true;
            }
        } else {
            m.loot.clear();
            m.goldLoot = 0;
            Notify(std::format("Mission failed: {}", m.title));
        }

        logger::info("Stats: {} {} (T{}{})", record.id, record.outcome, record.tier,
            forced ? ", forced - not counted" : "");
        stats::RecordMission(stats_, std::move(record));
        logger::info("Stats: {}", stats::Summary(stats_));

        std::string summary =
            success ? "Success - trade the haul with Sera" : "Failure - team returned empty-handed";
        if (!cryptic.empty()) {
            summary += " - ";
            summary += cryptic;
        }
        report.summary = std::move(summary);
        reports_.push_back(std::move(report));
        if (reports_.size() > 40) {
            reports_.erase(reports_.begin());
        }
        SyncTalkTrackUnlocked();
        SyncRosterTrackUnlocked();
        SyncHaulReadyUnlocked();
        game::ScheduleForceRefreshTrackers();
    }

    void Engine::CompleteRestUnlocked(ActiveMission& m) {
        m.completed = true;
        m.success = true;
        m.recalled = false;
        m.claimed = true;  // nothing to settle
        game::BeginMissionReturn(m.memberFormIds);

        ReportEntry report;
        report.missionId = m.id;
        report.title = m.title;
        report.success = true;
        report.claimed = true;
        report.whenGameDays = NowDays();
        report.members = m.memberFormIds;
        report.adventureLevelBefore = orderRank_;
        report.adventureLevelAfter = orderRank_;
        CopyContractToReport(report, m);

        std::vector<std::string> keys;
        std::vector<std::string> names;
        std::vector<std::size_t> talksBefore;
        std::uint32_t seed = static_cast<std::uint32_t>(m.endGameDays * 1e4f);
        for (auto id : m.memberFormIds) {
            keys.push_back(ActorKeyUnlocked(id));
            names.push_back(FollowerDisplayName(id));
            talksBefore.push_back(keys.back().empty() ? 0 : mutations_.Ensure(keys.back()).pendingTalks.size());
            seed = seed * 131u + id;
        }
        std::mt19937 rng(seed);
        const auto hint = WarmBondsUnlocked(m, keys, rng);

        const auto cfg = CurrentScoring();
        for (std::size_t mi = 0; mi < m.memberFormIds.size(); ++mi) {
            const auto id = m.memberFormIds[mi];
            MemberReport mr;
            mr.formId = id;
            mr.name = FollowerDisplayName(id);
            CopyPortraitToReport(mr, m, mi);
            const auto& key = keys[mi];
            if (!key.empty()) {
                mr.wantsTalk = mutations_.Ensure(key).pendingTalks.size() > talksBefore[mi];
                Refresh(energyByKey_[key], m.rarity, NowDays(), cfg->stamina);
            }
            CountStat(key, "restTrips");

            const auto pack = std::ranges::find(m.consumables, id, &StagedConsumable::memberFormId);
            const auto st = mutations_.followers.find(key);
            if (pack != m.consumables.end()) {
                const auto mut = mutation::MutIdFromName(pack->treatMut);
                if (st != mutations_.followers.end() &&
                    mutation::CureFollower(game::ActorByFormId(id), st->second, mut)) {
                    mr.curedOf = pack->treatMut;
                    mr.curedWith = pack->name;
                    CountStat(key, "mutationsCured");
                    CountStat(key, "cured." + pack->treatMut);
                    mutations_.PushHistory({ NowDays(), NowGameTimestamp(), m.title, true, mr.name, key, "mut",
                        std::format("cured of {}", pack->treatMut) });
                } else {
                    ReturnConsumableToPlayer(*pack);
                }
            }
            report.memberDetails.push_back(std::move(mr));
        }
        m.consumables.clear();
        stats::Count(stats_, {}, "restTrips." + m.restId, NowDays());

        if (const auto* trip = FindRestTrip(m.restId)) {
            report.summary = RestStory(*trip, names, rng());
        }
        for (const auto& part : { hint, std::string("Everyone is back at full energy.") }) {
            if (!part.empty()) {
                report.summary += (report.summary.empty() ? "" : " ") + part;
            }
        }
        reports_.push_back(std::move(report));
        if (reports_.size() > 40) {
            reports_.erase(reports_.begin());
        }
        Notify(std::format("Back from R&R: {}", m.title));
        SyncTalkTrackUnlocked();
        SyncRosterTrackUnlocked();
        game::ScheduleForceRefreshTrackers();
    }

    std::string Engine::RecallMissionUnlocked(const std::string& missionId) {
        auto* m = FindActiveUnlocked(missionId);
        if (!m || m->completed) {
            return "Mission not running";
        }
        const bool wasPending = m->pending;
        const std::int32_t spent = m->goldSpent;
        const auto supplies = static_cast<int>(m->consumables.size());
        // Cancel before dispatch returns packed supplies; post-dispatch they are spent.
        // Cures are only used up at the end of a trip.
        if (wasPending || !m->restId.empty()) {
            ReturnConsumablesUnlocked(m->consumables);
        } else {
            m->consumables.clear();
        }
        m->completed = true;
        m->success = false;
        m->recalled = true;
        m->claimed = true;
        m->loot.clear();
        m->goldLoot = 0;

        auto* player = RE::PlayerCharacter::GetSingleton();
        const std::int32_t refund = RecallRefund(spent);
        if (player && refund > 0) {
            player->AddObjectToContainer(RE::TESForm::LookupByID<RE::TESBoundObject>(0xF), nullptr, refund, nullptr);
        }
        auto goingHome = m->memberFormIds;
        if (wasPending) {
            // Picked for a trip while on leave: they never left the inn.
            std::erase_if(goingHome, [&](std::uint32_t id) {
                const auto it = energyByKey_.find(ActorKeyUnlocked(id));
                return it != energyByKey_.end() && !it->second.inn.empty();
            });
        }
        game::BeginMissionReturn(goingHome);
        if (wasPending) {
            stats::Count(stats_, {}, "missionsCancelled", NowDays());
            // Never left, so the contract goes back on the board to pick again.
            ReturnOfferUnlocked(m->offerId);
        } else if (m->restId.empty()) {
            const float length = m->endGameDays - m->startGameDays;
            const float share = length > 0.0f ? (NowDays() - m->startGameDays) / length : 1.0f;
            for (std::size_t mi = 0; mi < m->memberDrain.size() && mi < m->memberFormIds.size(); ++mi) {
                const auto key = ActorKeyUnlocked(m->memberFormIds[mi]);
                if (!key.empty() && m->memberDrain[mi] > 0.0f) {
                    SpendEnergyRecalled(energyByKey_[key], m->memberDrain[mi], share, NowDays());
                }
            }
            auto record = MissionRecordUnlocked(*m, stats::kRecalled);
            record.goldRefunded = refund;
            record.supplies = supplies;
            record.claimed = true;
            logger::info("Stats: {} recalled (T{})", record.id, record.tier);
            stats::RecordMission(stats_, std::move(record));
        }
        // A cancel before dispatch never left, so there is nothing to report.
        if (!wasPending) {
            ReportEntry rec;
            rec.missionId = m->id;
            rec.title = m->title;
            rec.success = false;
            rec.claimed = true;
            rec.recalled = true;
            rec.whenGameDays = NowDays();
            rec.members = m->memberFormIds;
            rec.summary = m->restId.empty() ? "Recalled - rewards forfeited, 50% cost refunded"
                                            : "Called home early - 50% cost refunded";
            CopyContractToReport(rec, *m);
            rec.memberDetails.reserve(m->memberFormIds.size());
            for (std::size_t mi = 0; mi < m->memberFormIds.size(); ++mi) {
                const auto id = m->memberFormIds[mi];
                MemberReport mr;
                mr.formId = id;
                mr.name = FollowerDisplayName(id);
                CopyPortraitToReport(mr, *m, mi);
                rec.memberDetails.push_back(std::move(mr));
            }
            reports_.push_back(std::move(rec));
        }
        Notify(wasPending ? "Mission cancelled" : "Mission recalled");
        SyncTalkTrackUnlocked();
        SyncRosterTrackUnlocked();
        game::ScheduleForceRefreshTrackers();
        return "ok";
    }

    std::string Engine::RecallMission(const std::string& missionId) {
        std::lock_guard lock(mx_);
        return RecallMissionUnlocked(missionId);
    }

    std::string Engine::ForceComplete(const std::string& missionId, bool success) {
        std::lock_guard lock(mx_);
        auto* m = FindActiveUnlocked(missionId);
        if (!m || m->completed) {
            return "Mission not running";
        }
        CompleteMissionUnlocked(*m, success, true);
        return "ok";
    }

    std::size_t Engine::UnstickFollowers() {
        std::unordered_set<std::uint32_t> skip;
        {
            std::lock_guard lock(mx_);
            for (const auto& m : active_) {
                if (m.completed) {
                    continue;
                }
                skip.insert(m.memberFormIds.begin(), m.memberFormIds.end());
            }
            for (const auto& [key, energy] : energyByKey_) {
                if (auto* guest = energy.inn.empty() ? nullptr : ActorFromKeyUnlocked(key)) {
                    skip.insert(guest->GetFormID());
                }
            }
        }
        // Trackers refresh when the queued unstick pump finishes (one actor per frame).
        return game::UnstickFollowersNearPlayer(skip);
    }

    void Engine::Tick() {
        TickTimer timer;
        game::TickDepart();
        game::TickReturn();
        timer.Step("travel");
        game::TickOutfits();
        timer.Step("outfits");
        std::lock_guard lock(mx_);
        timer.Step("lock");
        mutation::TickAppearanceWrites(mutations_);
        timer.Step("appearance");
        mutation::TickFaceTints(
            mutations_, [this](const std::string& key) -> RE::Actor* { return ActorFromKeyUnlocked(key); });
        timer.Step("face tints");
        mutation::TickBeastForms(mutations_, [this](const std::string& key) -> RE::Actor* {
            return ActorFromKeyUnlocked(key);
        });
        timer.Step("beast forms");
        mutation::TickVices(
            mutations_, [this](const std::string& key) -> RE::Actor* { return ActorFromKeyUnlocked(key); },
            [this](std::uint32_t id) {
                return std::ranges::any_of(active_, [id](const ActiveMission& m) {
                    return !m.completed && std::ranges::find(m.memberFormIds, id) != m.memberFormIds.end();
                });
            });
        timer.Step("vices");
        SyncCursesUnlocked();
        timer.Step("curses");
        ClearInjuryIfDueUnlocked();
        RefreshOffersUnlocked(false);
        timer.Step("offers");

        // Only a real party rejoin counts as recall. NFF packages / AI can drag parked
        // followers out of the hold — shove them back; do not forfeit the mission.
        std::vector<std::string> recallIds;
        std::vector<std::uint32_t> reparkIds;
        for (auto& m : active_) {
            if (m.completed) {
                continue;
            }
            for (auto id : m.memberFormIds) {
                auto* a = game::ActorByFormId(id);
                if (!a) {
                    continue;
                }
                if (game::IsInPlayerParty(a)) {
                    recallIds.push_back(m.id);
                    break;
                }
                // Pending teams stay in the world until Dispatch — no repark yet.
                if (!m.pending && game::IsParked(id) && !game::IsSecurelyParked(a)) {
                    reparkIds.push_back(id);
                }
            }
        }
        for (auto id : reparkIds) {
            if (auto* a = game::ActorByFormId(id)) {
                logger::info("Re-parking mission follower {:08X} (left hold)", id);
                game::ParkActor(a);
            }
        }
        for (const auto& id : recallIds) {
            logger::info("Auto-recalling mission {} (follower rejoined party)", id);
            RecallMissionUnlocked(id);
        }

        const float now = NowDays();
        for (auto& m : active_) {
            if (m.completed || m.pending) {
                continue;
            }
            if (now >= m.endGameDays) {
                std::mt19937 rng(static_cast<std::uint32_t>(m.endGameDays * 1e5f));
                std::uniform_real_distribution<float> dist(0.0f, 100.0f);
                const bool success = dist(rng) <= m.successChance;
                CompleteMissionUnlocked(m, success);
            }
        }
        std::erase_if(active_, [](const ActiveMission& m) { return m.completed && (m.claimed || m.recalled || !m.success); });
        timer.Step("missions");
        TickEnergyUnlocked();
        timer.Step("energy");
        SyncHaulReadyUnlocked();
        // Do not SyncTalkTrack every tick — TalkFollowers early-outs on signature, but skip the Papyrus hop.
    }

    void Engine::ReconcileAfterLoad() {
        std::vector<std::uint32_t> onMission;
        std::vector<std::uint32_t> reverted;
        {
            std::lock_guard lock(mx_);
            reverted = revertedMembers_;
            // Pending stays staged across save/close until the player hits Dispatch.
            for (const auto& m : active_) {
                if (!m.completed && !m.pending) {
                    onMission.insert(onMission.end(), m.memberFormIds.begin(), m.memberFormIds.end());
                }
            }
            // Rebuild offer board from saved seed without reseeding.
            offers_ = BuildPool(orderRank_, poolSeed_ ? poolSeed_ : 1);
            std::erase_if(offers_, [&](const MissionOffer& o) {
                return std::find(takenOffers_.begin(), takenOffers_.end(), o.id) != takenOffers_.end();
            });
            PostRestUnlocked();
            SyncRecipesUnlocked();
            // Old saves staged loot virtually — park anything still undeposited in the haul chest.
            DepositPendingHaulsUnlocked(game::HaulChest());
        }
        game::ReconcileParked(onMission);
        // Parked before this load but free in this save: the save normally puts them back itself.
        for (auto id : reverted) {
            auto* a = game::ActorByFormId(id);
            if (a && game::IsInHoldingCell(a) && std::find(onMission.begin(), onMission.end(), id) == onMission.end()) {
                logger::info("Load: {:08X} left in hold without a mission, returning", id);
                game::ReturnActorToNffHome(a);
            }
        }
        // Cosave restores the parked set, but AI may be on again — re-seat anyone still out.
        for (auto id : onMission) {
            if (auto* a = game::ActorByFormId(id)) {
                if (!game::IsInPlayerParty(a)) {
                    game::ParkActor(a);
                }
            }
        }
        // Never leave werewolves stuck mid-transform across load.
        {
            std::lock_guard lock(mx_);
            mutation::RevertAllBeastForms(mutations_, [this](const std::string& key) -> RE::Actor* {
                return ActorFromKeyUnlocked(key);
            });
            // Never touch BodyMorph apply / NiOverride during PostLoad — skee CTDs in
            // SKSETaskInstallOverlay. Appearance flushes after TickAppearanceWrites grace.
            mutation::ResetViceRuntime();
            mutation::SuspendAppearanceWrites();
            mutation::ReapplyAll(mutations_);
            mutation::SanitizePendingTalks(mutations_);
            ApplyTrackSera();
            if (auto seraId = StarterNpcId()) {
                game::SyncBoardTalkToSera(seraId);
            }
            SyncTalkTrackUnlocked();
            SyncRosterTrackUnlocked();
            SyncHaulReadyUnlocked();
        }
    }

    void Engine::OnFollowerActivated(std::uint32_t formId) {
        std::lock_guard lock(mx_);
        const auto key = ActorKeyUnlocked(formId);
        if (key.empty()) {
            return;
        }
        auto it = mutations_.followers.find(key);
        if (it == mutations_.followers.end()) {
            return;
        }
        auto* actor = game::ActorByFormId(formId);
        if (actor && mutation::AppearanceWritesAllowed()) {
            mutation::ApplyFollower(actor, it->second);
        }
        switch (mutation::OnFollowerActivated(actor, &it->second, NowDays())) {
        case mutation::ViceAsk::SkoomaGiven:
            CountStat(key, "skoomaGiven");
            break;
        case mutation::ViceAsk::AleGiven:
            CountStat(key, "aleGiven");
            break;
        case mutation::ViceAsk::Refused:
            CountStat(key, "vicesRefused");
            break;
        default:
            break;
        }
    }

    void Engine::SyncCloneOverlays(RE::Actor* subject, RE::Actor* clone, bool allowRebuild) {
        if (!subject || !clone) {
            return;
        }
        std::lock_guard lock(mx_);
        const auto key = ActorKeyUnlocked(subject->GetFormID());
        if (key.empty()) {
            logger::info("Booth: sync skip — no follower key for subject {:08X}", subject->GetFormID());
            return;
        }
        auto it = mutations_.followers.find(key);
        if (it == mutations_.followers.end()) {
            logger::info("Booth: sync skip — no mut state for {}", key);
            return;
        }
        // Reapply NFFA mut appearance (live soft paths). Foreign MTF overlays stay in BodySync
        // CopySubjectOverlaysToClone — PlaceAtMe does not inherit per-actor NiOverride.
        mutation::ApplyBoothAppearance(clone, it->second, allowRebuild);
    }

    void Engine::SyncCloneFaceTint(RE::Actor* subject, RE::Actor* clone) {
        if (!subject || !clone) {
            return;
        }
        std::lock_guard lock(mx_);
        const auto it = mutations_.followers.find(ActorKeyUnlocked(subject->GetFormID()));
        if (it != mutations_.followers.end() && it->second.headRebuilt) {
            mutation::RestoreBakedFaceTint(clone);
        }
    }

    std::vector<std::string> Engine::PendingTalkKeysUnlocked() const {
        std::vector<std::string> keys;
        for (const auto& [key, st] : mutations_.followers) {
            if (st.WantsTalk()) {
                keys.push_back(key);
            }
        }
        std::sort(keys.begin(), keys.end());
        return keys;
    }

    std::vector<std::string> Engine::RosterTrackKeysUnlocked() const {
        return rosterTrackKeys_;
    }

    RE::Actor* Engine::ActorFromKeyUnlocked(const std::string& key) const {
        if (key.empty()) {
            return nullptr;
        }
        // Prefer the live NFF roster — more reliable than FormRef resolve for text/alias fill.
        for (auto* a : game::EnumerateStoredFollowers()) {
            if (!a) {
                continue;
            }
            if (ActorKeyUnlocked(a->GetFormID()) == key) {
                return a;
            }
        }
        const auto colon = key.find(':');
        if (colon == std::string::npos) {
            return nullptr;
        }
        model::FormRef ref;
        ref.plugin = key.substr(0, colon);
        try {
            ref.localId = static_cast<std::uint32_t>(std::stoul(key.substr(colon + 1), nullptr, 16));
        } catch (...) {
            return nullptr;
        }
        auto* form = model::Resolve(ref);
        return form ? form->As<RE::Actor>() : nullptr;
    }

    std::int32_t Engine::HashKeysUnlocked(const std::vector<std::string>& keys) const {
        std::uint32_t h = 2166136261u;
        for (const auto& key : keys) {
            for (unsigned char c : key) {
                h ^= c;
                h *= 16777619u;
            }
            h ^= 0xFFu;
            h *= 16777619u;
        }
        h ^= static_cast<std::uint32_t>(keys.size()) * 0x9E3779B9u;
        return static_cast<std::int32_t>(h & 0x7FFFFFFFu);
    }

    void Engine::SyncTalkTrackUnlocked() {
        game::SyncWantsWordFaction(mutations_);
        game::NotifyTalkFollowers("SyncFromNative");
    }

    void Engine::SyncHaulReadyUnlocked() {
        game::SetHaulReady(std::any_of(active_.begin(), active_.end(),
            [](const ActiveMission& m) { return m.completed && m.success && !m.claimed; }));
    }

    void Engine::SyncTalkTrack() {
        std::lock_guard lock(mx_);
        SyncTalkTrackUnlocked();
    }

    void Engine::SyncRosterTrackUnlocked() {
        game::NotifyRosterTrack("SyncFromNative");
    }

    void Engine::SyncRosterTrack() {
        std::lock_guard lock(mx_);
        SyncRosterTrackUnlocked();
    }

    bool Engine::IsRosterTracked(std::uint32_t formId) const {
        std::lock_guard lock(mx_);
        const auto key = ActorKeyUnlocked(formId);
        if (key.empty()) {
            return false;
        }
        return std::find(rosterTrackKeys_.begin(), rosterTrackKeys_.end(), key) != rosterTrackKeys_.end();
    }

    std::string Engine::ToggleRosterTrack(std::uint32_t formId) {
        {
            std::lock_guard lock(mx_);
            const auto key = ActorKeyUnlocked(formId);
            if (key.empty()) {
                return {};
            }
            const auto it = std::find(rosterTrackKeys_.begin(), rosterTrackKeys_.end(), key);
            if (it != rosterTrackKeys_.end()) {
                rosterTrackKeys_.erase(it);
                SyncRosterTrackUnlocked();
                return "off";
            }
            if (rosterTrackKeys_.size() >= kMaxRosterTracks) {
                return "full";
            }
            rosterTrackKeys_.push_back(key);
            SyncRosterTrackUnlocked();
            return "on";
        }
    }

    std::string Engine::GetSkillFocus(std::uint32_t formId) const {
        std::lock_guard lock(mx_);
        const auto key = ActorKeyUnlocked(formId);
        if (key.empty()) {
            return {};
        }
        const auto it = skillFocusByKey_.find(key);
        return it == skillFocusByKey_.end() ? std::string{} : it->second;
    }

    float Engine::CharLevelProgress(std::uint32_t formId) const {
        std::lock_guard lock(mx_);
        const auto key = ActorKeyUnlocked(formId);
        if (key.empty()) {
            return 0.0f;
        }
        const auto it = charLevelProgressByKey_.find(key);
        return it == charLevelProgressByKey_.end() ? 0.0f : it->second;
    }

    std::string Engine::SetSkillFocus(std::uint32_t formId, std::string_view skillKey) {
        std::lock_guard lock(mx_);
        const auto key = ActorKeyUnlocked(formId);
        if (key.empty()) {
            return {};
        }
        if (skillKey.empty()) {
            skillFocusByKey_.erase(key);
            return "ok";
        }
        if (!IsValidSkillFocusKey(skillKey)) {
            return "bad";
        }
        skillFocusByKey_[key] = std::string(skillKey);
        return "ok";
    }

    std::string Engine::EnsureSkillFocusUnlocked(std::uint32_t formId) {
        const auto key = ActorKeyUnlocked(formId);
        if (key.empty()) {
            return {};
        }
        const auto it = skillFocusByKey_.find(key);
        if (it != skillFocusByKey_.end() && !it->second.empty() && IsValidSkillFocusKey(it->second)) {
            return it->second;
        }
        auto* actor = game::ActorByFormId(formId);
        if (!actor) {
            return {};
        }
        auto* owner = actor->AsActorValueOwner();
        if (!owner) {
            return {};
        }
        const char* picked = HighestSkillFocusKey([&](std::uint32_t av) {
            return owner->GetPermanentActorValue(static_cast<RE::ActorValue>(av));
        });
        if (!picked || !IsValidSkillFocusKey(picked)) {
            return {};
        }
        skillFocusByKey_[key] = picked;
        return picked;
    }

    std::string Engine::EnsureSkillFocus(std::uint32_t formId) {
        std::lock_guard lock(mx_);
        return EnsureSkillFocusUnlocked(formId);
    }

    std::int32_t Engine::PendingTalkActorCount() const {
        std::lock_guard lock(mx_);
        return static_cast<std::int32_t>(PendingTalkKeysUnlocked().size());
    }

    std::int32_t Engine::PendingTalkSignature() const {
        std::lock_guard lock(mx_);
        return HashKeysUnlocked(PendingTalkKeysUnlocked());
    }

    RE::Actor* Engine::PendingTalkActorAt(std::int32_t index) const {
        std::lock_guard lock(mx_);
        const auto keys = PendingTalkKeysUnlocked();
        if (index < 0 || static_cast<std::size_t>(index) >= keys.size()) {
            return nullptr;
        }
        return ActorFromKeyUnlocked(keys[static_cast<std::size_t>(index)]);
    }

    std::int32_t Engine::RosterTrackActorCount() const {
        std::lock_guard lock(mx_);
        return static_cast<std::int32_t>(rosterTrackKeys_.size());
    }

    std::int32_t Engine::RosterTrackSignature() const {
        std::lock_guard lock(mx_);
        return HashKeysUnlocked(rosterTrackKeys_);
    }

    RE::Actor* Engine::RosterTrackActorAt(std::int32_t index) const {
        std::lock_guard lock(mx_);
        if (index < 0 || static_cast<std::size_t>(index) >= rosterTrackKeys_.size()) {
            return nullptr;
        }
        return ActorFromKeyUnlocked(rosterTrackKeys_[static_cast<std::size_t>(index)]);
    }

    void Engine::DeliverTalkReveal(RE::Actor* speaker) {
        if (!speaker) {
            return;
        }
        std::vector<std::string> lines;
        {
            std::lock_guard lock(mx_);
            const auto key = ActorKeyUnlocked(speaker->GetFormID());
            if (key.empty()) {
                return;
            }
            auto it = mutations_.followers.find(key);
            if (it == mutations_.followers.end() || it->second.pendingTalks.empty()) {
                return;
            }
            lines.reserve(it->second.pendingTalks.size());
            for (const auto& talk : it->second.pendingTalks) {
                CountStat(key, "talksHeard");
                CountStat(key, std::string("talksHeard.") + mutation::TalkKindName(talk.kind));
                auto text = mutation::RevealTextFor(talk);
                SanitizeHudText(text);
                if (!text.empty()) {
                    lines.push_back(std::move(text));
                }
            }
            it->second.pendingTalks.clear();
            game::SetWantsWord(speaker, false);
            SyncTalkTrackUnlocked();
        }
        for (const auto& line : lines) {
            RE::DebugMessageBox(line.c_str());
        }
    }

    std::string Engine::ClearFollowerMutations(const std::string& keyIn, std::uint32_t formId) {
        std::lock_guard lock(mx_);
        logger::info("Debug: resetMutations request key='{}' formId={:08X}", keyIn, formId);

        auto it = mutations_.followers.end();
        if (!keyIn.empty()) {
            it = mutations_.followers.find(keyIn);
        }
        if (it == mutations_.followers.end() && formId != 0) {
            const auto fromId = ActorKeyUnlocked(formId);
            if (!fromId.empty()) {
                it = mutations_.followers.find(fromId);
            }
        }
        if (it == mutations_.followers.end() && formId != 0) {
            // Last resort: scan ledger for a row whose resolved actor matches the runtime id.
            for (auto scan = mutations_.followers.begin(); scan != mutations_.followers.end(); ++scan) {
                model::FormRef ref;
                const auto colon = scan->first.find(':');
                if (colon == std::string::npos) {
                    continue;
                }
                ref.plugin = scan->first.substr(0, colon);
                try {
                    ref.localId = static_cast<std::uint32_t>(std::stoul(scan->first.substr(colon + 1), nullptr, 16));
                } catch (...) {
                    continue;
                }
                auto* form = model::Resolve(ref);
                if (form && form->GetFormID() == formId) {
                    it = scan;
                    break;
                }
            }
        }
        if (it == mutations_.followers.end()) {
            logger::warn("Debug: resetMutations — no ledger row (key='{}' formId={:08X}, followers={})", keyIn,
                formId, mutations_.followers.size());
            return "No mutations recorded";
        }

        const std::string key = it->first;
        RE::Actor* actor = nullptr;
        if (formId != 0) {
            actor = game::ActorByFormId(formId);
        }
        if (!actor) {
            model::FormRef ref;
            const auto colon = key.find(':');
            if (colon != std::string::npos) {
                ref.plugin = key.substr(0, colon);
                try {
                    ref.localId = static_cast<std::uint32_t>(std::stoul(key.substr(colon + 1), nullptr, 16));
                } catch (...) {
                }
                auto* form = model::Resolve(ref);
                actor = form ? form->As<RE::Actor>() : nullptr;
            }
        }
        if (!actor) {
            logger::warn("Debug: resetMutations — actor missing for {}", key);
            return "Follower not found";
        }

        // Strip mesh/state while the row still holds overlay/hair originals, then drop the row
        // so History → Debug removes them immediately.
        mutation::StripFollowerMutations(actor, it->second);
        mutations_.followers.erase(it);
        mutations_.Ensure(key).headRebuilt = true;  // the strip rebuilt it
        SyncTalkTrackUnlocked();
        logger::info("Debug: cleared mutations for {} ({})", actor->GetDisplayFullName()
                ? actor->GetDisplayFullName()
                : key.c_str(),
            key);
        return "ok";
    }

    void Engine::TryWereBeastForm(std::uint32_t formId) {
        std::lock_guard lock(mx_);
        const auto key = ActorKeyUnlocked(formId);
        if (key.empty()) {
            return;
        }
        auto it = mutations_.followers.find(key);
        if (it == mutations_.followers.end()) {
            return;
        }
        auto* actor = game::ActorByFormId(formId);
        if (!actor) {
            return;
        }
        if (mutation::TryEnterBeastForm(actor, it->second, mutation::BeastFormKind::Combat)) {
            CountStat(key, "beastFormCombat");
        }
    }

    std::string Engine::ForceWereBeastForm(const std::string& keyIn, std::uint32_t formId, bool enter) {
        std::lock_guard lock(mx_);
        auto it = mutations_.followers.end();
        if (!keyIn.empty()) {
            it = mutations_.followers.find(keyIn);
        }
        if (it == mutations_.followers.end() && formId != 0) {
            const auto key = ActorKeyUnlocked(formId);
            if (!key.empty()) {
                it = mutations_.followers.find(key);
            }
        }
        if (it == mutations_.followers.end()) {
            return "No mutations recorded";
        }
        RE::Actor* actor = formId ? game::ActorByFormId(formId) : ActorFromKeyUnlocked(it->first);
        if (!actor) {
            return "Follower not found";
        }
        if (!it->second.Has(mutation::MutId::WereReal) && !it->second.Has(mutation::MutId::WereCosmetic)) {
            return "Not a werewolf";
        }
        if (!mutation::BeastFormAllowed()) {
            return "Beast Form blocked (Moonlight Tales)";
        }
        const bool ok = enter ? mutation::ForceBeastForm(actor, it->second)
                              : mutation::ForceRevertBeastForm(actor, it->second);
        return ok ? "ok" : (enter ? "Transform failed" : "Revert failed");
    }

    nlohmann::json Engine::MutationsDebugJson() const {
        std::lock_guard lock(mx_);
        auto resolveActor = [](const std::string& key) -> RE::Actor* {
            model::FormRef ref;
            const auto colon = key.find(':');
            if (colon == std::string::npos) {
                return nullptr;
            }
            ref.plugin = key.substr(0, colon);
            try {
                ref.localId = static_cast<std::uint32_t>(std::stoul(key.substr(colon + 1), nullptr, 16));
            } catch (...) {
                return nullptr;
            }
            auto* form = model::Resolve(ref);
            return form ? form->As<RE::Actor>() : nullptr;
        };
        auto resolveName = [&](const std::string& key) -> std::string {
            auto* actor = resolveActor(key);
            if (actor && actor->GetDisplayFullName() && actor->GetDisplayFullName()[0]) {
                return actor->GetDisplayFullName();
            }
            return key;
        };

        nlohmann::json j;
        j["history"] = nlohmann::json::array();
        for (auto it = mutations_.history.rbegin(); it != mutations_.history.rend(); ++it) {
            j["history"].push_back(*it);
        }
        j["followers"] = nlohmann::json::array();
        for (const auto& [key, s] : mutations_.followers) {
            if (s.muts.empty() && s.gear.empty()) {
                continue;
            }
            nlohmann::json muts = nlohmann::json::array();
            for (auto id : s.muts) {
                muts.push_back(mutation::MutIdName(id));
            }
            auto* actor = resolveActor(key);
            const std::uint32_t formId = actor ? actor->GetFormID() : 0u;
            j["followers"].push_back({ { "key", key }, { "formId", formId }, { "name", resolveName(key) },
                { "muts", muts }, { "pendingTalks", s.pendingTalks.size() }, { "gear", s.gear.size() } });
        }
        j["bonds"] = nlohmann::json::array();
        for (const auto& [_, e] : mutations_.bonds) {
            if (e.kind == mutation::RelKind::None) {
                continue;
            }
            j["bonds"].push_back({ { "a", resolveName(e.a) }, { "b", resolveName(e.b) },
                { "kind", mutation::RelKindName(e.kind) }, { "level", e.level }, { "affinity", e.affinity },
                { "locked", e.locked } });
        }
        j["stats"] = stats::DebugJson(stats_);
        auto& names = j["stats"]["names"] = nlohmann::json::object();
        for (const auto& [key, _] : stats_.followers) {
            names[key] = resolveName(key);
        }
        return j;
    }

    int Engine::DepositPendingHaulsUnlocked(RE::TESObjectREFR* chest) {
        if (!chest) {
            return 0;
        }
        auto* gm = game::ActorByFormId(starterNpcId_);
        int pending = 0;
        for (auto& m : active_) {
            if (!(m.completed && m.success && !m.claimed)) {
                continue;
            }
            ++pending;
            if (!m.haulDeposited) {
                // Items only — gold stays virtual until sell/finalize.
                game::GiveStagedToContainer(chest, m, false);
                m.haulDeposited = true;
            } else if (gm) {
                // Older builds deposited onto Sera; pull leftover haul into the chest.
                game::MigrateHaulFromActor(gm, chest, m);
            }
        }
        return pending;
    }

    std::string Engine::SettleAllPendingHaulsUnlocked(bool liquidateRemainder) {
        auto* chest = game::HaulChest();
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player) {
            return "No player";
        }
        if (!chest) {
            return "Haul chest missing";
        }

        std::vector<std::string> claimIds;
        claimIds.reserve(active_.size());
        for (const auto& m : active_) {
            if (m.completed && m.success && !m.claimed) {
                claimIds.push_back(m.id);
            }
        }
        if (claimIds.empty()) {
            return "Nothing to claim";
        }

        DepositPendingHaulsUnlocked(chest);

        std::int32_t gold = 0;
        for (auto& m : active_) {
            if (!(m.completed && m.success && !m.claimed)) {
                continue;
            }
            const std::int32_t sold = liquidateRemainder ? game::LiquidateRemainingHaul(chest, m) : 0;
            gold += m.goldLoot + sold;
            stats::SettleHaul(stats_, m.id, m.goldLoot, sold, NowDays());
            m.claimed = true;
        }
        for (auto& r : reports_) {
            for (const auto& id : claimIds) {
                if (r.missionId == id) {
                    r.claimed = true;
                }
            }
        }
        std::erase_if(active_, [&](const ActiveMission& m) {
            return std::find(claimIds.begin(), claimIds.end(), m.id) != claimIds.end();
        });

        if (gold > 0) {
            player->AddObjectToContainer(RE::TESForm::LookupByID<RE::TESBoundObject>(0xF), nullptr, gold, nullptr);
        }
        SyncHaulReadyUnlocked();
        Notify(gold > 0 ? std::format("Haul settled - {} gold", gold) : "Haul settled");
        if (tutorialStep_ == 30) {
            tutorialStep_ = 40;
        }
        return "ok";
    }

    std::string Engine::OpenHaulForSpeaker(std::uint32_t speakerFormId) {
        RE::TESObjectREFR* chest = nullptr;
        int pending = 0;
        {
            std::lock_guard lock(mx_);
            if (speakerFormId == 0 || speakerFormId != starterNpcId_) {
                return "See Sera for the haul";
            }
            chest = game::HaulChest();
            if (!chest) {
                return "Haul chest missing";
            }
            pending = DepositPendingHaulsUnlocked(chest);
            if (pending <= 0) {
                return "Nothing to claim";
            }
        }
        game::OpenContainer(chest);
        if (pending == 1) {
            Notify("Haul ready - take what you want, or ask Sera to sell the rest");
        } else {
            Notify(std::format("{} hauls combined - take what you want, or ask Sera to sell the rest", pending));
        }
        return "ok";
    }

    std::string Engine::SellHaulRemainder(std::uint32_t speakerFormId) {
        std::lock_guard lock(mx_);
        if (speakerFormId == 0 || speakerFormId != starterNpcId_) {
            return "See Sera for the haul";
        }
        return SettleAllPendingHaulsUnlocked(true);
    }

    bool Engine::TryAutoSettleEmptyHaul() {
        std::lock_guard lock(mx_);
        auto* chest = game::HaulChest();
        if (!chest) {
            return false;
        }

        bool any = false;
        for (const auto& m : active_) {
            if (!(m.completed && m.success && !m.claimed)) {
                continue;
            }
            // Only auto-settle once loot was parked in the chest; undeposited means items
            // were never put there, so an "empty" check would falsely clear the claim.
            if (!m.haulDeposited) {
                return false;
            }
            if (game::CountRemainingHaul(chest, m) > 0) {
                return false;
            }
            any = true;
        }
        if (!any) {
            return false;
        }

        const auto result = SettleAllPendingHaulsUnlocked(false);
        if (result == "ok") {
            game::NotifyMainQuest("OnFirstClaim");
            return true;
        }
        return false;
    }

    std::string Engine::ClaimForSpeaker(std::uint32_t speakerFormId) {
        return SellHaulRemainder(speakerFormId);
    }

    void Engine::OnFollowerReacquired(std::uint32_t formId) {
        std::lock_guard lock(mx_);
        for (auto& m : active_) {
            if (m.completed) {
                continue;
            }
            for (auto id : m.memberFormIds) {
                if (id == formId) {
                    RecallMissionUnlocked(m.id);
                    return;
                }
            }
        }
    }

    nlohmann::json Engine::ToJson() const {
        std::lock_guard lock(mx_);
        nlohmann::json j;
        j["tutorialDone"] = tutorialDone_;
        j["tutorialStep"] = tutorialStep_;
        j["starterNpc"] = FormRefOrLegacy(starterNpcId_);
        j["guildMaster"] = FormRefOrLegacy(starterNpcId_);  // legacy key; always Sera
        j["orderRank"] = orderRank_;
        j["successes"] = successes_;
        j["adventureXp"] = adventureXp_;
        j["nextRefreshDays"] = nextRefreshDays_;
        j["poolSeed"] = poolSeed_;
        j["takenOffers"] = takenOffers_;
        j["nextMissionSeq"] = nextMissionSeq_;
        j["trackSera"] = trackSera_;
        if (!ValidPortraitScope(portraitScope_)) {
            portraitScope_ = MintPortraitScope();
        }
        j["portraitScope"] = portraitScope_;
        j["rosterTrack"] = nlohmann::json::array();
        for (const auto& key : rosterTrackKeys_) {
            const auto colon = key.find(':');
            if (colon == std::string::npos) {
                continue;
            }
            model::FormRef ref;
            ref.plugin = key.substr(0, colon);
            try {
                ref.localId = static_cast<std::uint32_t>(std::stoul(key.substr(colon + 1), nullptr, 16));
            } catch (...) {
                continue;
            }
            if (!ref.empty()) {
                j["rosterTrack"].push_back(ref);
            }
        }
        j["skillFocus"] = nlohmann::json::array();
        for (const auto& [key, skill] : skillFocusByKey_) {
            if (skill.empty() || !IsValidSkillFocusKey(skill)) {
                continue;
            }
            const auto colon = key.find(':');
            if (colon == std::string::npos) {
                continue;
            }
            model::FormRef ref;
            ref.plugin = key.substr(0, colon);
            try {
                ref.localId = static_cast<std::uint32_t>(std::stoul(key.substr(colon + 1), nullptr, 16));
            } catch (...) {
                continue;
            }
            if (ref.empty()) {
                continue;
            }
            nlohmann::json row = ref;
            row["skill"] = skill;
            j["skillFocus"].push_back(std::move(row));
        }
        j["charLevelProgress"] = nlohmann::json::array();
        for (const auto& [key, progress] : charLevelProgressByKey_) {
            if (progress <= 0.0f) {
                continue;
            }
            const auto colon = key.find(':');
            if (colon == std::string::npos) {
                continue;
            }
            model::FormRef ref;
            ref.plugin = key.substr(0, colon);
            try {
                ref.localId = static_cast<std::uint32_t>(std::stoul(key.substr(colon + 1), nullptr, 16));
            } catch (...) {
                continue;
            }
            if (ref.empty()) {
                continue;
            }
            nlohmann::json row = ref;
            row["progress"] = progress;
            j["charLevelProgress"].push_back(std::move(row));
        }
        j["restTrip"] = restTrip_;
        j["restUntil"] = restUntilDays_;
        j["restMisses"] = restMisses_;
        j["recipesFound"] = recipesFound_;
        j["energy"] = nlohmann::json::array();
        for (const auto& [key, e] : energyByKey_) {
            j["energy"].push_back({ { "key", key }, { "value", e.value }, { "updated", e.updatedDays },
                { "leaveUntil", e.leaveUntil }, { "inn", e.inn }, { "boon", e.boonPercent },
                { "boonMissions", e.boonMissions }, { "leaveDays", e.leaveDays }, { "round", e.round } });
        }
        j["mutationChancePercent"] = mutationChancePercent_;
        j["mutationWeights"] = nlohmann::json::object();
        for (const auto& [name, w] : mutationWeightOverrides_) {
            j["mutationWeights"][name] = w;
        }
        j["active"] = nlohmann::json::array();
        for (const auto& m : active_) {
            nlohmann::json members = nlohmann::json::array();
            for (auto id : m.memberFormIds) {
                members.push_back(FormRefOrLegacy(id));
            }
            nlohmann::json loot = nlohmann::json::array();
            for (const auto& item : m.loot) {
                nlohmann::json row = { { "plugin", item.plugin }, { "formId", std::format("0x{:06X}", item.localId) },
                    { "count", item.count }, { "category", item.category }, { "critical", item.critical },
                    { "customName", item.customName } };
                if (item.enchLocalId != 0) {
                    row["enchPlugin"] = item.enchPlugin;
                    row["enchFormId"] = std::format("0x{:06X}", item.enchLocalId);
                }
                loot.push_back(std::move(row));
            }
            nlohmann::json types = nlohmann::json::array();
            for (auto rt : m.rewardTypes) {
                types.push_back(static_cast<int>(rt));
            }
            nlohmann::json dem = nlohmann::json::array();
            for (const auto& d : m.demands) {
                dem.push_back({ { "actorValue", d.actorValue }, { "label", d.label }, { "minimum", d.minimum } });
            }
            nlohmann::json cons = nlohmann::json::array();
            for (const auto& c : m.consumables) {
                nlohmann::json row = { { "memberFormId", FormRefOrLegacy(c.memberFormId) }, { "plugin", c.plugin },
                    { "formId", std::format("0x{:06X}", c.localId) }, { "name", c.name }, { "quality", c.quality },
                    { "appropriateness", c.appropriateness }, { "power", c.power } };
                if (c.formId != 0) {
                    row["runtimeFormId"] = c.formId;
                }
                if (!c.treatMut.empty()) {
                    row["treatMut"] = c.treatMut;
                }
                cons.push_back(std::move(row));
            }
            j["active"].push_back({ { "id", m.id }, { "offerId", m.offerId }, { "title", m.title },
                { "family", static_cast<int>(m.family) }, { "tier", m.tier }, { "members", members },
                { "start", m.startGameDays }, { "end", m.endGameDays }, { "durationHours", m.durationHours },
                { "chance", m.successChance }, { "goldSpent", m.goldSpent }, { "pending", m.pending },
                { "completed", m.completed }, { "success", m.success }, { "claimed", m.claimed },
                { "recalled", m.recalled }, { "goldLoot", m.goldLoot }, { "loot", loot }, { "tags", m.tags },
                { "difficulty", m.difficulty }, { "rarity", m.rarity }, { "rewardTypes", types },
                { "haulDeposited", m.haulDeposited }, { "zone", m.zone }, { "requirement", m.requirement },
                { "workHours", m.workHours }, { "oneWayHours", m.oneWayHours },
                { "delayOutbound", m.delayOutbound }, { "delayWork", m.delayWork },
                { "delayReturn", m.delayReturn }, { "setbackOutbound", m.setbackOutbound },
                { "setbackWork", m.setbackWork }, { "setbackReturn", m.setbackReturn },
                { "baseGold", m.baseGold }, { "demands", dem }, { "consumables", cons },
                { "firstMission", m.firstMission }, { "portraitRevs", m.memberPortraitRevs },
                { "drain", m.memberDrain }, { "strain", m.memberStrain }, { "restId", m.restId } });
        }
        j["injuries"] = nlohmann::json::array();
        for (const auto& r : injuries_) {
            j["injuries"].push_back({ { "actor", FormRefOrLegacy(r.formId) }, { "until", r.restUntilGameDays },
                { "days", r.days } });
        }
        j["reports"] = nlohmann::json::array();
        for (const auto& r : reports_) {
            nlohmann::json members = nlohmann::json::array();
            for (auto id : r.members) {
                members.push_back(FormRefOrLegacy(id));
            }
            nlohmann::json details = nlohmann::json::array();
            for (const auto& md : r.memberDetails) {
                nlohmann::json skills = nlohmann::json::array();
                for (const auto& g : md.skills) {
                    skills.push_back({ { "skill", g.skill }, { "amount", g.amount } });
                }
                details.push_back({ { "actor", FormRefOrLegacy(md.formId) }, { "name", md.name },
                    { "skills", std::move(skills) }, { "learnedSpells", md.learnedSpells },
                    { "levelsGained", md.levelsGained }, { "wantsTalk", md.wantsTalk } });
                if (md.portraitRecorded) {
                    details.back()["portraitRev"] = md.portraitRev;
                }
                if (!md.leaveAt.empty()) {
                    details.back()["leaveAt"] = md.leaveAt;
                }
                if (md.injured) {
                    details.back()["injured"] = true;
                }
                if (!md.curedOf.empty()) {
                    details.back()["curedOf"] = md.curedOf;
                    details.back()["curedWith"] = md.curedWith;
                }
            }
            nlohmann::json loot = nlohmann::json::array();
            for (const auto& line : r.loot) {
                loot.push_back({ { "name", line.name }, { "category", line.category }, { "count", line.count } });
            }
            nlohmann::json types = nlohmann::json::array();
            for (auto rt : r.rewardTypes) {
                types.push_back(static_cast<int>(rt));
            }
            j["reports"].push_back({ { "missionId", r.missionId }, { "title", r.title }, { "success", r.success },
                { "claimed", r.claimed }, { "when", r.whenGameDays }, { "summary", r.summary }, { "members", members },
                { "adventureXpGain", r.adventureXpGain }, { "adventureLevelBefore", r.adventureLevelBefore },
                { "adventureLevelAfter", r.adventureLevelAfter }, { "memberDetails", std::move(details) },
                { "loot", std::move(loot) }, { "goldLoot", r.goldLoot }, { "zone", r.zone },
                { "family", static_cast<int>(r.family) }, { "tier", r.tier }, { "difficulty", r.difficulty },
                { "rarity", r.rarity }, { "rewardTypes", std::move(types) }, { "recalled", r.recalled },
                { "restId", r.restId } });
        }
        j["parked"] = nlohmann::json::array();
        for (const auto& ref : game::ParkedRefs()) {
            j["parked"].push_back(ref);
        }
        j["waitingOutfits"] = nlohmann::json::array();
        for (const auto& ref : game::WaitingOutfitRefs()) {
            j["waitingOutfits"].push_back(ref);
        }
        j["waitingEquips"] = nlohmann::json::array();
        for (const auto& ref : game::WaitingEquipRefs()) {
            j["waitingEquips"].push_back({ { "actor", ref } });
        }
        j["gearPins"] = nlohmann::json::array();
        for (const auto& pin : game::GearPins()) {
            nlohmann::json row = { { "actor", FormRefOrLegacy(pin.follower) }, { "item", FormRefOrLegacy(pin.item) } };
            std::uint32_t enchantment = 0;
            std::string rest;
            if (SplitCopyKey(pin.copy, enchantment, rest)) {
                row["copy"] = rest;
                if (enchantment != 0) {
                    row["enchantment"] = FormRefOrLegacy(enchantment);
                }
            }
            j["gearPins"].push_back(std::move(row));
        }
        j["mutations"] = mutation::LedgerToJson(mutations_);
        j["stats"] = stats::StatsToJson(stats_);
        return j;
    }

    void Engine::FromJson(const nlohmann::json& j) {
        // SerializationInterface is only available inside the load callback; resolve without remap here,
        // ReconcileAfterLoad + ResolveRuntimeId handle FormRefs. Legacy raw IDs use current load order.
        auto parseId = [](const nlohmann::json& node) -> std::uint32_t {
            return ParseMemberId(node, nullptr);
        };

        std::lock_guard lock(mx_);
        tutorialDone_ = j.value("tutorialDone", false);
        tutorialStep_ = j.value("tutorialStep", tutorialDone_ ? 40 : 0);
        if (tutorialDone_ && tutorialStep_ < 10) {
            tutorialStep_ = 40;
        }
        if (j.contains("starterNpc")) {
            starterNpcId_ = parseId(j["starterNpc"]);
        } else {
            starterNpcId_ = j.value("starterNpcId", 0u);
        }
        // Pre-Sera-only saves may only have guildMaster; prefer that when starter is unset.
        if (starterNpcId_ == 0) {
            if (j.contains("guildMaster")) {
                starterNpcId_ = parseId(j["guildMaster"]);
            } else {
                starterNpcId_ = j.value("guildMasterId", 0u);
            }
        }
        orderRank_ = j.value("orderRank", 0);
        successes_ = j.value("successes", 0);
        if (j.contains("adventureXp")) {
            adventureXp_ = j.value("adventureXp", 0);
            orderRank_ = LevelFromXp(adventureXp_);
        } else {
            // Migrate pre-XP saves: seed XP to the floor for the saved adventure level.
            const int legacyLevel = std::max(orderRank_, 0);
            adventureXp_ = CumulativeXpForLevel(legacyLevel);
            orderRank_ = LevelFromXp(adventureXp_);
        }
        nextRefreshDays_ = j.value("nextRefreshDays", 0.0f);
        poolSeed_ = j.value("poolSeed", 1u);
        takenOffers_ = j.value("takenOffers", std::vector<std::string>{});
        nextMissionSeq_ = j.value("nextMissionSeq", 1u);
        trackSera_ = j.value("trackSera", false);
        portraitScope_ = j.value("portraitScope", "");
        if (!ValidPortraitScope(portraitScope_)) {
            portraitScope_ = MintPortraitScope();
        }
        rosterTrackKeys_.clear();
        if (j.contains("rosterTrack") && j["rosterTrack"].is_array()) {
            for (const auto& node : j["rosterTrack"]) {
                if (rosterTrackKeys_.size() >= kMaxRosterTracks) {
                    break;
                }
                std::string key;
                if (node.is_string()) {
                    key = node.get<std::string>();
                } else if (node.is_object()) {
                    model::FormRef ref;
                    from_json(node, ref);
                    if (!ref.empty()) {
                        key = ref.key();
                    }
                } else {
                    const auto id = parseId(node);
                    key = ActorKeyUnlocked(id);
                }
                if (key.empty()) {
                    continue;
                }
                if (std::find(rosterTrackKeys_.begin(), rosterTrackKeys_.end(), key) ==
                    rosterTrackKeys_.end()) {
                    rosterTrackKeys_.push_back(std::move(key));
                }
            }
        }
        skillFocusByKey_.clear();
        if (j.contains("skillFocus") && j["skillFocus"].is_array()) {
            for (const auto& node : j["skillFocus"]) {
                if (!node.is_object()) {
                    continue;
                }
                model::FormRef ref;
                from_json(node, ref);
                const auto skill = node.value("skill", "");
                if (ref.empty() || !IsValidSkillFocusKey(skill)) {
                    continue;
                }
                skillFocusByKey_[ref.key()] = skill;
            }
        }
        charLevelProgressByKey_.clear();
        if (j.contains("charLevelProgress") && j["charLevelProgress"].is_array()) {
            for (const auto& node : j["charLevelProgress"]) {
                if (!node.is_object()) {
                    continue;
                }
                model::FormRef ref;
                from_json(node, ref);
                const float progress = node.value("progress", 0.0f);
                if (ref.empty() || progress <= 0.0f) {
                    continue;
                }
                charLevelProgressByKey_[ref.key()] = progress;
            }
        }
        restTrip_ = j.value("restTrip", "");
        restUntilDays_ = j.value("restUntil", 0.0f);
        restMisses_ = std::max(j.value("restMisses", 0), 0);
        recipesFound_ = j.value("recipesFound", std::vector<int>{});
        energyByKey_.clear();
        if (const auto it = j.find("energy"); it != j.end() && it->is_array()) {
            for (const auto& node : *it) {
                const auto key = node.is_object() ? node.value("key", "") : std::string{};
                if (key.empty()) {
                    continue;
                }
                auto& e = energyByKey_[key];
                e.value = std::clamp(node.value("value", kFullEnergy), 0.0f, kFullEnergy);
                e.updatedDays = node.value("updated", 0.0f);
                e.leaveUntil = node.value("leaveUntil", 0.0f);
                e.leaveDays = node.value("leaveDays", 0.0f);
                e.round = node.value("round", false);
                e.inn = node.value("inn", "");
                e.boonPercent = std::clamp(node.value("boon", 0.0f), 0.0f, 100.0f);
                e.boonMissions = std::max(node.value("boonMissions", 0), 0);
            }
        }
        mutationChancePercent_ = j.value("mutationChancePercent", -1);
        if (mutationChancePercent_ > 100) {
            mutationChancePercent_ = 100;
        }
        mutationWeightOverrides_.clear();
        if (j.contains("mutationWeights") && j["mutationWeights"].is_object()) {
            for (auto it = j["mutationWeights"].begin(); it != j["mutationWeights"].end(); ++it) {
                if (!it.value().is_number()) {
                    continue;
                }
                if (mutation::MutIdFromName(it.key()) == mutation::MutId::None) {
                    continue;
                }
                mutationWeightOverrides_[it.key()] = it.value().get<float>();
            }
        }
        active_.clear();
        if (j.contains("active")) {
            for (const auto& a : j["active"]) {
                ActiveMission m;
                m.id = a.value("id", "");
                m.offerId = a.value("offerId", "");
                m.title = a.value("title", "");
                SanitizeHudText(m.title);
                m.family = static_cast<Family>(a.value("family", 0));
                m.tier = a.value("tier", 1);
                m.memberFormIds.clear();
                m.memberPortraitRevs.clear();
                m.restId = a.value("restId", "");
                if (a.contains("members")) {
                    // portraitRevs runs alongside members; drop a rev with its lost member.
                    std::vector<std::uint64_t> revs;
                    if (a.contains("portraitRevs") && a["portraitRevs"].is_array()) {
                        for (const auto& r : a["portraitRevs"]) {
                            revs.push_back(r.is_number_unsigned() ? r.get<std::uint64_t>() : 0);
                        }
                    }
                    const bool haveRevs = revs.size() == a["members"].size();
                    const auto drain = a.value("drain", std::vector<float>{});
                    const bool haveDrain = drain.size() == a["members"].size();
                    const auto strain = a.value("strain", std::vector<float>{});
                    const bool haveStrain = strain.size() == a["members"].size();
                    std::size_t mi = 0;
                    for (const auto& mem : a["members"]) {
                        const auto rev = haveRevs ? revs[mi] : 0;
                        const auto cost = haveDrain ? drain[mi] : 0.0f;
                        const auto tired = haveStrain ? strain[mi] : 0.0f;
                        ++mi;
                        if (auto id = parseId(mem)) {
                            m.memberFormIds.push_back(id);
                            if (haveRevs) {
                                m.memberPortraitRevs.push_back(rev);
                            }
                            if (haveDrain) {
                                m.memberDrain.push_back(cost);
                            }
                            if (haveStrain) {
                                m.memberStrain.push_back(tired);
                            }
                        } else {
                            logger::warn("Load: mission {} ({}) lost a member, not found: {}", m.id, m.title,
                                mem.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace));
                        }
                    }
                }
                m.startGameDays = a.value("start", 0.0f);
                m.endGameDays = a.value("end", 0.0f);
                m.durationHours = a.value("durationHours", 0.0f);
                if (m.durationHours <= 0.0f && m.endGameDays > m.startGameDays) {
                    m.durationHours = (m.endGameDays - m.startGameDays) * 24.0f;
                }
                m.successChance = a.value("chance", 50.0f);
                m.goldSpent = a.value("goldSpent", 0);
                m.pending = a.value("pending", false);
                m.completed = a.value("completed", false);
                m.success = a.value("success", false);
                m.claimed = a.value("claimed", false);
                m.recalled = a.value("recalled", false);
                m.goldLoot = a.value("goldLoot", 0);
                m.loot.clear();
                if (a.contains("loot")) {
                    for (const auto& item : a["loot"]) {
                        StagedItem s;
                        s.plugin = item.value("plugin", "Skyrim.esm");
                        if (item.contains("formId")) {
                            if (item["formId"].is_string()) {
                                s.localId = static_cast<std::uint32_t>(std::stoul(item["formId"].get<std::string>(), nullptr, 0)) &
                                            0xFFFFFFu;
                            } else {
                                s.localId = item["formId"].get<std::uint32_t>() & 0xFFFFFFu;
                            }
                        }
                        s.count = item.value("count", 1);
                        s.category = item.value("category", "");
                        s.critical = item.value("critical", false);
                        s.customName = item.value("customName", "");
                        s.enchPlugin = item.value("enchPlugin", "");
                        if (item.contains("enchFormId")) {
                            if (item["enchFormId"].is_string()) {
                                s.enchLocalId = static_cast<std::uint32_t>(
                                                    std::stoul(item["enchFormId"].get<std::string>(), nullptr, 0)) &
                                                0xFFFFFFu;
                            } else {
                                s.enchLocalId = item["enchFormId"].get<std::uint32_t>() & 0xFFFFFFu;
                            }
                        }
                        m.loot.push_back(s);
                    }
                }
                m.tags.clear();
                if (a.contains("tags")) {
                    for (const auto& t : a["tags"]) {
                        if (t.is_string()) {
                            m.tags.push_back(t.get<std::string>());
                        }
                    }
                }
                m.difficulty = a.value("difficulty", 3);
                m.rarity = a.value("rarity", m.tier);
                m.haulDeposited = a.value("haulDeposited", false);
                m.rewardTypes.clear();
                if (a.contains("rewardTypes")) {
                    for (const auto& t : a["rewardTypes"]) {
                        m.rewardTypes.push_back(static_cast<RewardType>(t.get<int>()));
                    }
                }
                m.zone = a.value("zone", "");
                m.requirement = a.value("requirement", 100.0f);
                m.workHours = a.value("workHours", 0.0f);
                if (m.workHours <= 0.0f && m.durationHours > 0.0f) {
                    m.workHours = m.durationHours;
                }
                m.oneWayHours = a.value("oneWayHours", 0.0f);
                if (m.oneWayHours <= 0.0f && m.durationHours > m.workHours) {
                    m.oneWayHours = std::max(0.0f, (m.durationHours - m.workHours) * 0.5f);
                }
                // Legacy saves: no retroactive delays on in-flight missions.
                m.delayOutbound = a.value("delayOutbound", 0.0f);
                m.delayWork = a.value("delayWork", 0.0f);
                m.delayReturn = a.value("delayReturn", 0.0f);
                m.setbackOutbound = a.value("setbackOutbound", "");
                m.setbackWork = a.value("setbackWork", "");
                m.setbackReturn = a.value("setbackReturn", "");
                m.baseGold = a.value("baseGold", 0);
                m.firstMission = a.value("firstMission", false);
                m.demands.clear();
                if (a.contains("demands")) {
                    for (const auto& d : a["demands"]) {
                        SkillDemand dem;
                        dem.actorValue = d.value("actorValue", 0u);
                        dem.label = d.value("label", "");
                        dem.minimum = d.value("minimum", 25.0f);
                        m.demands.push_back(std::move(dem));
                    }
                }
                m.consumables.clear();
                if (a.contains("consumables") && a["consumables"].is_array()) {
                    for (const auto& c : a["consumables"]) {
                        StagedConsumable sc;
                        if (c.contains("memberFormId")) {
                            sc.memberFormId = parseId(c["memberFormId"]);
                        } else {
                            sc.memberFormId = c.value("member", 0u);
                        }
                        sc.plugin = c.value("plugin", "");
                        if (c.contains("formId")) {
                            if (c["formId"].is_string()) {
                                sc.localId = static_cast<std::uint32_t>(
                                                 std::stoul(c["formId"].get<std::string>(), nullptr, 0)) &
                                             0xFFFFFFu;
                            } else {
                                sc.localId = c["formId"].get<std::uint32_t>() & 0xFFFFFFu;
                            }
                        } else {
                            sc.localId = c.value("localId", 0u) & 0xFFFFFFu;
                        }
                        if (c.contains("runtimeFormId")) {
                            if (c["runtimeFormId"].is_string()) {
                                sc.formId = static_cast<std::uint32_t>(
                                    std::stoul(c["runtimeFormId"].get<std::string>(), nullptr, 0));
                            } else {
                                sc.formId = c.value("runtimeFormId", 0u);
                            }
                        }
                        sc.name = c.value("name", "");
                        sc.quality = c.value("quality", 0.0f);
                        sc.appropriateness = c.value("appropriateness", 0.0f);
                        sc.power = c.value("power", 0.0f);
                        sc.treatMut = c.value("treatMut", "");
                        const bool resolvable =
                            (!sc.plugin.empty() && sc.localId != 0) || sc.formId != 0;
                        if (sc.memberFormId != 0 && resolvable) {
                            m.consumables.push_back(std::move(sc));
                        }
                    }
                }
                active_.push_back(std::move(m));
            }
        }
        injuries_.clear();
        if (j.contains("injuries")) {
            for (const auto& r : j["injuries"]) {
                std::uint32_t id = 0;
                if (r.contains("actor")) {
                    id = parseId(r["actor"]);
                } else {
                    id = r.value("formId", 0u);
                }
                injuries_.push_back({ id, r.value("until", 0.0f), r.value("days", 0.0f) });
            }
        }
        reports_.clear();
        if (j.contains("reports")) {
            for (const auto& r : j["reports"]) {
                ReportEntry e;
                e.missionId = r.value("missionId", "");
                e.title = r.value("title", "");
                SanitizeHudText(e.title);
                e.success = r.value("success", false);
                e.claimed = r.value("claimed", false);
                e.whenGameDays = r.value("when", 0.0f);
                e.summary = r.value("summary", "");
                SanitizeHudText(e.summary);
                e.adventureXpGain = r.value("adventureXpGain", 0);
                e.adventureLevelBefore = r.value("adventureLevelBefore", 0);
                e.adventureLevelAfter = r.value("adventureLevelAfter", 0);
                e.goldLoot = r.value("goldLoot", 0);
                e.zone = r.value("zone", "");
                SanitizeHudText(e.zone);
                e.family = static_cast<Family>(r.value("family", 0));
                e.tier = r.value("tier", 0);
                e.difficulty = r.value("difficulty", 0);
                e.rarity = r.value("rarity", 0);
                e.recalled = r.value("recalled", false);
                e.restId = r.value("restId", "");
                if (r.contains("rewardTypes")) {
                    for (const auto& t : r["rewardTypes"]) {
                        e.rewardTypes.push_back(static_cast<RewardType>(t.get<int>()));
                    }
                }
                if (r.contains("members")) {
                    for (const auto& mem : r["members"]) {
                        if (auto id = parseId(mem)) {
                            e.members.push_back(id);
                        }
                    }
                }
                if (r.contains("memberDetails")) {
                    for (const auto& md : r["memberDetails"]) {
                        MemberReport mr;
                        if (md.contains("actor")) {
                            mr.formId = parseId(md["actor"]);
                        }
                        mr.name = md.value("name", "");
                        mr.wantsTalk = md.value("wantsTalk", false);
                        mr.levelsGained = md.value("levelsGained", 0);
                        mr.leaveAt = md.value("leaveAt", "");
                        mr.injured = md.value("injured", false);
                        mr.curedOf = md.value("curedOf", "");
                        mr.curedWith = md.value("curedWith", "");
                        if (md.contains("portraitRev") && md["portraitRev"].is_number_unsigned()) {
                            mr.portraitRecorded = true;
                            mr.portraitRev = md["portraitRev"].get<std::uint64_t>();
                        }
                        if (md.contains("skills")) {
                            for (const auto& g : md["skills"]) {
                                mr.skills.push_back({ g.value("skill", ""), g.value("amount", 0.0f) });
                            }
                        }
                        if (md.contains("learnedSpells")) {
                            for (const auto& s : md["learnedSpells"]) {
                                if (s.is_string()) {
                                    mr.learnedSpells.push_back(s.get<std::string>());
                                }
                            }
                        }
                        e.memberDetails.push_back(std::move(mr));
                    }
                }
                if (r.contains("loot")) {
                    for (const auto& line : r["loot"]) {
                        e.loot.push_back({ line.value("name", ""), line.value("category", ""), line.value("count", 1) });
                    }
                }
                reports_.push_back(std::move(e));
            }
        }
        if (j.contains("parked")) {
            std::vector<model::FormRef> parked;
            for (const auto& p : j["parked"]) {
                if (p.is_object()) {
                    model::FormRef ref;
                    from_json(p, ref);
                    parked.push_back(ref);
                }
            }
            game::RestoreParkedRefs(parked);
        }
        if (j.contains("waitingOutfits") && j["waitingOutfits"].is_array()) {
            std::vector<model::FormRef> waiting;
            for (const auto& node : j["waitingOutfits"]) {
                model::FormRef ref;
                from_json(node, ref);
                waiting.push_back(ref);
            }
            game::RestoreWaitingOutfits(waiting);
        }
        if (const auto it = j.find("waitingEquips"); it != j.end() && it->is_array()) {
            std::vector<model::FormRef> equips;
            for (const auto& node : *it) {
                if (node.is_object() && node.contains("actor")) {
                    from_json(node["actor"], equips.emplace_back());
                }
            }
            game::RestoreWaitingEquips(equips);
        }
        std::vector<game::GearPin> pins;
        if (const auto it = j.find("gearPins"); it != j.end() && it->is_array()) {
            for (const auto& node : *it) {
                try {
                    game::GearPin pin{ parseId(node.at("actor")), parseId(node.at("item")), {} };
                    if (const auto rest = node.value("copy", ""); !rest.empty()) {
                        const bool enchanted = node.contains("enchantment");
                        const auto enchantment = enchanted ? parseId(node["enchantment"]) : 0u;
                        if (enchanted && enchantment == 0) {
                            continue;  // its mod is gone, and so is that copy
                        }
                        pin.copy = MakeCopyKey(enchantment, rest);
                    }
                    if (pin.follower != 0 && pin.item != 0) {
                        pins.push_back(std::move(pin));
                    }
                } catch (const std::exception& e) {
                    logger::warn("Load: skipped a pinned item: {}", e.what());
                }
            }
        }
        game::RestoreGearPins(std::move(pins));
        mutations_.clear();
        if (j.contains("mutations")) {
            mutation::LedgerFromJson(j["mutations"], mutations_);
            mutation::SanitizePendingTalks(mutations_);
        }
        if (const auto it = j.find("stats"); it != j.end() && it->is_object()) {
            stats_ = stats::StatsFromJson(*it);
        } else {
            // Save from before stats existed: keep what its reports still remember.
            std::map<std::string, std::vector<std::string>> heldTraits;
            for (const auto& [key, st] : mutations_.followers) {
                for (auto id : st.muts) {
                    heldTraits[key].emplace_back(mutation::MutIdName(id));
                }
            }
            stats::Backfill(stats_, reports_, successes_, NowDays(),
                [this](std::uint32_t id) { return ActorKeyUnlocked(id); }, heldTraits);
            logger::info("Stats: first load with tracking, {} earlier wins", successes_);
        }
        logger::info("Stats: {}", stats::Summary(stats_));
        // Do not reseed — ReconcileAfterLoad rebuilds from poolSeed_.
    }
}
