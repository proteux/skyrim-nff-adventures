Scriptname nffa_OpenBoardFragment extends TopicInfo

; Bound as fragment end script on the open-board INFO.
nffa_MainQuest Property MainQuest Auto

Function Fragment_0(ObjectReference akSpeakerRef)
	nffa_MainQuest q = MainQuest
	If !q
		q = Game.GetFormFromFile(0x801, "NFFAdventures.esp") as nffa_MainQuest
	EndIf
	If q
		q.OpenBoardFresh()
	Else
		NFFAdventures.OpenBoard()
	EndIf
EndFunction
