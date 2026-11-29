Scriptname ndnd_RandomHomeScript extends Quest Hidden

; Compile-only stub for soft-dep calls into New Day New Duds.
; Never ship this .pex.

bool Property Active = true Auto
int Property MaxFavorites = 6 Auto

int Function FavCountFor(Actor akActor, int kind)
	return 0
EndFunction

Function MarkFavoriteAsCurrent(Actor akActor, int kind, int favIndex)
EndFunction

; Same core as Surprise Me! / DialogSurprise (worn-only + force random + allow busy).
bool Function Roll(Actor akActor, bool abNotify = true, bool abWornOnly = false, bool abForceRandom = false, bool abAllowBusy = false)
	return false
EndFunction
