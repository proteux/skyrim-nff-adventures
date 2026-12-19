Scriptname nffa_TalkRevealFragment extends TopicInfo

; End fragment on WantsWord reveal openers — delivers Catalog prose then clears pending talks.

Function Fragment_0(ObjectReference akSpeakerRef)
	Actor speaker = akSpeakerRef as Actor
	If speaker
		NFFAdventures.DeliverTalkReveal(speaker)
	EndIf
EndFunction
