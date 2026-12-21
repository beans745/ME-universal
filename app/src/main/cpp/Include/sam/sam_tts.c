// Software Automatic Mouth (SAM) glue code for the II Universal soundboard.
// SAM is the classic 1982 C64 robot speech synthesizer by Don't Ask Software,
// adapted to C by Sebastian Macke (https://github.com/s-macke/SAM).
// Only a single static 30-second output buffer is used (see sam.c patch).

#include <string.h>

#include "sam.h"
#include "reciter.h"
#include "sam_tts.h"

int debug = 0;

int SamSynthText(const char* asciiUpper, int speed, int pitch, int throat, int mouth,
                 const unsigned char** out, int* outSamples, int maxSamples) {
    if (!asciiUpper || !*asciiUpper || !out || !outSamples) return 0;

    char buf[256];
    memset(buf, 0, sizeof(buf));
    size_t n = strlen(asciiUpper);
    if (n > 253) n = 253;
    memcpy(buf, asciiUpper, n);

    if (speed < 1) speed = 1;
    if (speed > 255) speed = 255;
    if (pitch < 0) pitch = 0;
    if (pitch > 255) pitch = 255;
    if (throat < 0) throat = 0;
    if (throat > 255) throat = 255;
    if (mouth < 0) mouth = 0;
    if (mouth > 255) mouth = 255;

    SetSpeed((unsigned char) speed);
    SetPitch((unsigned char) pitch);
    SetThroat((unsigned char) throat);
    SetMouth((unsigned char) mouth);

    // The reciter expects the text terminated by '[' (the phonetic input /
    // text-to-phoneme sentinel) and writes the phoneme string back into buf.
    buf[n] = '[';
    buf[n + 1] = 0;
    if (!TextToPhonemes((unsigned char*) buf)) return 0;

    SetInput(buf);
    if (!SAMMain()) return 0;

    int total = GetBufferLength() / 50;
    if (total <= 0) return 0;
    if (maxSamples > 0 && total > maxSamples) total = maxSamples;
    *out = (const unsigned char*) GetBuffer();
    *outSamples = total;
    return 1;
}
