Scriptname NFFAdventures Hidden

Function OpenBoard() Global Native
Function CompleteTutorial(Actor akStarter) Global Native
Bool Function OpenHaul(Actor akSpeaker) Global Native
Bool Function SellHaulRemainder(Actor akSpeaker) Global Native
Bool Function ClaimFromSpeaker(Actor akSpeaker) Global Native
Bool Function NffIsPresent() Global Native
Function CacheNormalChest(Actor akActor, ObjectReference akChest) Global Native
; The forms without empty entries, and without armor that would take a pinned piece's place.
Form[] Function WithoutLockedGear(Actor akActor, Form[] akForms) Global Native
Function CacheHomeChest(Actor akActor, ObjectReference akChest) Global Native
Function CacheHomeMarker(Actor akActor, ObjectReference akMarker) Global Native
Int Function BeginStoredRoster() Global Native
Function RegisterStoredFollower(Actor akActor, Int aiPass) Global Native
Function CommitStoredRoster(Int aiPass) Global Native
Function SyncGuildMasterTalk() Global Native
Function TickEngine() Global Native
Int Function GetTutorialStep() Global Native
Int Function CountFollowersForInvite() Global Native
Function SetTutorialStep(Int aiStep) Global Native
Function CapturePortrait() Global Native
Int Function GetPendingTalkCount() Global Native
Actor Function GetPendingTalkActor(Int aiIndex) Global Native
Int Function GetPendingTalkSignature() Global Native
Function DeliverTalkReveal(Actor akSpeaker) Global Native
Bool Function BuyRound(Actor akGuest) Global Native
Int Function GetRosterTrackCount() Global Native
Actor Function GetRosterTrackActor(Int aiIndex) Global Native
Int Function GetRosterTrackSignature() Global Native

; Overlay helpers live in nffa_OverlayUtil — C++ DispatchStaticCall cannot reliably
; invoke non-native globals on this native-bound script (Papyrus "incompatible arguments").

