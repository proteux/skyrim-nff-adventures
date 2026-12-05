Scriptname nffa_MainQuest extends Quest

Spell Property OpenPower Auto
Spell Property PortraitPower Auto
ActorBase Property StarterNpcBase Auto
Actor Property StarterNpc Auto
Faction Property BoardTalkFac Auto
Bool Property TutorialDone Auto
Bool Property IntroTold Auto
Bool Property SettledAtWarmaiden Auto

Event OnInit()
	RegisterForSingleUpdateGameTime(0.25)
	SyncTutorialFromNative()
	; Player alias delays EnsureGuildContact — cache alias ref only, never spawn/MoveTo.
EndEvent

Function HandlePlayerLoad()
	RegisterForSingleUpdateGameTime(0.25)
	SyncTutorialFromNative()
	; Saves that unlocked the board before Portrait Capture existed.
	Actor player = Game.GetPlayer()
	If TutorialDone && PortraitPower && player && !player.HasSpell(PortraitPower)
		player.AddSpell(PortraitPower, false)
	EndIf
EndFunction

Event OnUpdateGameTime()
	NFFAdventures.TickEngine()
	CacheFollowerChests()
	SyncTutorialFromNative()
	RegisterForSingleUpdateGameTime(0.25)
EndEvent

; Sera is a persistent ACHR in the Bannered Mare (NFFAdventures.esp). Do not PlaceActorAtMe
; or MoveTo on load — that tears down actor 3D mid-frame and crashes Precision / SKEE / SMP.
Function EnsureGuildContact()
	ReferenceAlias seraAlias = GetAlias(1) as ReferenceAlias
	If seraAlias
		Actor a = seraAlias.GetActorReference()
		If a
			StarterNpc = a
		EndIf
	EndIf

	If StarterNpc && StarterNpcBase
		ActorBase base = StarterNpc.GetActorBase()
		If !base || base != StarterNpcBase
			StarterNpc = None
		EndIf
	EndIf

	If StarterNpc
		EnsureSeraRecruitable(StarterNpc)
	EndIf

	If StarterNpc && !IntroTold && !TutorialDone && GetStage() < 10
		IntroTold = True
		SettledAtWarmaiden = True
		EnsureObjective(0)
	ElseIf StarterNpc && GetStage() < 10
		EnsureObjective(0)
	EndIf
EndFunction

; Patch actor-side faction/relationship so DialogueFollower / NFF show "Follow me"
; (covers older saves that baked the swapped FormIDs, and softens missing RELA).
; Do not force CurrentFollowerFaction to -1 after she is hired/stored — that makes NFF
; show recruitable again while still treating her as already in the party.
Function EnsureSeraRecruitable(Actor sera)
	If !sera
		Return
	EndIf
	; Keep Essential even if NFF/hire clears the base flag — she is the Order's contact.
	ActorBase seraBase = sera.GetActorBase()
	If seraBase && !seraBase.IsEssential()
		seraBase.SetEssential(true)
	EndIf
	Faction pot = Game.GetFormFromFile(0x5C84D, "Skyrim.esm") as Faction ; PotentialFollowerFaction
	Faction cur = Game.GetFormFromFile(0x5C84E, "Skyrim.esm") as Faction ; CurrentFollowerFaction
	If pot && !sera.IsInFaction(pot)
		sera.AddToFaction(pot)
	EndIf

	Bool hired = sera.IsPlayerTeammate()
	If !hired
		Faction nffStored = Game.GetFormFromFile(0x487D2, "nwsFollowerFramework.esp") as Faction
		If nffStored && sera.IsInFaction(nffStored)
			hired = True
		ElseIf cur && sera.IsInFaction(cur) && sera.GetFactionRank(cur) >= 0
			hired = True
		EndIf
	EndIf

	If cur
		If !sera.IsInFaction(cur)
			sera.AddToFaction(cur)
			If hired
				sera.SetFactionRank(cur, 0)
			Else
				sera.SetFactionRank(cur, -1)
			EndIf
		ElseIf hired
			; Heal saves we previously stomped back to -1 while she was still following.
			If sera.IsPlayerTeammate() && sera.GetFactionRank(cur) < 0
				sera.SetFactionRank(cur, 0)
			EndIf
		ElseIf sera.GetFactionRank(cur) != -1
			sera.SetFactionRank(cur, -1)
		EndIf
	EndIf
	Actor player = Game.GetPlayer()
	If player && sera.GetRelationshipRank(player) < 1
		sera.SetRelationshipRank(player, 3) ; Ally
	EndIf
EndFunction

; Dialogue intro finished: grant lesser powers + advance to stage 10. Does not open the board —
; first use of the Adventures Board power (or asking about missions) does that and calls OnBoardOpened.
Function BeginAdventures()
	If TutorialDone || GetStage() >= 10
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
	If PortraitPower && player && !player.HasSpell(PortraitPower)
		player.AddSpell(PortraitPower, false)
	EndIf
	CompleteObjective(0)
	SetStage(10)
	EnsureObjective(10)
	Debug.Notification("Adventures: Missions unlocked. Use the lesser power to open the board.")
EndFunction

; Legacy name — unlock only; board opens via the power / open-board topic.
Function FinishTutorial()
	BeginAdventures()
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

Function CacheFollowerChests()
	NFFAdventures.BeginStoredRoster()

	; NFF's own UI lists party aliases + home-base followers. Outfit sets (storedFac /
	; outfitActors) are a separate optional layer — without them a follower still shows
	; in NFF but used to vanish from the adventure roster.

	; Current NFF party (DialogueFollower aliases 0..11; NFF caps at 10 + animal slots).
	Quest dialogueFollower = Game.GetFormFromFile(0x750BA, "Skyrim.esm") as Quest
	If dialogueFollower
		Int i = 0
		While i < 12
			ReferenceAlias slot = dialogueFollower.GetAlias(i) as ReferenceAlias
			If slot
				Actor a = slot.GetActorReference()
				If a
					NFFAdventures.RegisterStoredFollower(a)
				EndIf
			EndIf
			i += 1
		EndWhile
	EndIf

	; Home-base assignees (dismissed company still in the framework).
	; Cache nwsHomeMarkers[HomeFac rank] — NFF packages sandbox around these, not outfit chests.
	nwsFollowerHomeScript homes = Game.GetFormFromFile(0xCE392, "nwsFollowerFramework.esp") as nwsFollowerHomeScript
	If homes && homes.homeActors
		Int i = 0
		Int n = homes.homeActors.Length
		While i < n
			Actor a = homes.homeActors[i] as Actor
			If a
				NFFAdventures.RegisterStoredFollower(a)
				If homes.nwsFF_HomeFac && a.IsInFaction(homes.nwsFF_HomeFac) && homes.nwsHomeMarkers
					Int hq = a.GetFactionRank(homes.nwsFF_HomeFac)
					If hq >= 0 && hq < homes.nwsHomeMarkers.Length
						ObjectReference marker = homes.nwsHomeMarkers[hq]
						If marker
							NFFAdventures.CacheHomeMarker(a, marker)
						EndIf
					EndIf
				EndIf
			EndIf
			i += 1
		EndWhile
	EndIf

	; Outfit-set followers + Normal/Home chest cache (gear score prefers these).
	nwsFollowerSetsScript sets = Game.GetFormFromFile(0x0487C1, "nwsFollowerFramework.esp") as nwsFollowerSetsScript
	If sets && sets.nwsFFOutfitChestList && sets.nwsFF_storedFac && sets.outfitActors
		Int i = 0
		Int n = sets.outfitActors.Length
		While i < n
			Actor a = sets.outfitActors[i] as Actor
			If a && a.IsInFaction(sets.nwsFF_storedFac)
				NFFAdventures.RegisterStoredFollower(a)
				Int slot = a.GetFactionRank(sets.nwsFF_storedFac)
				If slot >= 0
					ObjectReference chest = sets.nwsFFOutfitChestList.GetAt(slot) as ObjectReference
					NFFAdventures.CacheNormalChest(a, chest)
					If sets.nwsFFHomeChestList
						ObjectReference home = sets.nwsFFHomeChestList.GetAt(slot) as ObjectReference
						NFFAdventures.CacheHomeChest(a, home)
					EndIf
				EndIf
			EndIf
			i += 1
		EndWhile
	EndIf

	; BoardTalkFac stays on Sera only (open-board / haul dialog).
	NFFAdventures.SyncGuildMasterTalk()
EndFunction

Function OpenBoardFresh()
	CacheFollowerChests()
	NFFAdventures.OpenBoard()
EndFunction

; --- Adventure kit (NFF Normal outfit) refresh ---
; Blank → rebuild leveled list from Normal chest → custom outfit.
; When New Day New Duds is present, soft-call its Normal picked WriteList instead
; of dumping the full chest (avoids enforce flicker).

ndnd_RandomHomeScript Function GetNdnd()
	return Game.GetFormFromFile(0x800, "NewDayNewDuds.esp") as ndnd_RandomHomeScript
EndFunction

Bool Function NdndPresent()
	return GetNdnd() != None
EndFunction

nwsFollowerSetsScript Function GetNffSets()
	return Game.GetFormFromFile(0x0487C1, "nwsFollowerFramework.esp") as nwsFollowerSetsScript
EndFunction

Int Function NffFollowerSlot(Actor akTarget, nwsFollowerSetsScript sets)
	If !akTarget || !sets || !sets.nwsFF_storedFac || !akTarget.IsInFaction(sets.nwsFF_storedFac)
		Return -1
	EndIf
	Return akTarget.GetFactionRank(sets.nwsFF_storedFac)
EndFunction

ObjectReference Function NffNormalChest(Actor akTarget, nwsFollowerSetsScript sets)
	Int slot = NffFollowerSlot(akTarget, sets)
	If slot < 0 || !sets.nwsFFOutfitChestList
		Return None
	EndIf
	Return sets.nwsFFOutfitChestList.GetAt(slot) as ObjectReference
EndFunction

LeveledItem Function NffCustomList(Actor akTarget, nwsFollowerSetsScript sets)
	Int slot = NffFollowerSlot(akTarget, sets)
	If slot < 0 || !sets.nwsFFOutfitCustomList
		Return None
	EndIf
	Return sets.nwsFFOutfitCustomList.GetAt(slot) as LeveledItem
EndFunction

Outfit Function NffCustomOutfit(Actor akTarget, nwsFollowerSetsScript sets)
	Int slot = NffFollowerSlot(akTarget, sets)
	If slot < 0 || !sets.nwsFFOutfitsCustom
		Return None
	EndIf
	Return sets.nwsFFOutfitsCustom.GetAt(slot) as Outfit
EndFunction

; Returns "ok:..." or an error string for the C++ callback.
String Function RefreshNormalOutfitFromChest(Actor akTarget)
	If !akTarget
		Return "No target"
	EndIf
	If akTarget.IsInCombat() || akTarget.IsBleedingOut()
		Return "They are busy"
	EndIf
	If Game.GetDialogueTarget() == akTarget as ObjectReference
		Return "Finish talking first"
	EndIf

	; NDND: re-apply Normal pick only (kind 0). Do not write the full chest into the LL
	; (NDND enforce would flicker back to today's pick within seconds).
	ndnd_RandomHomeScript ndnd = GetNdnd()
	If ndnd
		Int written = ndnd.WriteList(akTarget, 0, true, false, true)
		If written == 1
			Return "ok:ndnd-normal-pick"
		ElseIf written == 0
			Return "They are busy"
		EndIf
		Return "Kit updated — NDND will dress on next roll"
	EndIf

	nwsFollowerSetsScript sets = GetNffSets()
	If !sets
		Return "NFF missing"
	EndIf
	ObjectReference chest = NffNormalChest(akTarget, sets)
	LeveledItem list = NffCustomList(akTarget, sets)
	Outfit custom = NffCustomOutfit(akTarget, sets)
	If !chest || !list || !custom || !sets.nwsFFBlankOutfit
		Return "Create an NFF Normal outfit for them first"
	EndIf

	Int n = chest.GetNumItems()
	If n > 255
		Return "Adventure kit has too many forms (max 255)"
	EndIf

	Form[] pieces = Utility.CreateFormArray(n)
	Int count = 0
	Int i = 0
	While i < n
		Form f = chest.GetNthForm(i)
		If f
			; Dedupe base forms.
			Int j = 0
			Bool seen = false
			While j < count && !seen
				If pieces[j] == f
					seen = true
				EndIf
				j += 1
			EndWhile
			If !seen
				pieces[count] = f
				count += 1
			EndIf
		EndIf
		i += 1
	EndWhile

	list.Revert()
	i = 0
	While i < count
		If pieces[i]
			list.AddForm(pieces[i], 1, 1)
		EndIf
		i += 1
	EndWhile

	Bool loaded = akTarget.Is3DLoaded()
	If loaded
		akTarget.SetOutfit(sets.nwsFFBlankOutfit, false)
		Utility.WaitMenuMode(0.3)
	EndIf
	akTarget.SetOutfit(custom, false)
	If loaded
		Utility.WaitMenuMode(0.1)
	EndIf
	Return "ok:nff-normal"
EndFunction
