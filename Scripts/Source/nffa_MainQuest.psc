Scriptname nffa_MainQuest extends Quest

Spell Property OpenPower Auto
ActorBase Property StarterNpcBase Auto
Actor Property StarterNpc Auto
Bool Property TutorialDone Auto

Event OnInit()
	RegisterForSingleUpdateGameTime(0.25)
	EnsureGuildContact()
EndEvent

Function HandlePlayerLoad()
	RegisterForSingleUpdateGameTime(0.25)
	EnsureGuildContact()
EndFunction

Event OnUpdateGameTime()
	NFFAdventures.TickEngine()
	CacheFollowerChests()
	RegisterForSingleUpdateGameTime(0.25)
EndEvent

Function EnsureGuildContact()
	If StarterNpc
		Return
	EndIf
	If !StarterNpcBase
		Return
	EndIf
	Actor player = Game.GetPlayer()
	StarterNpc = player.PlaceAtMe(StarterNpcBase, 1, true, false) as Actor
	If StarterNpc
		StarterNpc.MoveTo(player, 120.0, 0.0, 0.0)
		Debug.Notification("Sera of the Ledger seeks a word — talk to her to begin Adventures.")
	EndIf
EndFunction

Function FinishTutorial()
	If TutorialDone
		If NFFAdventures.CanClaimFromSpeaker(StarterNpc)
			NFFAdventures.ClaimFromSpeaker(StarterNpc)
		Else
			NFFAdventures.OpenBoard()
		EndIf
		Return
	EndIf

	If !NFFAdventures.NffIsPresent()
		Debug.Notification("Install Nether's Follower Framework (2.8.x+), then speak with Sera again.")
		Return
	EndIf

	TutorialDone = True
	NFFAdventures.CompleteTutorial(StarterNpc)
	Actor player = Game.GetPlayer()
	If OpenPower && player && !player.HasSpell(OpenPower)
		player.AddSpell(OpenPower, false)
	EndIf
	Debug.Notification("Adventures Board unlocked. Use the lesser power or talk to your guild master.")
	SetStage(10)
EndFunction

Function CacheFollowerChests()
	; Soft: NFF quest script exposes Normal outfit chests by stored rank.
	nwsFollowerSetsScript sets = Game.GetFormFromFile(0x0487C1, "nwsFollowerFramework.esp") as nwsFollowerSetsScript
	If !sets || !sets.nwsFFOutfitChestList || !sets.nwsFF_storedFac
		Return
	EndIf

	Int i = 0
	Int n = sets.outfitActors.Length
	While i < n
		Actor a = sets.outfitActors[i] as Actor
		If a && a.IsInFaction(sets.nwsFF_storedFac)
			Int slot = a.GetFactionRank(sets.nwsFF_storedFac)
			If slot >= 0
				ObjectReference chest = sets.nwsFFOutfitChestList.GetAt(slot) as ObjectReference
				NFFAdventures.CacheNormalChest(a, chest)
			EndIf
		EndIf
		i += 1
	EndWhile
EndFunction
