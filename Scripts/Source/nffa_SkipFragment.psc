Scriptname nffa_SkipFragment extends TopicInfo

; Bound as fragment end script on the skip-practice INFO.
nffa_MainQuest Property MainQuest Auto

Function Fragment_0(ObjectReference akSpeakerRef)
	nffa_MainQuest q = MainQuest
	If !q
		q = Game.GetFormFromFile(0x801, "NFFAdventures.esp") as nffa_MainQuest
	EndIf
	If q
		q.SkipTutorialPractice()
	EndIf
EndFunction
