Scriptname nffa_GuildContact extends Actor

nffa_MainQuest Property MainQuest Auto

Event OnActivate(ObjectReference akActionRef)
	If akActionRef != Game.GetPlayer()
		Return
	EndIf

	If NFFAdventures.CanClaimFromSpeaker(Self)
		NFFAdventures.ClaimFromSpeaker(Self)
		Return
	EndIf

	If !NFFAdventures.NffIsPresent()
		Debug.Notification("Nether's Follower Framework is required for NFF Adventures.")
		Return
	EndIf

	If MainQuest
		MainQuest.FinishTutorial()
	Else
		NFFAdventures.CompleteTutorial(Self)
	EndIf
EndEvent
