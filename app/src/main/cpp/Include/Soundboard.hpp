#pragma once

#include <memory>
#include <string>
#include <vector>

namespace UM {
namespace SB {

// Custom soundboard: uploaded/decoded WAV/MP3/OGG/FLAC sounds played either
// as a local 2D preview or routed through Kord's local Svyaz voice pipeline
// (swap the local Svyaz.RealtimeAvatarVoice AudioClip and let the game's own
// Opus encoder/network sender transmit the frames).  No game network methods
// are invoked directly by this module.

void Init();
void Tick(float realDt);
void Reset();
void Shutdown();

// Upload/server + file library
bool StartServer();
void StopServer();
bool ServerRunning();
void SetAutoStart(bool on);
bool AutoStartEnabled();
void ScheduleAutoStart(float delaySeconds = 0.05f);
std::string UploadUrl();
std::string UploadDir();
void RefreshFiles(bool notify = false);
int FileCount();
std::string FileName(int idx);
int SelectedIndex();
void SelectIndex(int idx);
std::string SelectedName();

// Playback
bool MicAvailable();
bool PlayMic(int idx, bool loop);
bool PlayPreview(int idx, bool loop);
bool PlayBoth(int idx, bool loop);
void StopMic(bool notify = true);
void StopPreview();
void StopAll();
bool IsMicPlaying();
bool IsPreviewPlaying();
bool IsLoading();

// Synthetic (procedurally generated) PCM playback used by the emote songs.
// Returns the bitmask of outputs that actually started: 1 = Kord mic routing,
// 2 = local headset preview. Notifications from the underlying soundboard
// starters are suppressed so the caller can report one combined toast.
int PlaySyntheticPcm(std::shared_ptr<std::vector<float>> pcm, const std::string& name, bool loop,
                     bool tryMic, bool tryPreview);

// Robot voice (SAM text-to-speech)
// mode: 1 = mic routing, 2 = local preview. QueueTts is safe to call from the
// HTTP server thread; playback starts on the next main-thread Tick().
bool QueueTts(const std::string& text, int voice, int mode);
bool RepeatLastTts();
bool TtsAvailable();
int TtsVoiceCount();
std::string TtsVoiceId(int idx);

// In-menu robot voice: built-in on-panel keyboard text entry plus quick
// mic / local play actions for the typed words.
bool TtsKeyboardOpen();
bool OpenTtsKeyboard();
void CloseTtsKeyboard(bool commit = true);
std::string TypedTtsText();
void SetTypedTtsText(const std::string& text);
void TtsTypingAppend(const std::string& text);
void TtsTypingBackspace();
void TtsTypingClear();
int TtsMaxChars();
void SetTypedTtsVoice(int idx);
int TypedTtsVoice();
std::string TtsVoiceName(int idx);
bool SpeakTypedTts(int mode);
void StopTts();

// Gain / loop
void SetGain(float percent);
float GainPercent();
void SetLoop(bool loop);
bool LoopEnabled();

std::string StatusLine();

} // namespace SB
} // namespace UM
