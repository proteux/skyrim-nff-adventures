#pragma once

#include "mission/Types.h"

#include <nlohmann/json.hpp>

namespace nffa::mission {
    class Engine {
    public:
        static Engine& Get();

        void ResetAll();
        void Tick();  // call periodically; completes due missions

        bool TutorialDone() const { return tutorialDone_; }
        void SetTutorialDone(bool v);

        // Journal tutorial progress: 0 meet Sera, 10 open board, 20 start mission, 30 claim, 40 done.
        int TutorialStep() const { return tutorialStep_; }
        void SetTutorialStep(int step);

        std::uint32_t GuildMasterId() const { return guildMasterId_; }
        void SetGuildMasterId(std::uint32_t id);
        std::uint32_t StarterNpcId() const { return starterNpcId_; }
        void SetStarterNpcId(std::uint32_t id);

        int OrderRank() const { return orderRank_; }
        int Successes() const { return successes_; }

        const std::vector<MissionOffer>& Offers() const { return offers_; }
        void RefreshOffers(bool force = false);
        bool SkipOffer(const std::string& offerId);

        const std::vector<ActiveMission>& Active() const { return active_; }
        const std::vector<ReportEntry>& Reports() const { return reports_; }
        const std::vector<InjuryRecord>& Injuries() const { return injuries_; }

        bool IsInjured(std::uint32_t formId) const;
        float InjuryRemainingHours(std::uint32_t formId) const;
        bool HasUnclaimedLoot(std::uint32_t formId) const;

        nlohmann::json PreviewTeam(const std::string& offerId, const std::vector<std::uint32_t>& memberIds);
        std::string StartMission(const std::string& offerId, const std::vector<std::uint32_t>& memberIds);
        std::string RecallMission(const std::string& missionId);
        std::string ForceComplete(const std::string& missionId, bool success);
        std::string ClaimForSpeaker(std::uint32_t speakerFormId);

        void OnFollowerReacquired(std::uint32_t formId);  // NFF summon/home/dismiss → cancel

        nlohmann::json ToJson() const;
        void FromJson(const nlohmann::json& j);

        bool ShowChanceDetails() const { return showChanceDetails_; }
        void SetShowChanceDetails(bool v) { showChanceDetails_ = v; }

    private:
        Engine() = default;
        float NowDays() const;
        const MissionOffer* FindOffer(const std::string& id) const;
        ActiveMission* FindActive(const std::string& id);
        void CompleteMission(ActiveMission& m, bool success);
        void ClearInjuryIfDue();
        std::int32_t ChargeSupplies(const MissionOffer& offer, std::int32_t& goldSpentOut);

        bool tutorialDone_ = false;
        int tutorialStep_ = 0;
        std::uint32_t guildMasterId_ = 0;
        std::uint32_t starterNpcId_ = 0;
        int orderRank_ = 0;
        int successes_ = 0;
        float nextRefreshDays_ = 0.0f;
        std::uint32_t poolSeed_ = 1;
        std::vector<MissionOffer> offers_;
        std::vector<ActiveMission> active_;
        std::vector<ReportEntry> reports_;
        std::vector<InjuryRecord> injuries_;
        bool showChanceDetails_ = false;
    };
}
