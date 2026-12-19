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
	; Real-time cadence so appearance grace / overlay flush is not stuck on UpdateGameTime
	; (0.25 game hours) — that left scars unpainted after load.
	NFFAdventures.TickEngine()
	nffa_MainQuest q = GetOwningQuest() as nffa_MainQuest
	If q
		q.EnsureGuildContact()
	EndIf
	RegisterForSingleUpdate(1.0)
EndEvent
