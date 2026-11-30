Scriptname nffa_GuildContact extends Actor

; Sera of the Ledger. Board open / tutorial run through dialogue (nffa_OpenBoardFragment).
; Reward claims for returned teammates and the guild master are handled by the SKSE activate sink.
; OnActivate is a safety net if dialogue topics fail to appear (ESL GetIsID CTDA issues).

nffa_MainQuest Property MainQuest Auto

Event OnActivate(ObjectReference akActionRef)
	If akActionRef != Game.GetPlayer()
		Return
	EndIf
	nffa_MainQuest q = MainQuest
	If !q
		q = Game.GetFormFromFile(0x801, "NFFAdventures.esp") as nffa_MainQuest
	EndIf
	If !q
		Return
	EndIf
	; If intro topic never showed, activating her still unlocks the board.
	If q.GetStage() < 10
		q.BeginAdventures()
	EndIf
EndEvent
