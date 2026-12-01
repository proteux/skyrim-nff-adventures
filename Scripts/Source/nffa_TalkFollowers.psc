Scriptname nffa_TalkFollowers extends Quest

; Map objectives for followers with pendingTalks (mutation / marriage reveals).

Int Property MaxSlots = 8 AutoReadOnly

Function SyncFromNative()
	Int n = NFFAdventures.GetPendingTalkCount()
	If n > 0 && !IsRunning()
		Start()
	EndIf

	Int i = 0
	While i < MaxSlots
		ReferenceAlias slot = GetAlias(i) as ReferenceAlias
		If i < n
			Actor a = NFFAdventures.GetPendingTalkActor(i)
			If slot && a
				slot.ForceRefTo(a)
				If IsObjectiveCompleted(i)
					SetObjectiveCompleted(i, false)
				EndIf
				; Hide then force-show so <Alias=...> picks up the actor's display name.
				If IsObjectiveDisplayed(i)
					SetObjectiveDisplayed(i, false)
				EndIf
				SetObjectiveDisplayed(i, true, true)
			ElseIf slot
				If IsObjectiveDisplayed(i)
					SetObjectiveDisplayed(i, false)
				EndIf
				slot.Clear()
			EndIf
		Else
			If IsObjectiveDisplayed(i)
				SetObjectiveDisplayed(i, false)
			EndIf
			If slot
				slot.Clear()
			EndIf
		EndIf
		i += 1
	EndWhile
EndFunction
