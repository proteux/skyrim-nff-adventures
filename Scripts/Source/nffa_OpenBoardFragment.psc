Scriptname nffa_OpenBoardFragment extends TopicInfo

; Bound as fragment end script on the open-board INFO.
nffa_MainQuest Property MainQuest Auto

Function Fragment_0(ObjectReference akSpeakerRef)
	If MainQuest
		MainQuest.FinishTutorial()
	Else
		NFFAdventures.OpenBoard()
	EndIf
EndFunction
