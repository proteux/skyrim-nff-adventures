Scriptname NiOverride Hidden

Function AddOverlays(Actor akTarget) Global Native
Bool Function HasOverlays(Actor akTarget) Global Native
Function RemoveOverlays(Actor akTarget) Global Native

Function ApplyNodeOverrides(Actor akTarget) Global Native

Bool Function HasNodeOverride(Actor akTarget, Bool isFemale, String node, Int key, Int index) Global Native
Function AddNodeOverrideFloat(Actor akTarget, Bool isFemale, String node, Int key, Int index, Float value, Bool persist) Global Native
Function AddNodeOverrideInt(Actor akTarget, Bool isFemale, String node, Int key, Int index, Int value, Bool persist) Global Native
Function AddNodeOverrideString(Actor akTarget, Bool isFemale, String node, Int key, Int index, String value, Bool persist) Global Native
Function RemoveNodeOverride(Actor akTarget, Bool isFemale, String node, Int key, Int index) Global Native
