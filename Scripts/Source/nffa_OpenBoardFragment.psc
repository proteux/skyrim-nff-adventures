Scriptname nffa_OpenBoardFragment extends TopicInfo

; Bound as fragment end script on the open-board INFO.
nffa_MainQuest Property MainQuest Auto

Function Fragment_0(ObjectReference akSpeakerRef)
	If MainQuest
		MainQuest.FinishTutorial()
	Else
		nffa_MainQuest q = Game.GetFormFromFile(0x801, "NFFAdventures.esp") as nffa_MainQuest
		If q
			q.OpenBoardFresh()
		Else
			NFFAdventures.OpenBoard()
		EndIf
	EndIf
EndFunction
