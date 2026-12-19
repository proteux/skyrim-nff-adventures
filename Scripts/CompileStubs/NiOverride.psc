Scriptname NiOverride Hidden
{Compile stub. RaceMenu/SKEE natives are bound with ObjectReference (TESObjectREFR*);
passing a typed Actor variable fails at runtime with "incompatible arguments".}

Function AddOverlays(ObjectReference akTarget) Global Native
Bool Function HasOverlays(ObjectReference akTarget) Global Native
Function RemoveOverlays(ObjectReference akTarget) Global Native

Function ApplyNodeOverrides(ObjectReference akTarget) Global Native

Bool Function HasNodeOverride(ObjectReference akTarget, Bool isFemale, String node, Int key, Int index) Global Native
Function AddNodeOverrideFloat(ObjectReference akTarget, Bool isFemale, String node, Int key, Int index, Float value, Bool persist) Global Native
Function AddNodeOverrideInt(ObjectReference akTarget, Bool isFemale, String node, Int key, Int index, Int value, Bool persist) Global Native
Function AddNodeOverrideString(ObjectReference akTarget, Bool isFemale, String node, Int key, Int index, String value, Bool persist) Global Native
Function RemoveNodeOverride(ObjectReference akTarget, Bool isFemale, String node, Int key, Int index) Global Native

Int Function GetNodeOverrideInt(ObjectReference akTarget, Bool isFemale, String node, Int key, Int index) Global Native
Float Function GetNodeOverrideFloat(ObjectReference akTarget, Bool isFemale, String node, Int key, Int index) Global Native
String Function GetNodeOverrideString(ObjectReference akTarget, Bool isFemale, String node, Int key, Int index) Global Native

; Live shader props (firstPerson, not isFemale). MTFPulse writes alpha/tint/emissive here.
Int Function GetNodePropertyInt(ObjectReference akTarget, Bool firstPerson, String node, Int key, Int index) Global Native
Float Function GetNodePropertyFloat(ObjectReference akTarget, Bool firstPerson, String node, Int key, Int index) Global Native
String Function GetNodePropertyString(ObjectReference akTarget, Bool firstPerson, String node, Int key, Int index) Global Native
