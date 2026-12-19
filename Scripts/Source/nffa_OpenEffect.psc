Scriptname nffa_OpenEffect extends ActiveMagicEffect

Event OnEffectStart(Actor akTarget, Actor akCaster)
	nffa_MainQuest q = Game.GetFormFromFile(0x801, "NFFAdventures.esp") as nffa_MainQuest
	If q
		q.OpenBoardFresh()
	Else
		NFFAdventures.OpenBoard()
	EndIf
EndEvent
