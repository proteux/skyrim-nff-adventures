Scriptname nffa_PlayerAlias extends ReferenceAlias

Event OnPlayerLoadGame()
	nffa_MainQuest q = GetOwningQuest() as nffa_MainQuest
	If q
		q.HandlePlayerLoad()
	EndIf
	; Delay Sera settle until after load thaw (avoids Precision crashes from MoveTo mid-frame).
	RegisterForSingleUpdate(2.0)
EndEvent

Event OnUpdate()
	nffa_MainQuest q = GetOwningQuest() as nffa_MainQuest
	If q
		q.EnsureGuildContact()
	EndIf
EndEvent

Event OnInit()
	; Activate-claim for returned teammates is handled in the SKSE DLL.
EndEvent
