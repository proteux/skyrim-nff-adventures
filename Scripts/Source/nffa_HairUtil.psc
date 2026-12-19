Scriptname nffa_HairUtil Hidden
{Appearance refresh after C++ ActorBase.SetHairColor. Kept off NFFAdventures.psc so
DispatchStaticCall is not type-checking against the native-bound script class.
Takes ObjectReference so C++ can pack TESObjectREFR*. FaceGen preprocessed heads must
be off briefly or QueueNiNodeUpdate ignores hair color on unique NPCs.}

Function RefreshAppearance(ObjectReference akTarget) Global
	Actor a = akTarget as Actor
	If !a
		Return
	EndIf
	String facegen = "bUseFaceGenPreprocessedHeads:General"
	Utility.SetINIBool(facegen, False)
	a.QueueNiNodeUpdate()
	Utility.SetINIBool(facegen, True)
EndFunction
