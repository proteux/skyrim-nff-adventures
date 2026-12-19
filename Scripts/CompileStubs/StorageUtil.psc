Scriptname StorageUtil Hidden

; Compile-only stub (PapyrusUtil). Never ship this .pex.

int Function FormListAdd(Form ObjKey, string KeyName, Form value, bool allowDuplicate = true) global native

int Function FormListClear(Form ObjKey, string KeyName) global native

int Function FormListCount(Form ObjKey, string KeyName) global native

int Function FormListFind(Form ObjKey, string KeyName, Form value) global native

Form Function FormListGet(Form ObjKey, string KeyName, int index) global native

int Function GetIntValue(Form ObjKey, string KeyName, int missing = 0) global native

; Must match PapyrusUtil — void return compiles to ::NoneVar and the set is discarded.
int Function SetIntValue(Form ObjKey, string KeyName, int value) global native

bool Function UnsetIntValue(Form ObjKey, string KeyName) global native

float Function GetFloatValue(Form ObjKey, string KeyName, float missing = 0.0) global native

; Must match PapyrusUtil — returns the value, like SetIntValue.
float Function SetFloatValue(Form ObjKey, string KeyName, float value) global native

bool Function UnsetFloatValue(Form ObjKey, string KeyName) global native

bool Function HasFloatValue(Form ObjKey, string KeyName) global native
