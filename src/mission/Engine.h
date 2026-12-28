#pragma once

#include "mission/Score.h"
#include "mission/Stamina.h"
#include "mission/Types.h"
#include "model/FormRef.h"
#include "mutation/Bonds.h"
#include "mutation/State.h"
#include "stats/Stats.h"

#include <mutex>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>
#include <nlohmann/json.hpp>

namespace nffa::mission {
    class Engine {
    public:
        static Engine& Get();

        void ResetAll();       // debug reset: wipe state and send mission members home now
        void RevertForLoad();  // save load / new game: wipe state, never move anyone
        void Tick();
        void ReconcileAfterLoad();  // return stray parked followers; rebuild offers from seed

        bool TutorialDone() const;
        void SetTutorialDone(bool v);

        int TutorialStep() const;
        void SetTutorialStep(int step);

        // Sera is always guild master; id matches StarterNpcId once tutorial binds her.
        std::uint32_t GuildMasterId() const;
        std::uint32_t StarterNpcId() const;
        void SetStarterNpcId(std::uint32_t id);

        bool TrackSera() const;
        void SetTrackSera(bool v);

        // Manual roster map markers (cap 3). Toggle returns: "on", "off", "full", "".
        static constexpr std::size_t kMaxRosterTracks = 3;
        bool IsRosterTracked(std::uint32_t formId) const;
        std::string ToggleRosterTrack(std::uint32_t formId);
        void SyncRosterTrack();
        std::int32_t RosterTrackActorCount() const;
        RE::Actor* RosterTrackActorAt(std::int32_t index) const;
        std::int32_t RosterTrackSignature() const;

        // One starred trainable skill per follower (board Skills tab). Empty = none.
        // skillKey is a SkillFocus key (e.g. "Destruction"); empty clears.
        std::string GetSkillFocus(std::uint32_t formId) const;
        // Returns "ok", "bad", or "".
        std::string SetSkillFocus(std::uint32_t formId, std::string_view skillKey);
        // If no focus is set, star the highest permanent trainable skill and persist it.
        // Returns the focus key (existing or newly defaulted); empty if actor/key unavailable.
        std::string EnsureSkillFocus(std::uint32_t formId);
        // Banked skill-gain pool toward next character level (0 if none).
        float CharLevelProgress(std::uint32_t formId) const;

        int OrderRank() const;       // adventure level (from XP)
        int Successes() const;       // vanity win counter
        int AdventureXp() const;

        std::vector<MissionOffer> Offers() const;
        void RefreshOffers(bool force = false);
        bool SkipOffer(const std::string& offerId);

        std::vector<ActiveMission> Active() const;
        std::vector<ReportEntry> Reports() const;
        std::vector<InjuryRecord> Injuries() const;

        bool IsInjured(std::uint32_t formId) const;
        float InjuryRemainingHours(std::uint32_t formId) const;
        // How far healed, 0-1.
        float InjuryDone(std::uint32_t formId) const;
        bool HasUnclaimedLoot(std::uint32_t formId) const;

        // Energy: missions use it up, rest at home brings it back. Out of it, they take leave at an inn.
        struct EnergyView {
            float value = kFullEnergy;
            bool tired = false;       // too little to go on a mission without more risk
            float leaveHours = 0.0f;  // > 0 while on leave: no missions
            float leaveDone = 0.0f;   // share of the leave behind them, 0 to 1
            std::string leaveAt;      // the inn's name, or "home"
            float boonPercent = 0.0f;  // from an R&R trip
            int boonMissions = 0;
        };
        EnergyView EnergyOf(std::uint32_t formId) const;

        // Someone on leave at an inn gets a drink from the player: one day less leave, once per leave.
        bool BuyRound(RE::Actor* guest);

        // Alchemy contracts bring back a cure recipe until they are all known.
        bool RecipesMissing() const;

        // Debug commands.
        std::string DebugSetEnergy(std::uint32_t formId, float percent);  // 0 sends them on leave
        std::string DebugEndLeave();
        std::string DebugPostRest();  // each call posts the next trip

        nlohmann::json PreviewTeam(const std::string& offerId, const std::vector<std::uint32_t>& memberIds);
        nlohmann::json PreviewPending(const std::string& missionId, const std::vector<std::uint32_t>& memberIds);
        std::string StartMission(const std::string& offerId, const std::vector<std::uint32_t>& memberIds);
        // Swap the team on a pending outing before Dispatch (gold charged on Dispatch).
        std::string UpdatePendingMission(const std::string& missionId, const std::vector<std::uint32_t>& memberIds);
        // Charge unpaid pending gold, then start clocks + PathTo send-off (Dispatch only — not board close/load).
        // Returns "ok" or an error (board stays open on failure).
        std::string ActivatePendingMissions();
        std::string RecallMission(const std::string& missionId);

        // Pack one consumable per follower from the player inventory (taken immediately).
        // Pass offerId for pre-Plan draft escrow, or missionId for a pending outing.
        // On an R&R trip: one row per cure and trait of memberFormId, and what to look for when it isn't carried.
        nlohmann::json ListPlayerConsumables(const std::string& offerId, const std::string& missionId,
            std::uint32_t memberFormId = 0);
        // treatMut: the MutId name to cure, R&R trips only.
        std::string SetConsumable(const std::string& offerId, const std::string& missionId,
            std::uint32_t memberFormId, const std::string& plugin, std::uint32_t localId,
            std::uint32_t formId = 0, const std::string& treatMut = {});
        std::string ClearConsumable(const std::string& offerId, const std::string& missionId,
            std::uint32_t memberFormId);
        // Return every draft-escrow item to the player (Clear staging / offer switch).
        void ReleaseDraftConsumables();
        nlohmann::json DraftConsumablesJson() const;
        std::string ForceComplete(const std::string& missionId, bool success);
        // Brings followers left in the hold or without a body to the player; returns how many.
        std::size_t UnstickFollowers();
        // Deposit all unclaimed hauls into Order Haul chest and open it (does not finalize claim).
        std::string OpenHaulForSpeaker(std::uint32_t speakerFormId);
        // Sell remaining staged haul in the chest for gold and mark all pending claims settled.
        std::string SellHaulRemainder(std::uint32_t speakerFormId);
        // Legacy name — same as SellHaulRemainder.
        std::string ClaimForSpeaker(std::uint32_t speakerFormId);
        // After the player empties the haul chest, pay virtual gold and clear all pending claims.
        bool TryAutoSettleEmptyHaul();

        void OnFollowerReacquired(std::uint32_t formId);

        // Discovery-first mutations: activate for vices (reveals via dialogue).
        void OnFollowerActivated(std::uint32_t formId);

        // Portrait booth: re-apply stored RaceMenu overlays onto the preview clone.
        void SyncCloneOverlays(RE::Actor* subject, RE::Actor* clone, bool allowRebuild);
        // The clone of someone whose head was rebuilt gets their baked face tint too (TickFaceTints).
        void SyncCloneFaceTint(RE::Actor* subject, RE::Actor* clone);

        // Talk-required returns: quest markers + WantsWord dialogue.
        void SyncTalkTrack();
        std::int32_t PendingTalkActorCount() const;
        RE::Actor* PendingTalkActorAt(std::int32_t index) const;
        // Stable hash of who still wants a word — Papyrus rebuilds the quest when it changes.
        std::int32_t PendingTalkSignature() const;
        void DeliverTalkReveal(RE::Actor* speaker);

        // Debug History tab only — full ledger + event lines (names resolved when possible).
        nlohmann::json MutationsDebugJson() const;
        // Debug: strip one follower's mutations and restore appearance (hair/eyes/overlays/morphs/boons).
        // Prefer stable ledger `key` (plugin:localId); formId is a fallback. Returns "ok" or a short error.
        std::string ClearFollowerMutations(const std::string& key, std::uint32_t formId = 0);

        // WereReal temp Beast Form — combat sink / debug board.
        void TryWereBeastForm(std::uint32_t formId);
        std::string ForceWereBeastForm(const std::string& key, std::uint32_t formId, bool enter);

        nlohmann::json ToJson() const;
        void FromJson(const nlohmann::json& j);

        // Opaque per-save folder id under OutputRoot/saves/<scope>/ for portraits.
        // Minted on first use / load when missing; persists across Save As via cosave.
        std::string PortraitScope() const;
        std::string EnsurePortraitScope();

        // Achievement groundwork (doc/STATS.md). Empty key / no match = Order total only.
        void CountStat(const std::string& followerKey, const std::string& name);
        void CountStat(std::uint32_t formId, const std::string& name);
        void CountPortraitSaved(const std::string& stem, bool importedPose);

        // Staged teams follow their members' current gear and supplies until Dispatch.
        void RefreshPendingOdds();
        // Re-read scoring.json and re-rate the open contracts.
        void ReloadScoring();


        // -1 = default tier table; 0..100 = absolute any-change percent (100 also forces a second try).
        int MutationChancePercent() const;
        void SetMutationChancePercent(int percent);

        // Per-mut absolute weight overrides (Config). Empty / missing id = catalog default.
        // weight < 0 clears; 0 excludes; >0 forces that absolute weight (injects past tier filters).
        float MutationWeightOverride(const std::string& mutName) const;  // -1 if auto
        void SetMutationWeightOverride(const std::string& mutName, float weight);
        void ClearMutationWeightOverrides();
        // Sets one mut to `weight`, all others to 0, and any-chance to 100%.
        void SoloMutationWeight(const std::string& mutName, float weight = 100.0f);
        nlohmann::json MutationWeightConfigJson() const;

    private:
        std::vector<std::uint32_t> WipeState();  // clears everything; returns members of unfinished missions
        Engine() = default;
        float NowDays() const;
        // A copy as the board shows it: the first mission's cut already applied.
        std::optional<MissionOffer> FindOfferUnlocked(const std::string& id) const;
        // Nothing staged now and nothing ever dispatched: offers get ApplyFirstMission.
        bool FirstMissionUnlocked() const;
        ActiveMission* FindActiveUnlocked(const std::string& id);
        // forced: debug completion; kept on record but left out of the stat counters.
        void CompleteMissionUnlocked(ActiveMission& m, bool success, bool forced = false);
        // R&R trips always go well: energy back, one cure each, closer friends, no loot, XP or mutations.
        void CompleteRestUnlocked(ActiveMission& m);
        // Why this follower can't go on exceptMission (or a new one); empty when they can. onTrip: it is an R&R
        // trip, which also takes people who are on leave.
        std::string MemberBlockUnlocked(std::uint32_t formId, const std::string& exceptMission, bool onTrip) const;
        bool AwayUnlocked(std::uint32_t formId) const;  // on a dispatched mission or trip
        // Whether these two could fall for each other.
        bool RomanceOkUnlocked(RE::Actor* a, RE::Actor* b, const std::string& keyA, const std::string& keyB);
        // History, rings and vows after a bond changed. record is the mission's; trips have none.
        void AfterBondUnlocked(RE::Actor* a, RE::Actor* b, const std::string& keyA, const std::string& keyB,
            const mutation::BondBumpResult& bump, mutation::RelKind kindBefore, const std::string& title, bool success,
            std::mt19937& rng, stats::MissionRecord* record);
        // Everyone on a trip gets closer. Returns a hint for the report that names nobody; may be empty.
        std::string WarmBondsUnlocked(const ActiveMission& m, const std::vector<std::string>& keys, std::mt19937& rng);
        // Percent of their energy this offer would cost them, with the team's best boon.
        float DrainForUnlocked(std::uint32_t formId, const MissionOffer& offer, float boonPercent) const;
        // The best R&R boon among them, in percent. One member's is enough for the whole team.
        float TeamBoonUnlocked(const std::vector<std::uint32_t>& memberIds) const;
        // Recovery at home, ends of leave, and who is at an inn.
        void TickEnergyUnlocked();
        // Ran out as of endedDays, for this many days. Returns where they went ("" when the leave is already over).
        std::string BeginLeaveUnlocked(std::uint32_t formId, const std::string& key, Energy& energy, float endedDays,
            float days);
        void EndLeaveUnlocked(const std::string& key, Energy& energy);
        void PostRestUnlocked();  // the R&R card, first on the board while it is up
        void SyncRecipesUnlocked();
        void SyncCursesUnlocked();  // whoever carries a cursed weapon has the curse
        nlohmann::json CureRowsUnlocked(std::uint32_t memberFormId) const;
        std::string PackCureUnlocked(RE::TESForm* form, std::uint32_t memberFormId, const std::string& treatMut,
            StagedConsumable& out) const;
        // What both a finished and a recalled mission put on record.
        stats::MissionRecord MissionRecordUnlocked(const ActiveMission& m, const char* outcome) const;
        void ClearInjuryIfDueUnlocked();
        std::int32_t ChargeGold(const MissionOffer& offer, std::int32_t& goldSpentOut);
        void RefreshOffersUnlocked(bool force);
        bool TakeOfferUnlocked(const std::string& offerId);  // off the board until the next refresh
        void ReturnOfferUnlocked(const std::string& offerId);  // undo Take, unless the board rerolled since
        std::string RecallMissionUnlocked(const std::string& missionId);
        // If outDeparts is set, fills member/zone pairs for BeginMissionDepart after the lock.
        void ActivatePendingMissionsUnlocked(
            std::vector<std::pair<std::vector<std::uint32_t>, std::string>>* outDeparts = nullptr);
        MissionOffer OfferSnapshotFromActive(const ActiveMission& m) const;
        nlohmann::json PreviewAgainstOfferUnlocked(const MissionOffer& offer,
            const std::vector<std::uint32_t>& memberIds, const std::vector<StagedConsumable>& consumables);
        nlohmann::json PreviewTeamUnlocked(const std::string& offerId, const std::vector<std::uint32_t>& memberIds);
        nlohmann::json PreviewPendingUnlocked(const std::string& missionId,
            const std::vector<std::uint32_t>& memberIds);
        std::string UpdatePendingMissionUnlocked(const std::string& missionId,
            const std::vector<std::uint32_t>& memberIds);
        float ConsumablePowerForMember(const std::vector<StagedConsumable>& consumables,
            std::uint32_t memberFormId) const;
        std::vector<StagedConsumable> DraftConsumablesForMembers(
            const std::vector<std::uint32_t>& memberIds) const;
        void ReleaseDraftConsumablesUnlocked();
        void ReturnConsumablesUnlocked(std::vector<StagedConsumable>& items);
        void PruneConsumablesToMembers(std::vector<StagedConsumable>& items,
            const std::vector<std::uint32_t>& memberIds, bool returnRemoved);
        std::string ActorKeyUnlocked(std::uint32_t formId) const;
        // Caller holds mx_. Stars highest permanent skill when focus is empty.
        std::string EnsureSkillFocusUnlocked(std::uint32_t formId);
        // Traits and withdrawal scale only their owner's Power.
        float TraitFactorUnlocked(std::uint32_t formId, const MissionOffer& offer) const;
        // Per stored follower: what their traits, and their bonds with this team, do to their Power on the offer.
        nlohmann::json RosterAdjustmentsUnlocked(const MissionOffer& offer,
            const std::vector<std::uint32_t>& memberIds) const;
        void RefreshPendingOddsUnlocked();
        void ApplyTrackSera();
        void SyncTalkTrackUnlocked();
        // Sera's Settle / Sell lines show only while a successful run's haul is unclaimed.
        void SyncHaulReadyUnlocked();
        void SyncRosterTrackUnlocked();
        std::vector<std::string> PendingTalkKeysUnlocked() const;
        std::vector<std::string> RosterTrackKeysUnlocked() const;
        RE::Actor* ActorFromKeyUnlocked(const std::string& key) const;
        std::int32_t HashKeysUnlocked(const std::vector<std::string>& keys) const;
        // Push undeposited success hauls into the Order Haul chest (items only).
        int DepositPendingHaulsUnlocked(RE::TESObjectREFR* chest);
        // Pay goldLoot + liquidate remainder for every unclaimed success; erase them.
        std::string SettleAllPendingHaulsUnlocked(bool liquidateRemainder);

        mutable std::recursive_mutex mx_;
        bool tutorialDone_ = false;
        int tutorialStep_ = 0;
        std::uint32_t starterNpcId_ = 0;
        int orderRank_ = 0;
        int successes_ = 0;
        int adventureXp_ = 0;
        float nextRefreshDays_ = 0.0f;
        std::uint32_t poolSeed_ = 1;
        // Offers planned or skipped since the last refresh. Loading rebuilds the pool from its seed,
        // so these are taken out again.
        std::vector<std::string> takenOffers_;
        // The R&R card: its trip and how long it stays. Outlives the 4-hour refresh. Empty = none up.
        std::string restTrip_;
        float restUntilDays_ = 0.0f;
        int restMisses_ = 0;  // board refreshes since the last card
        std::vector<int> recipesFound_;  // CureDef::recipeSlot
        std::unordered_map<std::string, Energy> energyByKey_;  // ActorKey; missing = fully rested
        std::uint32_t nextMissionSeq_ = 1;
        std::vector<MissionOffer> offers_;
        std::vector<ActiveMission> active_;
        std::vector<ReportEntry> reports_;
        std::vector<InjuryRecord> injuries_;
        bool trackSera_ = false;
        std::vector<std::string> rosterTrackKeys_;  // stable ActorKey order; max kMaxRosterTracks
        std::unordered_map<std::string, std::string> skillFocusByKey_;  // ActorKey → SkillFocus key
        std::unordered_map<std::string, float> charLevelProgressByKey_;  // ActorKey → skill-gain pool
        int mutationChancePercent_ = -1;  // -1 auto; 0..100 absolute
        std::unordered_map<std::string, float> mutationWeightOverrides_;
        mutation::Ledger mutations_;
        stats::Stats stats_;
        // mutable: ToJson may mint on first save while remaining const.
        mutable std::string portraitScope_;  // 16 lowercase hex; empty until Ensure / load

        // Pre-Plan pack escrow: items already removed from the player.
        std::vector<std::uint32_t> revertedMembers_;  // on mission before the last load
        std::string draftOfferId_;
        std::unordered_map<std::uint32_t, StagedConsumable> draftConsumables_;
    };
}
