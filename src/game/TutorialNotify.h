#pragma once

namespace nffa::game {
    // Call nffa_MainQuest methods from the game thread after board/start/claim advances.
    void NotifyMainQuest(const char* functionName);
    // Call nffa_TrackSera ShowTrack / HideTrack for the map marker.
    void NotifyTrackSera(const char* functionName);
    // Call nffa_TalkFollowers SyncFromNative for talk-required map objectives.
    void NotifyTalkFollowers(const char* functionName);
    // Call nffa_TrackFollowers SyncFromNative for manual roster map markers.
    void NotifyRosterTrack(const char* functionName);
    // Nested SKSE tasks: wait for RelocateActor Enable, then ForceRefreshTracked on both.
    void ScheduleForceRefreshTrackers();
}
