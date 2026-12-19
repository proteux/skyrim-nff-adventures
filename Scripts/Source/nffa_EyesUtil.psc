Scriptname nffa_EyesUtil Hidden
{Soft eye texture swap via Actor.SetEyeTexture (same path as Dawnguard vamp turn).
Keeps FaceGen custom hair — no ChangeHeadPart / FaceGen remesh.
Takes ObjectReference + Form so C++ can pack TESObjectREFR* / TESForm*.}

Function SetEyes(ObjectReference akTarget, Form akTextureSet) Global
	Actor a = akTarget as Actor
	TextureSet t = akTextureSet as TextureSet
	If !a || !t
		Return
	EndIf
	a.SetEyeTexture(t)
EndFunction
