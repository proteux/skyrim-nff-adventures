Scriptname nffa_TrackSera extends Quest

; Magelight History toggle starts this quest and shows objective 0 (map marker on Sera).

Function ShowTrack()
	If !IsRunning()
		Start()
	EndIf
	If !IsObjectiveDisplayed(0)
		SetObjectiveDisplayed(0, true)
	EndIf
EndFunction

Function HideTrack()
	If IsObjectiveDisplayed(0)
		SetObjectiveDisplayed(0, false)
	EndIf
EndFunction
