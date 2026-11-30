Scriptname nffa_OpenHaulFragment extends TopicInfo

Function Fragment_0(ObjectReference akSpeakerRef)
	Actor speaker = akSpeakerRef as Actor
	If speaker
		NFFAdventures.OpenHaul(speaker)
	EndIf
EndFunction
