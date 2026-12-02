Scriptname nffa_OverlayUtil Hidden
{Pure Papyrus helpers for RaceMenu overlays. Kept off NFFAdventures.psc so C++
DispatchStaticCall is not type-checking against the native-bound script class.
Takes ObjectReference so C++ can pack TESObjectREFR*. Pass ObjectReference into
NiOverride too — a typed Actor arg is rejected as incompatible by SKEE's binding.}

Function EnsureOverlays(ObjectReference akTarget) Global
	If akTarget as Actor
		NiOverride.AddOverlays(akTarget)
	EndIf
EndFunction

Function WriteOverlay(ObjectReference akTarget, Bool abFemale, String asNode, String asPath, Int aiTint, Float afAlpha) Global
	If !(akTarget as Actor) || asPath == ""
		Return
	EndIf
	; Texture alone is not enough: RaceMenu overlay slots often sit at alpha 0 until
	; the UI/MTF pulse drives them, and dark SFO scars read as invisible at gloss 0.
	; Keys match SKEE OverrideParam (alpha=8, gloss=2, specular=3, tint=7, texture=9).
	Float alpha = afAlpha
	If alpha < 0.0
		alpha = 0.0
	ElseIf alpha > 1.0
		alpha = 1.0
	EndIf
	NiOverride.AddOverlays(akTarget)
	NiOverride.AddNodeOverrideString(akTarget, abFemale, asNode, 9, 0, asPath, True)
	NiOverride.AddNodeOverrideFloat(akTarget, abFemale, asNode, 8, -1, alpha, True)
	NiOverride.AddNodeOverrideFloat(akTarget, abFemale, asNode, 2, -1, 5.0, True)
	NiOverride.AddNodeOverrideFloat(akTarget, abFemale, asNode, 3, -1, 1.0, True)
	If aiTint >= 0
		NiOverride.AddNodeOverrideInt(akTarget, abFemale, asNode, 7, -1, aiTint, True)
	EndIf
	NiOverride.ApplyNodeOverrides(akTarget)
EndFunction

Function ClearOverlay(ObjectReference akTarget, Bool abFemale, String asNode) Global
	If !(akTarget as Actor) || asNode == ""
		Return
	EndIf
	NiOverride.AddNodeOverrideString(akTarget, abFemale, asNode, 9, 0, "actors\\character\\overlays\\default.dds", True)
	NiOverride.AddNodeOverrideFloat(akTarget, abFemale, asNode, 8, -1, 0.0, True)
	NiOverride.AddNodeOverrideFloat(akTarget, abFemale, asNode, 2, -1, 0.0, True)
	NiOverride.AddNodeOverrideFloat(akTarget, abFemale, asNode, 3, -1, 0.0, True)
	NiOverride.ApplyNodeOverrides(akTarget)
EndFunction
