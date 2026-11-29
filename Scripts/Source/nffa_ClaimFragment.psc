Scriptname nffa_ClaimFragment extends TopicInfo

; Bound as fragment end script on claim INFO records.
Function Fragment_0(ObjectReference akSpeakerRef)
	Actor speaker = akSpeakerRef as Actor
	If speaker
		NFFAdventures.ClaimFromSpeaker(speaker)
	EndIf
EndFunction
