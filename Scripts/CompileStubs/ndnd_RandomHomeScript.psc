Scriptname ndnd_RandomHomeScript extends Quest Hidden

; Compile-only stub for soft-dep calls into New Day New Duds.
; Never ship this .pex.

bool Property Active = true Auto

; Re-apply today's saved pick for the worn outfit category.
bool Function ApplySaved(Actor akActor, bool abLog = true, bool abAllowBusy = false)
	return false
EndFunction

; Re-pick one outfit chest (0 Normal / 1 Town / 2 Home). forceRandom skips favorite cycle.
bool Function RollOutfit(Actor akActor, int kind, bool abNotify, bool abForceRandom = false)
	return false
EndFunction

; Rebuild NFF leveled list for kind (0 Normal / 1 Town / 2 Home).
; pickedOnly=true uses StorageUtil pick ∩ chest. Returns 1 ok, 0 busy, -1 fail.
int Function WriteList(Actor akActor, int kind, bool abPickedOnly, bool abLog, bool abAllowBusy = false)
	return -1
EndFunction
