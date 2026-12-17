#include "ComponentRegistry.h"

// Defined out-of-line so the engine DLL and the GameScripts DLL share
// one instance (an inline function-local static is duplicated per module).
ComponentRegistry &ComponentRegistry::get()
{
	static ComponentRegistry instance;
	return instance;
}
