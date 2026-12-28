Scriptname nffa_BuyRoundFragment extends TopicInfo

; End fragment on the round for a follower on leave at an inn. The DLL takes the gold and shortens the leave.

Function Fragment_0(ObjectReference akSpeakerRef)
	Actor guest = akSpeakerRef as Actor
	If guest
		NFFAdventures.BuyRound(guest)
	EndIf
EndFunction
