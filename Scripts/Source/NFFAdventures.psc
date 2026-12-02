Scriptname NFFAdventures Hidden

Function OpenBoard() Global Native
Function CompleteTutorial(Actor akStarter) Global Native
Bool Function OpenHaul(Actor akSpeaker) Global Native
Bool Function SellHaulRemainder(Actor akSpeaker) Global Native
Bool Function ClaimFromSpeaker(Actor akSpeaker) Global Native
Bool Function NffIsPresent() Global Native
Function CacheNormalChest(Actor akActor, ObjectReference akChest) Global Native
Function CacheHomeChest(Actor akActor, ObjectReference akChest) Global Native
Function BeginStoredRoster() Global Native
Function RegisterStoredFollower(Actor akActor) Global Native
Function SyncGuildMasterTalk() Global Native
Function TickEngine() Global Native
Int Function GetTutorialStep() Global Native
Function SetTutorialStep(Int aiStep) Global Native
Function CapturePortrait() Global Native
Int Function GetPendingTalkCount() Global Native
Actor Function GetPendingTalkActor(Int aiIndex) Global Native
Int Function GetPendingTalkSignature() Global Native
Function DeliverTalkReveal(Actor akSpeaker) Global Native

; RaceMenu / SKEE overlays — called from native ApplyOverlays (soft; no-op if NiOverride absent at runtime).
Function EnsureOverlays(Actor akTarget) Global
	If akTarget
		NiOverride.AddOverlays(akTarget)
	EndIf
EndFunction

Function WriteOverlay(Actor akTarget, Bool abFemale, String asNode, String asPath, Int aiTint) Global
	If !akTarget || asPath == ""
		Return
	EndIf
	; Texture alone is not enough: RaceMenu overlay slots often sit at alpha 0 until
	; the UI/MTF pulse drives them, and dark SFO scars read as invisible at gloss 0.
	; Keys match SKEE OverrideParam (alpha=8, gloss=2, specular=3, tint=7, texture=9).
	NiOverride.AddOverlays(akTarget)
	NiOverride.AddNodeOverrideString(akTarget, abFemale, asNode, 9, 0, asPath, True)
	NiOverride.AddNodeOverrideFloat(akTarget, abFemale, asNode, 8, -1, 1.0, True)
	NiOverride.AddNodeOverrideFloat(akTarget, abFemale, asNode, 2, -1, 5.0, True)
	NiOverride.AddNodeOverrideFloat(akTarget, abFemale, asNode, 3, -1, 1.0, True)
	If aiTint >= 0
		NiOverride.AddNodeOverrideInt(akTarget, abFemale, asNode, 7, -1, aiTint, True)
	EndIf
	NiOverride.ApplyNodeOverrides(akTarget)
EndFunction

Function ClearOverlay(Actor akTarget, Bool abFemale, String asNode) Global
	If !akTarget || asNode == ""
		Return
	EndIf
	NiOverride.AddNodeOverrideString(akTarget, abFemale, asNode, 9, 0, "actors\\character\\overlays\\default.dds", True)
	NiOverride.AddNodeOverrideFloat(akTarget, abFemale, asNode, 8, -1, 0.0, True)
	NiOverride.AddNodeOverrideFloat(akTarget, abFemale, asNode, 2, -1, 0.0, True)
	NiOverride.AddNodeOverrideFloat(akTarget, abFemale, asNode, 3, -1, 0.0, True)
	NiOverride.ApplyNodeOverrides(akTarget)
EndFunction
