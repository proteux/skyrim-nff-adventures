Scriptname nffa_TalkFollowers extends Quest

; Map objectives for followers with pendingTalks (mutation / marriage reveals).
; Rebuild only when the pending set changes — re-displaying every sync stacks HUD
; lines and blanks <Alias=...> names to [...].

Int Property MaxSlots = 8 AutoReadOnly
Int Property LastSig = -1 Auto

Function SyncFromNative()
	Int n = NFFAdventures.GetPendingTalkCount()
	Int sig = NFFAdventures.GetPendingTalkSignature()
	If sig == LastSig && ((n == 0 && !IsRunning()) || (n > 0 && IsRunning()))
		Return
	EndIf
	LastSig = sig

	; Tear down so stacked/blank objectives from older builds don't linger.
	If IsRunning()
		Int i = 0
		While i < MaxSlots
			If IsObjectiveDisplayed(i)
				SetObjectiveDisplayed(i, false)
			EndIf
			ReferenceAlias oldSlot = GetAlias(i) as ReferenceAlias
			If oldSlot
				oldSlot.Clear()
			EndIf
			i += 1
		EndWhile
		Stop()
	EndIf

	If n <= 0
		Return
	EndIf

	Start()

	Int j = 0
	While j < MaxSlots
		ReferenceAlias slot = GetAlias(j) as ReferenceAlias
		If j < n
			Actor want = NFFAdventures.GetPendingTalkActor(j)
			If slot && want
				slot.ForceRefTo(want)
				SetObjectiveCompleted(j, false)
				; Display after ForceRefTo so StoresText bakes the real name.
				SetObjectiveDisplayed(j, true)
			EndIf
		EndIf
		j += 1
	EndWhile
EndFunction
