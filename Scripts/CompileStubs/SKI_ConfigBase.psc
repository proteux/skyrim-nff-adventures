Scriptname SKI_ConfigBase extends Quest Hidden

string[] Property Pages Auto
int Property OPTION_FLAG_DISABLED = 1 AutoReadOnly
int Property TOP_TO_BOTTOM = 1 AutoReadOnly

Function SetCursorFillMode(int a_fillMode)
EndFunction

Function AddHeaderOption(string a_text)
EndFunction

int Function AddToggleOption(string a_text, bool a_checked)
	return 0
EndFunction

Function AddTextOption(string a_text, string a_value, int a_flags = 0)
EndFunction

Function SetToggleOptionValue(int a_option, bool a_checked)
EndFunction
