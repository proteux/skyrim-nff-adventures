Scriptname nffa_MainQuest extends Quest

Spell Property OpenPower Auto
ActorBase Property StarterNpcBase Auto
Actor Property StarterNpc Auto
Faction Property BoardTalkFac Auto
Bool Property TutorialDone Auto
Bool Property IntroTold Auto
Bool Property SettledAtWarmaiden Auto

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
	If !StarterNpcBase
		Return
	EndIf

	; Unique base: prefer the single living instance (fixes double PlaceAtMe).
	Actor existing = StarterNpcBase.GetUniqueActor()
	If existing
		StarterNpc = existing
	EndIf

	If !StarterNpc
		ObjectReference spot = WarmaidenSpot()
		If spot
			StarterNpc = spot.PlaceActorAtMe(StarterNpcBase) as Actor
		Else
			StarterNpc = Game.GetPlayer().PlaceActorAtMe(StarterNpcBase) as Actor
		EndIf
	EndIf

	If StarterNpc && !SettledAtWarmaiden
		ObjectReference spot = WarmaidenSpot()
		If spot
			StarterNpc.MoveTo(spot, 140.0, -90.0, 0.0)
			SettledAtWarmaiden = True
		EndIf
	EndIf

	If StarterNpc && !IntroTold && !TutorialDone
		IntroTold = True
		Debug.Notification("Sera of the Ledger is outside Warmaiden's in Whiterun — talk to her to begin Adventures.")
	EndIf
EndFunction

ObjectReference Function WarmaidenSpot()
	; Adrianne Avenicci's world ref — stands at Warmaiden's.
	Return Game.GetForm(0x0001A67F) as ObjectReference
EndFunction

Function FinishTutorial()
	If TutorialDone
		OpenBoardFresh()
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
	Debug.Notification("Adventures Board unlocked. Use the lesser power or ask a follower about missions.")
	SetStage(10)
	OpenBoardFresh()
EndFunction

Function MarkBoardTalk(Actor a)
	If a && BoardTalkFac && !a.IsInFaction(BoardTalkFac)
		a.AddToFaction(BoardTalkFac)
	EndIf
EndFunction

Function CacheFollowerChests()
	MarkBoardTalk(StarterNpc)
	NFFAdventures.BeginStoredRoster()

	nwsFollowerSetsScript sets = Game.GetFormFromFile(0x0487C1, "nwsFollowerFramework.esp") as nwsFollowerSetsScript
	If !sets || !sets.nwsFFOutfitChestList || !sets.nwsFF_storedFac || !sets.outfitActors
		Return
	EndIf

	Int i = 0
	Int n = sets.outfitActors.Length
	While i < n
		Actor a = sets.outfitActors[i] as Actor
		If a && a.IsInFaction(sets.nwsFF_storedFac)
			MarkBoardTalk(a)
			NFFAdventures.RegisterStoredFollower(a)
			Int slot = a.GetFactionRank(sets.nwsFF_storedFac)
			If slot >= 0
				ObjectReference chest = sets.nwsFFOutfitChestList.GetAt(slot) as ObjectReference
				NFFAdventures.CacheNormalChest(a, chest)
			EndIf
		EndIf
		i += 1
	EndWhile
EndFunction

Function OpenBoardFresh()
	CacheFollowerChests()
	NFFAdventures.OpenBoard()
EndFunction
