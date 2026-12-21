#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// Software Automatic Mouth (SAM) robot voice wrapper.
// Synthesizes uppercase ASCII text to 22050 Hz unsigned 8-bit mono PCM.
// Returns 1 on success and fills *out (internal buffer, valid until the next
// call) and *outSamples.  Returns 0 if the text could not be spoken.
int SamSynthText(const char* asciiUpper, int speed, int pitch, int throat, int mouth,
                 const unsigned char** out, int* outSamples, int maxSamples);

#ifdef __cplusplus
}
#endif
