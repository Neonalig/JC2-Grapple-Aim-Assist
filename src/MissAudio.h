#pragma once

namespace grapple
{
// Called on the player controller thread with the game's FMOD system.
bool PlayMiss(void* system, const wchar_t* archive, void (*log)(const char*));
}
