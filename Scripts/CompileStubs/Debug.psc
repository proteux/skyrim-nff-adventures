Scriptname Debug Hidden

; Compile-only stub. The game already has Debug.pex.

Function Notification(string asNotificationMessage) global native

Function MessageBox(string asMessageBoxText) global native

Function Trace(string asTextToPrint, int aiSeverity = 0) global native

bool Function OpenUserLog(string asLogName) global native

bool Function TraceUser(string asLogName, string asTextToPrint, int aiSeverity = 0) global native
