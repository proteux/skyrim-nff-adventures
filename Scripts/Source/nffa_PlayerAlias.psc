Scriptname nffa_PlayerAlias extends ReferenceAlias

Event OnPlayerLoadGame()
	nffa_MainQuest q = GetOwningQuest() as nffa_MainQuest
	If q
		q.HandlePlayerLoad()
	EndIf
EndEvent

Event OnInit()
	; Activate-claim for returned teammates is handled in the SKSE DLL.
EndEvent
