Scriptname nffa_TrackFollowers extends Quest

; Manual roster map markers (ST-style). Start-game-enabled; fill/clear optional
; aliases in place. Cap matches MaxSlots. po3 stamps objective text (alias tokens
; stay "[...]" on ForceRef slots of an SGE quest).

Int Property MaxSlots = 3 AutoReadOnly
Int Property LastSig = -1 Auto

Function SyncFromNative()
	If !IsRunning()
		Start()
	EndIf

	Int n = NFFAdventures.GetRosterTrackCount()
	Int sig = NFFAdventures.GetRosterTrackSignature()
	If sig == LastSig
		RefreshTrackedText()
		Return
	EndIf
	LastSig = sig

	Int j = 0
	While j < MaxSlots
		ReferenceAlias slot = GetAlias(j) as ReferenceAlias
		Actor want = None
		If j < n
			want = NFFAdventures.GetRosterTrackActor(j)
		EndIf

		Actor have = None
		If slot
			have = slot.GetReference() as Actor
		EndIf

		If !want
			If IsObjectiveDisplayed(j)
				SetObjectiveDisplayed(j, false)
			EndIf
			If slot && have
				slot.Clear()
			EndIf
		ElseIf have != want
			If slot
				slot.ForceRefTo(want)
			EndIf
			SetObjectiveCompleted(j, false)
			PO3_SKSEFunctions.SetObjectiveText(Self, "Tracked: " + want.GetDisplayName(), j)
			SetObjectiveDisplayed(j, true, true)
		Else
			PO3_SKSEFunctions.SetObjectiveText(Self, "Tracked: " + want.GetDisplayName(), j)
			If IsObjectiveCompleted(j) || !IsObjectiveDisplayed(j)
				SetObjectiveCompleted(j, false)
				SetObjectiveDisplayed(j, true, true)
			EndIf
		EndIf
		j += 1
	EndWhile
EndFunction

Function RefreshTrackedText()
	Int j = 0
	While j < MaxSlots
		ReferenceAlias slot = GetAlias(j) as ReferenceAlias
		Actor w = None
		If slot
			w = slot.GetReference() as Actor
		EndIf
		If w
			PO3_SKSEFunctions.SetObjectiveText(Self, "Tracked: " + w.GetDisplayName(), j)
			If !IsObjectiveDisplayed(j)
				SetObjectiveDisplayed(j, true, true)
			EndIf
		EndIf
		j += 1
	EndWhile
EndFunction

; After mission return (Disable/hold/MoveTo), pins go stale while the signature is
; unchanged. Hide+force-show reattaches map markers to the post-move ref.
Function ForceRefreshTracked()
	LastSig = -1
	Int j = 0
	While j < MaxSlots
		ReferenceAlias slot = GetAlias(j) as ReferenceAlias
		Actor w = None
		If slot
			w = slot.GetReference() as Actor
		EndIf
		If w && IsObjectiveDisplayed(j)
			SetObjectiveDisplayed(j, false)
			SetObjectiveDisplayed(j, true, true)
		EndIf
		j += 1
	EndWhile
	SyncFromNative()
EndFunction
