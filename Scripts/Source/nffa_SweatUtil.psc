Scriptname nffa_SweatUtil Hidden
{Sweaty skin through Wet Function Redux, called from C++ only when WetFunction.esp is loaded.
Uses the per-actor forced wetness its own MCM sets. Takes ObjectReference so C++ can pack it.}

Function SetSweaty(ObjectReference akTarget, Bool abOn) Global
	Actor who = akTarget as Actor
	Form cfg = Game.GetFormFromFile(0x000800, "WetFunction.esp")
	Spell ability = Game.GetFormFromFile(0x00182C, "WetFunction.esp") as Spell
	If !who || !cfg || !ability
		Return
	EndIf
	String forceKey = "WetFunction_Actor_wetnessForce"
	String rateKey = "WetFunction_Actor_wetnessRate"
	String stopKey = "WetFunction_Actor_autoStop"
	String markKey = "NFFA_Sweat"  ; 1 = the effect was already running, 2 = we started it
	String priorKey = "NFFA_SweatPriorForce"
	Int mark = StorageUtil.GetIntValue(who, markKey)

	If !abOn
		If mark == 0
			Return
		EndIf
		If StorageUtil.HasFloatValue(who, priorKey)
			StorageUtil.SetFloatValue(who, forceKey, StorageUtil.GetFloatValue(who, priorKey))
			StorageUtil.UnsetFloatValue(who, priorKey)
		Else
			StorageUtil.UnsetFloatValue(who, forceKey)
		EndIf
		; No rate tells the effect to clean up and stop. With autoStop set, Wet Function has adopted
		; them since and ends it on its own timer.
		If mark == 2 && !StorageUtil.HasFloatValue(who, stopKey)
			StorageUtil.UnsetFloatValue(who, rateKey)
		EndIf
		StorageUtil.UnsetIntValue(who, markKey)
		Return
	EndIf

	; Between "shows" and "soaked": sweaty skin, no droplets. Settings are empty until its MCM has run.
	Float shows = StorageUtil.GetFloatValue(cfg, "wetnessStart", 2.0)
	Float soaked = StorageUtil.GetFloatValue(cfg, "wetnessSoaked", 4.0)
	If mark == 0
		If StorageUtil.HasFloatValue(who, forceKey)
			StorageUtil.SetFloatValue(who, priorKey, StorageUtil.GetFloatValue(who, forceKey))
		EndIf
		If who.HasSpell(ability)
			StorageUtil.SetIntValue(who, markKey, 1)
		Else
			StorageUtil.SetIntValue(who, markKey, 2)
		EndIf
	EndIf
	StorageUtil.SetFloatValue(who, forceKey, shows + (soaked - shows) * 0.75)
	If !StorageUtil.HasFloatValue(who, rateKey)
		StorageUtil.SetFloatValue(who, rateKey, 0.0)
	EndIf
	If !who.HasSpell(ability)
		who.AddSpell(ability, False)
	EndIf
EndFunction
