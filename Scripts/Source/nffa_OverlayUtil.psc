Scriptname nffa_OverlayUtil Hidden
{Pure Papyrus helpers for RaceMenu overlays. Kept off NFFAdventures.psc so C++
DispatchStaticCall is not type-checking against the native-bound script class.
Takes ObjectReference so C++ can pack TESObjectREFR*. Pass ObjectReference into
NiOverride too — a typed Actor arg is rejected as incompatible by SKEE's binding.}

Bool Function _IsDefaultOverlay(String asPath) Global
	If asPath == ""
		Return True
	EndIf
	; RaceMenu/MTF clear to actors\character\overlays\default.dds (lowercase).
	If asPath == "default.dds"
		Return True
	EndIf
	If StringUtil.Find(asPath, "\\default.dds") >= 0 || StringUtil.Find(asPath, "/default.dds") >= 0
		Return True
	EndIf
	Return False
EndFunction

Function EnsureOverlays(ObjectReference akTarget) Global
	If akTarget as Actor
		NiOverride.AddOverlays(akTarget)
	EndIf
EndFunction

Function WriteOverlay(ObjectReference akTarget, Bool abFemale, String asNode, String asPath, Int aiTint, Float afAlpha, Int aiGlow, Float afGlowStrength) Global
	If !(akTarget as Actor) || asPath == ""
		Return
	EndIf
	; Texture alone is not enough: RaceMenu overlay slots often sit at alpha 0 until
	; the UI/MTF pulse drives them, and dark SFO scars read as invisible at gloss 0.
	; Keys match SKEE OverrideParam (emissive=0, emissive strength=1, gloss=2,
	; specular=3, tint=7, alpha=8, texture=9).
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
	ElseIf NiOverride.HasNodeOverride(akTarget, abFemale, asNode, 7, -1)
		; Left by whatever used this slot before.
		NiOverride.AddNodeOverrideInt(akTarget, abFemale, asNode, 7, -1, 16777215, True)
	EndIf
	If aiGlow >= 0
		NiOverride.AddNodeOverrideInt(akTarget, abFemale, asNode, 0, -1, aiGlow, True)
		NiOverride.AddNodeOverrideFloat(akTarget, abFemale, asNode, 1, -1, afGlowStrength, True)
	ElseIf NiOverride.HasNodeOverride(akTarget, abFemale, asNode, 1, -1)
		NiOverride.AddNodeOverrideFloat(akTarget, abFemale, asNode, 1, -1, 0.0, True)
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
	If NiOverride.HasNodeOverride(akTarget, abFemale, asNode, 1, -1)
		NiOverride.AddNodeOverrideFloat(akTarget, abFemale, asNode, 1, -1, 0.0, True)
	EndIf
	NiOverride.ApplyNodeOverrides(akTarget)
EndFunction

; Portrait booth: mirror RaceMenu overlay slots (NFFA scars + MTF tattoos) onto a
; PlaceAtMe clone. Same function owns AddOverlays + writes so SKEE nodes exist
; before textures land. MTF keeps alpha/tint/emissive on the live node via pulse —
; bake those into the clone store so the snapshot stays visible without a pulse.
Function CopyOverlaysFrom(ObjectReference akFrom, ObjectReference akTo, Bool abFemale) Global
	If !(akFrom as Actor) || !(akTo as Actor)
		Return
	EndIf
	NiOverride.AddOverlays(akTo)

	String[] areas = new String[4]
	areas[0] = "Body"
	areas[1] = "Face"
	areas[2] = "Hands"
	areas[3] = "Feet"
	Int[] counts = new Int[4]
	counts[0] = 12
	counts[1] = 6
	counts[2] = 6
	counts[3] = 6

	Int a = 0
	While a < 4
		Int i = 0
		While i < counts[a]
			String node = areas[a] + " [ovl" + i + "]"
			String tex = NiOverride.GetNodeOverrideString(akFrom, abFemale, node, 9, 0)
			If !_IsDefaultOverlay(tex)
				NiOverride.AddNodeOverrideString(akTo, abFemale, node, 9, 0, tex, True)

				String tex1 = NiOverride.GetNodeOverrideString(akFrom, abFemale, node, 9, 1)
				If !_IsDefaultOverlay(tex1)
					NiOverride.AddNodeOverrideString(akTo, abFemale, node, 9, 1, tex1, True)
				EndIf

				; Live pulse props first (MTF); fall back to store; textured slots default visible.
				Float alpha = NiOverride.GetNodePropertyFloat(akFrom, False, node, 8, -1)
				If alpha <= 0.0
					alpha = NiOverride.GetNodeOverrideFloat(akFrom, abFemale, node, 8, -1)
				EndIf
				If alpha <= 0.0
					alpha = 1.0
				ElseIf alpha > 1.0
					alpha = 1.0
				EndIf

				Float gloss = NiOverride.GetNodeOverrideFloat(akFrom, abFemale, node, 2, -1)
				Float spec = NiOverride.GetNodeOverrideFloat(akFrom, abFemale, node, 3, -1)
				If gloss <= 0.0
					gloss = 5.0 * alpha
				EndIf
				If spec <= 0.0
					spec = 1.0 * alpha
				EndIf

				Int tint = NiOverride.GetNodePropertyInt(akFrom, False, node, 7, -1)
				If tint == 0
					; 0 is black when the slot really stores it, otherwise "not read".
					If NiOverride.HasNodeOverride(akFrom, abFemale, node, 7, -1)
						tint = NiOverride.GetNodeOverrideInt(akFrom, abFemale, node, 7, -1)
					Else
						tint = 16777215
					EndIf
				EndIf

				Int em = NiOverride.GetNodePropertyInt(akFrom, False, node, 0, -1)
				If em == 0 && NiOverride.HasNodeOverride(akFrom, abFemale, node, 0, -1)
					em = NiOverride.GetNodeOverrideInt(akFrom, abFemale, node, 0, -1)
				EndIf
				Float emMult = NiOverride.GetNodePropertyFloat(akFrom, False, node, 1, -1)
				If emMult <= 0.0 && NiOverride.HasNodeOverride(akFrom, abFemale, node, 1, -1)
					emMult = NiOverride.GetNodeOverrideFloat(akFrom, abFemale, node, 1, -1)
				EndIf

				NiOverride.AddNodeOverrideFloat(akTo, abFemale, node, 8, -1, alpha, True)
				NiOverride.AddNodeOverrideFloat(akTo, abFemale, node, 2, -1, gloss, True)
				NiOverride.AddNodeOverrideFloat(akTo, abFemale, node, 3, -1, spec, True)
				NiOverride.AddNodeOverrideInt(akTo, abFemale, node, 7, -1, tint, True)
				If em != 0
					NiOverride.AddNodeOverrideInt(akTo, abFemale, node, 0, -1, em, True)
				EndIf
				If emMult > 0.0
					NiOverride.AddNodeOverrideFloat(akTo, abFemale, node, 1, -1, emMult, True)
				EndIf
			EndIf
			i += 1
		EndWhile
		a += 1
	EndWhile

	NiOverride.ApplyNodeOverrides(akTo)
EndFunction
