#include "CommandHistory.h"
#include "EntityClipboard.h"
#include "SerializedComponent.h"

// Defined out-of-line so the engine DLL and the GameScripts DLL share
// one instance (an inline function-local static is duplicated per module).
CommandHistory &CommandHistory::get()
{
	static CommandHistory instance;
	return instance;
}

// Defined out-of-line so the engine DLL and the GameScripts DLL share
// one instance (an inline function-local static is duplicated per module).
EntityClipboard &EntityClipboard::get()
{
	static EntityClipboard instance;
	return instance;
}
