Scriptname nffa_SellHaulFragment extends TopicInfo

Function Fragment_0(ObjectReference akSpeakerRef)
	Actor speaker = akSpeakerRef as Actor
	If speaker
		NFFAdventures.SellHaulRemainder(speaker)
	EndIf
EndFunction
