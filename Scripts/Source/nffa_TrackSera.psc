Scriptname nffa_TrackSera extends Quest

; Magelight History toggle starts this quest and shows objective 0 (map marker on Sera).

Function ShowTrack()
	If !IsRunning()
		Start()
	EndIf
	; abForce so the map pin reattaches after hide / cell change (ST-style).
	SetObjectiveDisplayed(0, true, true)
EndFunction

Function HideTrack()
	If IsObjectiveDisplayed(0)
		SetObjectiveDisplayed(0, false)
	EndIf
EndFunction
