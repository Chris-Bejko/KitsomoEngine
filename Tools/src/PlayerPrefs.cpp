#include "PlayerPrefs.h"

PlayerPrefs &PlayerPrefs::get()
{
	static PlayerPrefs instance;
	return instance;
}
