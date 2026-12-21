#pragma once

#include <string>

// Fortnite-style emote wheel + choreographed local rig emotes with original
// procedurally synthesized chiptune songs. Self-contained module: the menu
// registers the mods (Menu::BuildEmoteMods) and calls these entry points from
// its tick / reset / UI lifecycle. Rig transforms are only touched while an
// emote is active and restored on stop, reset, scene loss or shutdown.
namespace UM {

class Menu;

namespace EM {

void Init(Menu& M);
void Tick(Menu& M, float realDt);
void Reset(Menu& M);
void Shutdown(Menu& M);

// World-space emote wheel (separate canvas, opened by holding Y with the menu closed).
void SyncWheel(Menu& M);
void HandleWheelInput(Menu& M);
void RefreshWheelColors(Menu& M, bool force);
void DestroyWheel(Menu& M);

// Mod callbacks
void OnWheelEnabled(Menu& M, bool on);
void PlayIndex(Menu& M, int idx, bool fromWheel);
void PlayRandom(Menu& M);
void StopEmote(Menu& M, bool notify);
void PageStep(Menu& M, int dir, bool notify);
void SetSongMode(Menu& M, int idx);
void SetAnimSpeed(float mult);
void SetLoop(bool on);

// Actions (safe to call from mod lambdas / web /api/menu)
void ActionStop(Menu& M);
void ActionPrev(Menu& M);
void ActionNext(Menu& M);
void ActionRandom(Menu& M);

int EmoteCount();
const char* EmoteModId(int idx);
const char* EmoteName(int idx);
std::string StatusLine(Menu& M);

} // namespace EM
} // namespace UM
