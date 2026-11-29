Scriptname nffa_PlayerAlias extends ReferenceAlias

Event OnInit()
	RegisterForSingleUpdate(1.0)
EndEvent

Event OnPlayerLoadGame()
	nffa_MainQuest q = GetOwningQuest() as nffa_MainQuest
	If q
		q.HandlePlayerLoad()
	EndIf
	RegisterForSingleUpdate(1.0)
EndEvent

Event OnUpdate()
	nffa_MainQuest q = GetOwningQuest() as nffa_MainQuest
	If q
		q.EnsureGuildContact()
	EndIf
EndEvent
