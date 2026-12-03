Scriptname nffa_TalkFollowers extends Quest

; ST-style map markers for followers with pendingTalks.
; Quest is start-game-enabled and stays running — fill/clear optional aliases in
; place. <Alias=...> stays "[...]" on ForceRef slots of an SGE quest, so names
; are stamped with po3 SetObjectiveText (runtime-only; RefreshTrackedText on load).

Int Property MaxSlots = 8 AutoReadOnly
Int Property LastSig = -1 Auto

Function SyncFromNative()
	If !IsRunning()
		Start()
	EndIf

	Int n = NFFAdventures.GetPendingTalkCount()
	Int sig = NFFAdventures.GetPendingTalkSignature()
	If sig == LastSig
		; po3 text does not survive reload — restamp even when the set is unchanged.
		RefreshTrackedText()
		Return
	EndIf
	LastSig = sig

	Int j = 0
	While j < MaxSlots
		ReferenceAlias slot = GetAlias(j) as ReferenceAlias
		Actor want = None
		If j < n
			want = NFFAdventures.GetPendingTalkActor(j)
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
			PO3_SKSEFunctions.SetObjectiveText(Self, "Talk to " + want.GetDisplayName(), j)
			SetObjectiveDisplayed(j, true, true)
		Else
			PO3_SKSEFunctions.SetObjectiveText(Self, "Talk to " + want.GetDisplayName(), j)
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
			PO3_SKSEFunctions.SetObjectiveText(Self, "Talk to " + w.GetDisplayName(), j)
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
