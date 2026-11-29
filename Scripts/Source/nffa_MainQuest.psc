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
	SyncTutorialFromNative()
EndEvent

Function HandlePlayerLoad()
	RegisterForSingleUpdateGameTime(0.25)
	; Do not PlaceAtMe / MoveTo Sera during load thaw — that tears down 3D mid-frame and
	; has crashed Precision. Player alias schedules EnsureGuildContact after a short delay.
	SyncTutorialFromNative()
EndFunction

Event OnUpdateGameTime()
	NFFAdventures.TickEngine()
	CacheFollowerChests()
	SyncTutorialFromNative()
	RegisterForSingleUpdateGameTime(0.25)
EndEvent

Function EnsureGuildContact()
	If !StarterNpcBase
		Return
	EndIf

	; Drop stale refs (deleted or wrong base). GetUniqueActor is FO4-only — not available here.
	If StarterNpc
		If StarterNpc.IsDeleted()
			StarterNpc = None
		Else
			ActorBase base = StarterNpc.GetActorBase()
			If !base || base != StarterNpcBase
				StarterNpc = None
			EndIf
		EndIf
	EndIf

	ObjectReference spot = WarmaidenSpot()

	If !StarterNpc && spot
		; Prefer an already-loaded instance before spawning another Unique NPC.
		ObjectReference[] nearby = spot.FindAllReferencesOfType(StarterNpcBase, 4096.0)
		Int i = 0
		While i < nearby.Length && !StarterNpc
			StarterNpc = nearby[i] as Actor
			i += 1
		EndWhile
	EndIf

	If !StarterNpc
		If spot
			StarterNpc = spot.PlaceActorAtMe(StarterNpcBase) as Actor
		Else
			StarterNpc = Game.GetPlayer().PlaceActorAtMe(StarterNpcBase) as Actor
		EndIf
	EndIf

	If StarterNpc && spot
		; Re-home if never settled, or if we previously parked her on the wrong marker
		; (Adrianne's Dragonsreach ACHR was mistakenly used as "Warmaiden's").
		If !SettledAtWarmaiden || StarterNpc.GetDistance(spot) > 4096.0
			StarterNpc.MoveTo(spot, 120.0, 80.0, 0.0)
			SettledAtWarmaiden = True
		EndIf
	EndIf

	If StarterNpc && !IntroTold && !TutorialDone && GetStage() < 10
		IntroTold = True
		EnsureObjective(0)
	EndIf
EndFunction

ObjectReference Function WarmaidenSpot()
	; Exterior door of Warmaiden's in WhiterunWorld (~20800, -8064, -3573).
	; Not Adrianne's ACHR (0x1A67F) — that lives in Dragonsreach.
	Return Game.GetForm(0x0001DB52) as ObjectReference
EndFunction

; Dialogue intro finished: unlock board + power, advance to stage 10.
Function BeginAdventures()
	If TutorialDone || GetStage() >= 10
		OpenBoardFresh()
		Return
	EndIf

	If !NFFAdventures.NffIsPresent()
		Debug.Notification("Install Nether's Follower Framework (2.8.x+), then speak with Sera again.")
		Return
	EndIf

	TutorialDone = True
	NFFAdventures.CompleteTutorial(StarterNpc)
	NFFAdventures.SetTutorialStep(10)
	Actor player = Game.GetPlayer()
	If OpenPower && player && !player.HasSpell(OpenPower)
		player.AddSpell(OpenPower, false)
	EndIf
	CompleteObjective(0)
	SetStage(10)
	EnsureObjective(10)
	Debug.Notification("Adventures Board unlocked. Open it with the lesser power, or ask about missions.")
EndFunction

; Legacy name used by older fragments / mental model — open only after unlock.
Function FinishTutorial()
	If !TutorialDone && GetStage() < 10
		BeginAdventures()
	Else
		OpenBoardFresh()
	EndIf
EndFunction

Function SkipTutorialPractice()
	If GetStage() >= 40
		Return
	EndIf
	If GetStage() < 20
		Return
	EndIf
	CompleteObjective(20)
	CompleteObjective(30)
	NFFAdventures.SetTutorialStep(40)
	SetStage(40)
	Debug.Notification("Tutorial complete. The board is yours.")
EndFunction

Function OnBoardOpened()
	If GetStage() == 10
		CompleteObjective(10)
		NFFAdventures.SetTutorialStep(20)
		SetStage(20)
		EnsureObjective(20)
	EndIf
EndFunction

Function OnFirstMissionStarted()
	If GetStage() == 20
		CompleteObjective(20)
		NFFAdventures.SetTutorialStep(30)
		SetStage(30)
		EnsureObjective(30)
	EndIf
EndFunction

Function OnFirstClaim()
	If GetStage() == 30
		CompleteObjective(30)
		NFFAdventures.SetTutorialStep(40)
		SetStage(40)
	EndIf
EndFunction

Function SyncTutorialFromNative()
	Int step = NFFAdventures.GetTutorialStep()

	; Existing saves that already unlocked: skip re-tutorial.
	If TutorialDone && step < 10
		NFFAdventures.SetTutorialStep(40)
		step = 40
	EndIf
	If TutorialDone && GetStage() < 10 && step >= 10
		CompleteObjective(0)
		SetStage(10)
	EndIf

	If step >= 40 && GetStage() < 40
		CompleteObjective(0)
		CompleteObjective(10)
		CompleteObjective(20)
		CompleteObjective(30)
		If GetStage() < 10
			SetStage(10)
		EndIf
		If GetStage() < 20
			SetStage(20)
		EndIf
		If GetStage() < 30
			SetStage(30)
		EndIf
		SetStage(40)
		Return
	EndIf

	If step >= 30 && GetStage() < 30
		CompleteObjective(10)
		CompleteObjective(20)
		If GetStage() < 20
			SetStage(20)
		EndIf
		SetStage(30)
		EnsureObjective(30)
	ElseIf step >= 20 && GetStage() < 20
		CompleteObjective(10)
		If GetStage() < 10
			SetStage(10)
		EndIf
		SetStage(20)
		EnsureObjective(20)
	ElseIf step >= 10 && GetStage() < 10
		CompleteObjective(0)
		SetStage(10)
		EnsureObjective(10)
	ElseIf GetStage() < 10
		EnsureObjective(0)
	EndIf
EndFunction

Function EnsureObjective(Int index)
	If !IsObjectiveDisplayed(index) && !IsObjectiveCompleted(index)
		SetObjectiveDisplayed(index, true)
	EndIf
EndFunction

Function CompleteObjective(Int index)
	If !IsObjectiveCompleted(index)
		If !IsObjectiveDisplayed(index)
			SetObjectiveDisplayed(index, true)
		EndIf
		SetObjectiveCompleted(index, true)
	EndIf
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
