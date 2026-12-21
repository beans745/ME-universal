#include "Emotes.hpp"
#include "UniversalMenu.hpp"
#include "Soundboard.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace UM {
namespace EM {

using namespace UR;
using namespace U;

// ===========================================================================
// Catalog: 64 emotes (8 wheel pages x 8 slots), each with a choreography
// style and an original procedurally synthesized chiptune song. The songs are
// generated from scratch (never sampled or transcribed from existing music).
// ===========================================================================
enum AnimStyle : unsigned char {
    A_BOUNCE = 0, A_BILLY, A_FLOSS, A_DAB, A_WAVE, A_CLAP, A_WINDMILL, A_ROBOT,
    A_DISCO, A_SHIMMY, A_PUMP, A_SWAY, A_POSE, A_JOG, A_PAGEANT, A_CROSS,
    A_SALUTE, A_CHEER, A_FREEZE, A_TPOSE, A_ROLL, A_HEART, A_PUSH, A_TWIRL,
    A_TWIST, A_POP, A_ROOF, A_WIGGLE, A_BOW, A_STYLE_COUNT
};

struct EmoteDef {
    const char* id;       // mod id (emote_<slug>)
    const char* name;     // display name
    unsigned char style;  // AnimStyle
    unsigned char song;   // synth preset 0..15
    unsigned char root;   // root MIDI note
    unsigned char flags;  // bit0 = extra energetic amplitude / busy drums
    float bps;            // beats per second (tempo)
    float duration;       // seconds
};

static const EmoteDef kEmotes[] = {
    {"emote_billy_bounce", "Billy Bounce", A_BILLY, 0, 48, 1, 2.6f, 9.0f},
    {"emote_floss", "Floss", A_FLOSS, 1, 50, 0, 2.7f, 9.0f},
    {"emote_dab", "Dab", A_DAB, 2, 53, 0, 2.2f, 7.5f},
    {"emote_orange_justice", "Orange Justice", A_BOUNCE, 3, 52, 1, 2.4f, 9.5f},
    {"emote_take_the_l", "Take the L", A_POSE, 4, 55, 0, 2.1f, 8.5f},
    {"emote_best_mates", "Best Mates", A_WAVE, 5, 48, 0, 2.0f, 8.5f},
    {"emote_electro_shuffle", "Electro Shuffle", A_SHIMMY, 6, 50, 0, 2.7f, 9.0f},
    {"emote_fresh", "Fresh", A_PUMP, 7, 52, 0, 2.5f, 8.5f},

    {"emote_reanimated", "Reanimated", A_ROBOT, 8, 49, 0, 2.3f, 8.5f},
    {"emote_ride_the_pony", "Ride the Pony", A_JOG, 9, 51, 1, 2.8f, 9.0f},
    {"emote_default_dance", "Default Dance", A_BOUNCE, 10, 50, 0, 2.2f, 9.0f},
    {"emote_hype", "Hype", A_CHEER, 11, 55, 1, 2.6f, 8.5f},
    {"emote_llama_bell", "Llama Bell", A_CLAP, 12, 54, 0, 2.4f, 8.0f},
    {"emote_scenario", "Scenario", A_POSE, 13, 52, 0, 2.0f, 8.5f},
    {"emote_rollie", "Rollie", A_ROLL, 14, 53, 0, 2.5f, 8.5f},
    {"emote_windmill", "Windmill", A_WINDMILL, 15, 50, 1, 2.7f, 9.0f},

    {"emote_robot", "Robot", A_ROBOT, 0, 48, 0, 2.4f, 8.0f},
    {"emote_breakdown", "Breakdown", A_SHIMMY, 1, 52, 0, 2.5f, 8.5f},
    {"emote_star_power", "Star Power", A_POSE, 2, 55, 1, 2.3f, 8.5f},
    {"emote_glitter", "Glitter", A_WIGGLE, 3, 54, 0, 2.6f, 8.0f},
    {"emote_groove_jam", "Groove Jam", A_SWAY, 4, 50, 0, 2.2f, 9.0f},
    {"emote_slide_step", "Slide Step", A_JOG, 5, 53, 0, 2.5f, 8.5f},
    {"emote_tpose", "T-Pose", A_TPOSE, 6, 48, 0, 2.1f, 7.0f},
    {"emote_salute", "Salute", A_SALUTE, 7, 55, 0, 2.0f, 7.5f},

    {"emote_clap", "Clap", A_CLAP, 8, 52, 0, 2.4f, 8.0f},
    {"emote_wave", "Wave", A_WAVE, 9, 50, 0, 2.0f, 7.5f},
    {"emote_cheer", "Cheer", A_CHEER, 10, 56, 0, 2.5f, 8.0f},
    {"emote_disco", "Disco", A_DISCO, 11, 53, 1, 2.6f, 8.5f},
    {"emote_twist", "Twist", A_TWIST, 12, 52, 0, 2.7f, 8.5f},
    {"emote_pop_lock", "Pop Lock", A_POP, 13, 49, 0, 2.5f, 8.0f},
    {"emote_freeze", "Freeze", A_FREEZE, 14, 55, 0, 2.1f, 8.0f},
    {"emote_bow", "Bow", A_BOW, 15, 51, 0, 2.0f, 7.5f},

    {"emote_cross_step", "Cross Step", A_CROSS, 0, 50, 0, 2.4f, 8.5f},
    {"emote_wind_up", "Wind Up", A_WINDMILL, 1, 53, 0, 2.5f, 8.5f},
    {"emote_heart_hands", "Heart Hands", A_HEART, 2, 54, 0, 2.2f, 8.0f},
    {"emote_push_it", "Push It", A_PUSH, 3, 48, 0, 2.3f, 7.5f},
    {"emote_twirl", "Twirl", A_TWIRL, 4, 52, 0, 2.5f, 8.5f},
    {"emote_roof_raiser", "Roof Raiser", A_ROOF, 5, 50, 0, 2.6f, 8.5f},
    {"emote_wiggle", "Wiggle", A_WIGGLE, 6, 55, 0, 2.8f, 8.0f},
    {"emote_mannequin", "Mannequin", A_FREEZE, 7, 53, 0, 2.2f, 8.0f},

    {"emote_shimmy_pop", "Shimmy Pop", A_SHIMMY, 8, 51, 0, 2.7f, 8.5f},
    {"emote_bounce_pump", "Bounce Pump", A_PUMP, 9, 50, 1, 2.5f, 8.5f},
    {"emote_slow_sway", "Slow Sway", A_SWAY, 10, 52, 0, 2.0f, 9.0f},
    {"emote_victory_pose", "Victory Pose", A_POSE, 11, 55, 0, 2.2f, 8.0f},
    {"emote_running_man", "Running Man", A_JOG, 12, 53, 0, 2.6f, 8.5f},
    {"emote_parade_wave", "Parade Wave", A_PAGEANT, 13, 54, 0, 2.0f, 8.0f},
    {"emote_arm_cross", "Arm Cross", A_CROSS, 14, 50, 0, 2.3f, 8.0f},
    {"emote_windmill_spin", "Windmill Spin", A_WINDMILL, 15, 52, 1, 2.7f, 8.5f},

    {"emote_robo_box", "Robo Box", A_ROBOT, 0, 49, 0, 2.4f, 8.0f},
    {"emote_robot_glide", "Robot Glide", A_ROBOT, 1, 51, 0, 2.6f, 8.5f},
    {"emote_spotlight", "Spotlight", A_DISCO, 2, 54, 0, 2.4f, 8.5f},
    {"emote_rope_twirl", "Rope Twirl", A_TWIRL, 3, 52, 0, 2.6f, 8.5f},
    {"emote_heart_pop", "Heart Pop", A_HEART, 4, 55, 0, 2.3f, 8.0f},
    {"emote_twin_push", "Twin Push", A_PUSH, 5, 50, 0, 2.4f, 8.0f},
    {"emote_cheer_jump", "Cheer Jump", A_CHEER, 6, 56, 1, 2.7f, 8.5f},
    {"emote_dab_switch", "Dab Switch", A_DAB, 7, 53, 0, 2.4f, 8.0f},

    {"emote_jazz_hands", "Jazz Hands", A_WAVE, 8, 54, 0, 2.5f, 8.5f},
    {"emote_disco_point", "Disco Point", A_DISCO, 9, 55, 0, 2.6f, 8.5f},
    {"emote_floss_party", "Floss Party", A_FLOSS, 10, 52, 1, 2.8f, 9.0f},
    {"emote_bounce_bass", "Bounce Bass", A_BOUNCE, 11, 48, 1, 2.6f, 9.0f},
    {"emote_salute_spin", "Salute Spin", A_SALUTE, 12, 54, 0, 2.2f, 8.0f},
    {"emote_freeze_frame", "Freeze Frame", A_FREEZE, 13, 55, 0, 2.3f, 8.0f},
    {"emote_grand_bow", "Grand Bow", A_BOW, 14, 51, 0, 2.0f, 7.5f},
    {"emote_final_groove", "Final Groove", A_SWAY, 15, 53, 0, 2.2f, 9.0f},
};

static constexpr int kEmoteCount = (int) (sizeof(kEmotes) / sizeof(kEmotes[0]));
static constexpr int kWheelSlots = 8;
static constexpr int kWheelPages = 8;
static_assert(kEmoteCount == 64, "emote catalog must contain 64 emotes");
static_assert(kWheelSlots * kWheelPages == kEmoteCount, "wheel page layout mismatch");

// ===========================================================================
// Original procedural chiptune synthesizer (16 kHz mono float PCM)
// ===========================================================================
static constexpr int kRate = 16000;
static constexpr float kPi = 3.14159265358979f;

struct Rng {
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed ? seed : 0x1234567u) {}
    uint32_t next() {
        uint32_t x = s;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        s = x;
        return x;
    }
    float f() { return (float) (next() & 0xFFFFFFu) / 16777216.f; }
    int i(int n) { return n <= 1 ? 0 : (int) (next() % (uint32_t) n); }
};

static inline float OscSquare(float phase, float duty) {
    float p = phase - std::floor(phase);
    return p < duty ? 1.f : -1.f;
}
static inline float OscTri(float phase) {
    float p = phase - std::floor(phase);
    return 1.f - 4.f * std::fabs(p - 0.5f);
}
static inline float OscSaw(float phase) {
    float p = phase - std::floor(phase);
    return 2.f * p - 1.f;
}

static void SynthAddTone(std::vector<float>& buf, float startSec, float lenSec, float freq,
                         float amp, int wave, float duty, float decay,
                         float vibRate = 0.f, float vibDepth = 0.f, float slideSemis = 0.f) {
    if (amp == 0.f || lenSec <= 0.f || freq <= 1.f) return;
    int n = (int) buf.size();
    int start = (int) std::llround(startSec * kRate);
    int count = (int) std::llround(lenSec * kRate);
    if (count <= 0) return;
    float phase = 0.f;
    float att = 0.004f;
    for (int i = 0; i < count; i++) {
        int si = start + i;
        if (si < 0) continue;
        if (si >= n) break;
        float t = i / (float) kRate;
        float u = i / (float) count;
        float f = freq;
        if (slideSemis != 0.f) f *= std::pow(2.f, slideSemis * u / 12.f);
        if (vibDepth > 0.f && vibRate > 0.f) f *= 1.f + vibDepth * std::sin(2.f * kPi * vibRate * t);
        phase += f / (float) kRate;
        float env = (t < att ? t / att : std::exp(-(t - att) * decay)) * (1.f - u * u * u * 0.85f);
        float v;
        if (wave == 0) v = OscSquare(phase, duty);
        else if (wave == 1) v = OscTri(phase);
        else if (wave == 2) v = OscSaw(phase);
        else v = OscSquare(phase, 0.5f) * 0.55f + OscTri(phase) * 0.45f;
        buf[si] += v * amp * env;
    }
}

static void SynthAddKick(std::vector<float>& buf, float startSec, float amp) {
    int n = (int) buf.size();
    int start = (int) std::llround(startSec * kRate);
    int count = (int) (0.17f * kRate);
    float phase = 0.f;
    for (int i = 0; i < count; i++) {
        int si = start + i;
        if (si < 0) continue;
        if (si >= n) break;
        float t = i / (float) kRate;
        float u = i / (float) count;
        float f = 45.f + 115.f * std::exp(-t * 28.f);
        phase += f / (float) kRate;
        float env = std::exp(-t * 16.f) * (1.f - u * u);
        buf[si] += std::sin(2.f * kPi * phase) * amp * env;
    }
}

static void SynthAddNoise(std::vector<float>& buf, float startSec, float lenSec, float amp,
                          float hp, uint32_t& ns) {
    int n = (int) buf.size();
    int start = (int) std::llround(startSec * kRate);
    int count = (int) std::llround(lenSec * kRate);
    if (count <= 0) return;
    float prev = 0.f;
    for (int i = 0; i < count; i++) {
        int si = start + i;
        if (si < 0) continue;
        if (si >= n) break;
        uint32_t x = ns;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        ns = x;
        float r = ((float) (x & 0xFFFFu) / 32768.f) - 1.f;
        float v = r - prev * hp;
        prev = r;
        float t = i / (float) kRate;
        float u = i / (float) count;
        float env = std::exp(-t * (hp > 0.6f ? 72.f : 26.f)) * (1.f - u);
        buf[si] += v * amp * env;
    }
}

static std::shared_ptr<std::vector<float>> BuildSong(int idx) {
    if (idx < 0 || idx >= kEmoteCount) return nullptr;
    const EmoteDef& d = kEmotes[idx];
    int total = std::max(1, (int) std::llround(d.duration * kRate));
    auto out = std::make_shared<std::vector<float>>((size_t) total, 0.f);
    std::vector<float>& buf = *out;

    static const int kScales[6][7] = {
        {0, 2, 4, 5, 7, 9, 11}, // major
        {0, 2, 3, 5, 7, 8, 10}, // natural minor
        {0, 2, 3, 5, 7, 9, 10}, // dorian
        {0, 2, 4, 5, 7, 9, 10}, // mixolydian
        {0, 2, 4, 6, 7, 9, 11}, // lydian
        {0, 2, 3, 5, 7, 8, 11}, // harmonic minor
    };
    static const int kProgs[6][4] = {
        {0, 4, 5, 3}, {0, 5, 3, 4}, {0, 2, 3, 4},
        {5, 3, 0, 4}, {0, 3, 5, 4}, {0, 5, 1, 4},
    };
    int song = d.song & 15;
    int scaleIdx = (song * 2 + idx) % 6;
    int progIdx = (song * 3 + idx) % 6;
    const int* sc = kScales[scaleIdx];
    const int* pr = kProgs[progIdx];
    int leadWave = (song & 1) ? 0 : 3;
    float leadDuty = (song & 2) ? 0.25f : 0.5f;
    bool arpOn = (song & 4) != 0 || (idx % 3) == 0;
    bool fastDrums = (song & 8) != 0 || (d.flags & 1) != 0;
    bool echoOn = ((idx + song) & 1) == 0;
    float root = (float) d.root;
    float beatDur = 1.f / std::max(0.5f, d.bps);
    float e8 = beatDur * 0.5f;
    float e16 = beatDur * 0.25f;
    int totalBeats = (int) std::ceil(d.duration * d.bps);
    int bars = (totalBeats + 3) / 4;

    auto scaleMidi = [&](int deg, int octaveAdd) -> float {
        int oct = deg / 7;
        int di = deg % 7;
        if (di < 0) { di += 7; oct--; }
        return root + (float) sc[di] + 12.f * (float) (oct + octaveAdd);
    };
    auto midiHz = [](float m) { return 440.f * std::pow(2.f, (m - 69.f) / 12.f); };

    uint32_t noiseState = 0x9E3779B9u ^ (uint32_t) (idx * 2654435761u) ^ (uint32_t) (song * 97u);
    if (!noiseState) noiseState = 0xA341316Cu;

    for (int b = 0; b < bars; b++) {
        float barStart = (float) b * 4.f * beatDur;
        if (barStart >= d.duration) break;
        int cr = pr[b & 3];
        int ct[4] = {cr, cr + 2, cr + 4, cr + 7};

        // ---- lead melody: deterministic motif with chord-aware strong beats
        Rng mel((uint32_t) (idx * 739u + b * 131u + song * 37u + 11u));
        int prevDeg = cr + 2;
        for (int s = 0; s < 8; s++) {
            float st = barStart + (float) s * e8;
            if (st >= d.duration) break;
            if (s != 0 && mel.f() < 0.10f) continue;
            int deg;
            if ((s & 1) == 0) {
                // Strong beats land on chord tones, cycling inversions with small variation.
                int j = (s / 2 + b) & 3;
                deg = ct[j];
                if (s == 4 && (mel.i(3) == 0)) deg += (mel.i(2) ? 1 : -1);
            } else {
                int step = mel.i(5) - 2;
                if (step == 0 && mel.i(2)) step = 1;
                int tgt = prevDeg + step;
                if (tgt < cr - 2) tgt = cr;
                if (tgt > cr + 9) tgt = cr + 5;
                deg = tgt;
            }
            prevDeg = deg;
            float midi = scaleMidi(deg, 1);
            float hz = midiHz(midi);
            float amp = ((s & 3) == 0 ? 0.215f : 0.175f) * ((d.flags & 1) ? 1.08f : 1.f);
            float len = e8 * ((s & 1) == 0 ? 0.92f : 0.72f);
            SynthAddTone(buf, st, len, hz, amp, leadWave, leadDuty, 7.5f,
                         (s & 1) == 0 ? 5.6f : 0.f, (s & 1) == 0 ? 0.0045f : 0.f);
            if (echoOn) {
                SynthAddTone(buf, st + beatDur * 0.375f, len * 0.85f, hz * 0.5f, amp * 0.26f,
                             leadWave, leadDuty, 10.f);
            }
        }

        // ---- bass line
        for (int q = 0; q < 4; q++) {
            float st = barStart + (float) q * beatDur;
            if (st >= d.duration) break;
            float midi = root - 12.f + (float) sc[cr];
            float amp = q == 0 ? 0.26f : 0.20f;
            SynthAddTone(buf, st, beatDur * 0.82f, midiHz(midi), amp, 1, 0.5f, 3.4f);
            if (fastDrums && q != 0) {
                float stOff = st + e8;
                if (stOff < d.duration)
                    SynthAddTone(buf, stOff, e8 * 0.55f, midiHz(midi + 12.f), 0.09f, 0, 0.25f, 16.f);
            }
        }

        // ---- arpeggio sparkle
        if (arpOn) {
            for (int t = 0; t < 16; t++) {
                float st = barStart + (float) t * e16;
                if (st >= d.duration) break;
                int cdeg = ct[t & 3];
                float midi = scaleMidi(cdeg, 1 + ((t / 4) & 1));
                SynthAddTone(buf, st, e16 * 0.88f, midiHz(midi), 0.060f, 0, 0.25f, 18.f);
            }
        }

        // ---- drums
        for (int q = 0; q < 4; q++) {
            float st = barStart + (float) q * beatDur;
            if (st >= d.duration) break;
            if (q == 0 || q == 2) SynthAddKick(buf, st, 0.34f);
            if (q == 1 || q == 3) {
                SynthAddNoise(buf, st, 0.12f, 0.135f, 0.92f, noiseState);
                SynthAddKick(buf, st, 0.10f);
            }
            SynthAddNoise(buf, st, 0.040f, 0.045f, 0.96f, noiseState);
            SynthAddNoise(buf, st + e8, 0.030f, 0.032f, 0.96f, noiseState);
            if (fastDrums) {
                SynthAddNoise(buf, st + e16, 0.022f, 0.022f, 0.96f, noiseState);
                SynthAddNoise(buf, st + e16 * 3.f, 0.022f, 0.022f, 0.96f, noiseState);
            }
        }
        if ((b & 3) == 3) {
            // little fill into the next phrase
            float ft = barStart + 3.f * beatDur;
            SynthAddNoise(buf, ft + e8, 0.05f, 0.075f, 0.92f, noiseState);
            SynthAddNoise(buf, ft + e8 + e16, 0.05f, 0.085f, 0.92f, noiseState);
            SynthAddNoise(buf, ft + 3.f * e16 + e8, 0.06f, 0.10f, 0.92f, noiseState);
        }
    }

    // Master: gentle saturation, normalize and short click-free fades.
    const float fadeIn = 0.012f, fadeOut = 0.03f;
    for (int i = 0; i < total; i++) {
        float s = buf[(size_t) i] * 0.86f;
        s = std::tanh(s * 1.15f);
        float t = i / (float) kRate;
        float fade = 1.f;
        if (t < fadeIn) fade = t / fadeIn;
        float rem = d.duration - t;
        if (rem < fadeOut) fade *= std::max(0.f, rem / fadeOut);
        buf[(size_t) i] = s * fade * 0.84f;
    }
    return out;
}

static std::shared_ptr<std::vector<float>> gSongCache[kEmoteCount];

// Keep only the most recently used songs cached (~8 x 0.6 MB) so playing all
// 64 emotes never accumulates tens of megabytes in the game process. Any song
// evicted while still playing stays alive through the soundboard's shared_ptr.
static int gSongOrder[16];
static int gSongOrderN = 0;

static void TouchSongOrder(int idx) {
    int at = -1;
    for (int i = 0; i < gSongOrderN; i++)
        if (gSongOrder[i] == idx) { at = i; break; }
    if (at >= 0) {
        for (int i = at; i + 1 < gSongOrderN; i++) gSongOrder[i] = gSongOrder[i + 1];
        gSongOrderN--;
    } else if (gSongOrderN >= 16) {
        for (int i = 0; i + 1 < gSongOrderN; i++) gSongOrder[i] = gSongOrder[i + 1];
        gSongOrderN--;
    }
    gSongOrder[gSongOrderN++] = idx;
    while (gSongOrderN > 8) {
        int ev = gSongOrder[0];
        for (int i = 0; i + 1 < gSongOrderN; i++) gSongOrder[i] = gSongOrder[i + 1];
        gSongOrderN--;
        if (ev != idx) gSongCache[ev].reset();
    }
}

static std::shared_ptr<std::vector<float>> GetSong(int idx) {
    if (idx < 0 || idx >= kEmoteCount) return nullptr;
    if (!gSongCache[idx]) gSongCache[idx] = BuildSong(idx);
    TouchSongOrder(idx);
    return gSongCache[idx];
}

// ===========================================================================
// Runtime state
// ===========================================================================
enum WheelHitCode {
    WH_NONE = -1,
    WH_SLOT0 = 0,
    WH_SLOT7 = 7,
    WH_PREV = 100,
    WH_NEXT = 101,
    WH_RANDOM = 102,
    WH_CLOSE = 103,
    WH_HUB = 104
};

struct BoneState {
    void* tr = nullptr;
    Vector3 baseLocalPos{0.f, 0.f, 0.f};
    Quaternion baseLocalRot{0.f, 0.f, 0.f, 1.f};
    Vector3 baseScale{1.f, 1.f, 1.f};
    Vector3 baseWorldPos{0.f, 0.f, 0.f};
    Quaternion baseWorldRot{0.f, 0.f, 0.f, 1.f};
    bool captured = false;
    bool tempTr = false;
    void* tempGo = nullptr;
    GcHandle tempHandle = 0;
    // When an emote had to provide its own override target (GT VRMap / FG IKRigger).
    int slotKind = 0; // 0 none, 1 GT inline VRMap raw slot, 2 FG IKRigger overrideTarget field
    void* slotOwner = nullptr;
    size_t slotOff = 0;
    void* slotCls = nullptr;
    const char* slotFieldName = nullptr;
    void* slotOrig = nullptr;
    bool slotWrote = false;
};

struct WheelImage {
    void* go = nullptr;
    void* img = nullptr;
    void* rt = nullptr;
    Color col{1.f, 1.f, 1.f, 1.f};
    bool hasCol = false;
};

struct WheelText {
    void* go = nullptr;
    void* text = nullptr;
    void* rt = nullptr;
    std::string last;
    Color col{1.f, 1.f, 1.f, 1.f};
    bool hasCol = false;
};

struct EmoteState {
    bool inited = false;
    int activeIdx = -1;
    float emoteT = 0.f;
    float duration = 0.f;
    float animSpeed = 1.f;
    bool loopOn = false;
    int songMode = 0; // 0 Local + Mic, 1 Local Only, 2 Mute Songs
    bool audioLoopFlag = false;
    int rigKind = 0; // 0 none, 1 Kord, 2 GT, 3 FG, 4 generic
    void* rigObj = nullptr;
    void* rigRoot = nullptr;
    BoneState bones[3]; // 0 head, 1 right hand, 2 left hand

    int wheelPage = 0;
    int wheelHover = -1;
    bool wheelVisible = false;
    bool wheelBuilt = false;
    bool wheelWarnedNoUi = false;
    void* wheelRoot = nullptr;
    void* wheelCanvas = nullptr;
    void* wheelRt = nullptr;
    void* wheelCg = nullptr;
    float wheelGfxScale = 0.00088f;
    WheelImage wGlow, wPanel;
    WheelImage wSlotBg[kWheelSlots], wSlotAccent[kWheelSlots];
    WheelText wSlotT[kWheelSlots];
    WheelImage wHubGlow, wHubRing, wHubBg;
    WheelText wHubT;
    WheelImage wPrevBg, wNextBg, wRandomBg, wCloseBg;
    WheelText wPrevT, wNextT, wRandomT, wCloseT;
    WheelText wTitleT, wStatusT, wPageT;
};

static EmoteState g;

static inline float ClampF(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

static bool SameCol(Color a, Color b) {
    return std::fabs(a.r - b.r) < 0.003f && std::fabs(a.g - b.g) < 0.003f &&
           std::fabs(a.b - b.b) < 0.003f && std::fabs(a.a - b.a) < 0.003f;
}

static Color MixCol(Color a, Color b, float t) {
    t = ClampF(t, 0.f, 1.f);
    return Color(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t,
                 a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t);
}

// ===========================================================================
// Rig capture / animation / exact restoration
// ===========================================================================
struct BonePose {
    Vector3 headPos{0.f, 0.f, 0.f}, headRot{0.f, 0.f, 0.f};
    Vector3 rPos{0.f, 0.f, 0.f}, rRot{0.f, 0.f, 0.f};
    Vector3 lPos{0.f, 0.f, 0.f}, lRot{0.f, 0.f, 0.f};
};

static float BeatWave(float beat) { return beat * 2.f * kPi; }

static BonePose EvalPose(int style, float beat, bool energetic) {
    BonePose p;
    float a = BeatWave(beat);
    float s1 = std::sin(a), c1 = std::cos(a);
    float s2 = std::sin(a * 2.f), c2 = std::cos(a * 2.f);
    float ab = std::fabs(s1);
    switch (style) {
        case A_BILLY: {
            float pumpR = std::max(0.f, s1);
            float pumpL = std::max(0.f, -s1);
            float bounce = std::fabs(std::sin(a));
            p.headPos = Vector3(0.02f * s1, 0.10f * bounce - 0.02f, 0.03f * s2);
            p.headRot = Vector3(6.f * s2, 12.f * s1, 6.f * s2);
            p.rPos = Vector3(0.12f + 0.08f * pumpR, 0.28f + 0.34f * pumpR, 0.10f + 0.12f * pumpR);
            p.rRot = Vector3(-20.f * pumpR, 0.f, 18.f + 35.f * pumpR);
            p.lPos = Vector3(-0.12f - 0.08f * pumpL, 0.28f + 0.34f * pumpL, 0.10f + 0.12f * pumpL);
            p.lRot = Vector3(-20.f * pumpL, 0.f, -18.f - 35.f * pumpL);
            break;
        }
        case A_FLOSS: {
            p.headPos = Vector3(0.04f * s1, 0.03f * ab, 0.f);
            p.headRot = Vector3(0.f, 15.f * s1, 6.f * s1);
            p.rPos = Vector3(0.18f * s1, 0.10f + 0.03f * ab, 0.20f);
            p.rRot = Vector3(0.f, 0.f, -28.f - 18.f * s1);
            p.lPos = Vector3(0.18f * s1, 0.10f - 0.03f * ab, 0.20f);
            p.lRot = Vector3(0.f, 0.f, 28.f - 18.f * s1);
            break;
        }
        case A_DAB: {
            bool rightSide = std::fmod(beat, 4.f) < 2.f;
            float side = rightSide ? 1.f : -1.f;
            float pop = 0.5f + 0.5f * std::sin(a);
            p.headPos = Vector3(-0.03f * side, 0.01f * pop, 0.03f);
            p.headRot = Vector3(10.f, -18.f * side, -20.f * side);
            p.rPos = rightSide ? Vector3(-0.30f, 0.42f, 0.14f) : Vector3(-0.22f, -0.16f, 0.04f);
            p.rRot = Vector3(0.f, 0.f, rightSide ? -75.f : 28.f);
            p.lPos = rightSide ? Vector3(-0.22f, -0.16f, 0.04f) : Vector3(0.30f, 0.42f, 0.14f);
            p.lRot = Vector3(0.f, 0.f, rightSide ? 28.f : 75.f);
            break;
        }
        case A_WAVE: {
            float w = std::sin(a * 2.f);
            p.headPos = Vector3(0.f, 0.02f * w, 0.f);
            p.headRot = Vector3(0.f, 0.f, 6.f * w);
            p.rPos = Vector3(0.32f + 0.08f * w, 0.42f, 0.10f);
            p.rRot = Vector3(0.f, 0.f, 28.f + 22.f * w);
            p.lPos = Vector3(-0.32f + 0.08f * w, 0.42f, 0.10f);
            p.lRot = Vector3(0.f, 0.f, -28.f + 22.f * w);
            break;
        }
        case A_CLAP: {
            float cl = 0.5f + 0.5f * s2;
            p.headPos = Vector3(0.f, -0.02f + 0.02f * cl, 0.03f);
            p.headRot = Vector3(10.f * cl, 0.f, 0.f);
            p.rPos = Vector3(-0.16f + 0.14f * cl, 0.20f, 0.28f);
            p.rRot = Vector3(25.f, 0.f, 20.f);
            p.lPos = Vector3(0.16f - 0.14f * cl, 0.20f, 0.28f);
            p.lRot = Vector3(25.f, 0.f, -20.f);
            break;
        }
        case A_WINDMILL: {
            p.headPos = Vector3(0.f, 0.02f * s1, 0.02f * c1);
            p.headRot = Vector3(0.f, 8.f * s1, 0.f);
            p.rPos = Vector3(0.28f, 0.18f + 0.30f * s1, 0.26f * c1);
            p.rRot = Vector3(60.f * s1, 0.f, 25.f * c1);
            p.lPos = Vector3(-0.28f, 0.18f - 0.30f * s1, -0.26f * c1);
            p.lRot = Vector3(-60.f * s1, 0.f, -25.f * c1);
            break;
        }
        case A_ROBOT: {
            float q = std::floor(beat * 2.f) * 0.5f;
            float rs = std::sin(q * 2.f * kPi);
            float rc = std::cos(q * 2.f * kPi);
            p.headPos = Vector3(0.03f * rs, 0.02f * std::fabs(rs), 0.f);
            p.headRot = Vector3(0.f, 28.f * rs, 3.f * std::fabs(rs));
            p.rPos = Vector3(0.16f * std::fabs(rc), 0.20f + 0.18f * rs, 0.20f);
            p.rRot = Vector3(0.f, 0.f, 45.f * rs + 30.f * rc);
            p.lPos = Vector3(0.16f * std::fabs(rc), 0.20f - 0.18f * rs, 0.20f);
            p.lRot = Vector3(0.f, 0.f, 45.f * rs - 30.f * rc);
            break;
        }
        case A_DISCO: {
            bool rightSide = std::fmod(beat, 4.f) < 2.f;
            float side = rightSide ? 1.f : -1.f;
            p.headPos = Vector3(0.04f * side, -0.02f, 0.f);
            p.headRot = Vector3(0.f, 12.f * side, -6.f * side);
            p.rPos = rightSide ? Vector3(0.24f, 0.42f, 0.14f) : Vector3(-0.10f, -0.14f, 0.14f);
            p.rRot = Vector3(0.f, 0.f, rightSide ? -55.f : 35.f);
            p.lPos = rightSide ? Vector3(-0.10f, -0.14f, 0.14f) : Vector3(-0.24f, 0.42f, 0.14f);
            p.lRot = Vector3(0.f, 0.f, rightSide ? 35.f : 55.f);
            break;
        }
        case A_SHIMMY: {
            float sh = std::sin(a * 4.f);
            p.headPos = Vector3(0.04f * sh, 0.f, 0.f);
            p.headRot = Vector3(0.f, 0.f, 8.f * s2);
            p.rPos = Vector3(0.05f + 0.04f * sh, 0.02f * sh, 0.04f);
            p.rRot = Vector3(0.f, 0.f, -15.f + 12.f * sh);
            p.lPos = Vector3(-0.05f + 0.04f * sh, -0.02f * sh, 0.04f);
            p.lRot = Vector3(0.f, 0.f, 15.f + 12.f * sh);
            break;
        }
        case A_PUMP: {
            float pp = 0.5f + 0.5f * s1;
            p.headPos = Vector3(0.f, 0.05f * ab - 0.02f, 0.f);
            p.headRot = Vector3(6.f * s1, 0.f, 0.f);
            p.rPos = Vector3(0.10f, 0.20f + 0.30f * pp, 0.15f);
            p.rRot = Vector3(-15.f, 0.f, 20.f);
            p.lPos = Vector3(-0.10f, 0.20f + 0.30f * (1.f - pp), 0.15f);
            p.lRot = Vector3(-15.f, 0.f, -20.f);
            break;
        }
        case A_SWAY: {
            float sw = std::sin(a * 0.5f);
            float sw2 = std::sin(a * 0.5f + 0.6f);
            p.headPos = Vector3(0.07f * sw, 0.015f * s1, 0.f);
            p.headRot = Vector3(0.f, 5.f * sw, 9.f * sw);
            p.rPos = Vector3(0.14f + 0.10f * sw, 0.12f + 0.05f * sw2, 0.14f);
            p.rRot = Vector3(0.f, 0.f, -28.f + 10.f * sw);
            p.lPos = Vector3(-0.14f + 0.10f * sw, 0.12f - 0.05f * sw2, 0.14f);
            p.lRot = Vector3(0.f, 0.f, 28.f + 10.f * sw);
            break;
        }
        case A_POSE: {
            bool rightUp = std::fmod(beat, 6.f) < 3.f;
            float bounce = 0.02f * s1;
            p.headPos = Vector3(0.02f, bounce, 0.f);
            p.headRot = Vector3(0.f, rightUp ? 10.f : -10.f, rightUp ? -4.f : 4.f);
            p.rPos = rightUp ? Vector3(0.24f, 0.32f, 0.14f) : Vector3(-0.08f, -0.12f, 0.12f);
            p.rRot = Vector3(0.f, 0.f, rightUp ? -45.f : 30.f);
            p.lPos = rightUp ? Vector3(-0.08f, -0.12f, 0.12f) : Vector3(-0.24f, 0.32f, 0.14f);
            p.lRot = Vector3(0.f, 0.f, rightUp ? 30.f : 45.f);
            break;
        }
        case A_JOG: {
            float sw = std::sin(a * 2.f);
            p.headPos = Vector3(0.f, 0.04f * std::fabs(sw), 0.02f * sw);
            p.headRot = Vector3(6.f * sw, 0.f, 0.f);
            p.rPos = Vector3(0.06f, 0.12f * sw, 0.22f * sw);
            p.rRot = Vector3(-35.f * sw, 0.f, 16.f);
            p.lPos = Vector3(-0.06f, -0.12f * sw, -0.22f * sw);
            p.lRot = Vector3(35.f * sw, 0.f, -16.f);
            break;
        }
        case A_PAGEANT: {
            float w = std::sin(a * 2.f);
            float slow = std::sin(a * 0.5f);
            p.headPos = Vector3(0.f, 0.015f * slow, 0.f);
            p.headRot = Vector3(0.f, 12.f * slow, -6.f);
            p.rPos = Vector3(0.30f + 0.10f * w, 0.48f, 0.10f);
            p.rRot = Vector3(0.f, 0.f, 30.f + 25.f * w);
            p.lPos = Vector3(-0.06f, -0.14f, 0.10f);
            p.lRot = Vector3(0.f, 0.f, -25.f);
            break;
        }
        case A_CROSS: {
            float op = 0.5f + 0.5f * std::sin(a * 0.5f);
            p.headPos = Vector3(0.f, 0.02f * s1, 0.f);
            p.headRot = Vector3(0.f, 0.f, 5.f * s1);
            p.rPos = Vector3(-0.12f + 0.28f * op, 0.18f, 0.26f - 0.10f * op);
            p.rRot = Vector3(15.f, 0.f, 25.f * (1.f - op));
            p.lPos = Vector3(0.12f - 0.28f * op, 0.18f, 0.26f - 0.10f * op);
            p.lRot = Vector3(15.f, 0.f, -25.f * (1.f - op));
            break;
        }
        case A_SALUTE: {
            float nod = 0.5f + 0.5f * std::sin(a * 0.5f);
            p.headPos = Vector3(0.f, 0.f, 0.f);
            p.headRot = Vector3(5.f * nod, 0.f, 0.f);
            p.rPos = Vector3(-0.05f, 0.50f, 0.14f);
            p.rRot = Vector3(0.f, 0.f, 70.f);
            p.lPos = Vector3(-0.05f, 0.f, 0.02f);
            p.lRot = Vector3(0.f, 0.f, 8.f);
            break;
        }
        case A_CHEER: {
            float bob = ab;
            float pump = s2;
            p.headPos = Vector3(0.f, 0.07f * bob - 0.02f, 0.f);
            p.headRot = Vector3(-8.f * bob, 0.f, 0.f);
            p.rPos = Vector3(0.14f + 0.04f * pump, 0.52f + 0.09f * pump, 0.12f);
            p.rRot = Vector3(0.f, 0.f, -24.f);
            p.lPos = Vector3(-0.14f - 0.04f * pump, 0.52f - 0.09f * pump, 0.12f);
            p.lRot = Vector3(0.f, 0.f, 24.f);
            break;
        }
        case A_FREEZE: {
            float sw = std::sin(a * 0.5f);
            p.headPos = Vector3(0.02f * sw, 0.01f * sw, 0.f);
            p.headRot = Vector3(0.f, 8.f * sw, -5.f);
            p.rPos = Vector3(0.22f, 0.36f, 0.08f);
            p.rRot = Vector3(0.f, 0.f, -35.f);
            p.lPos = Vector3(-0.28f, 0.10f, 0.06f);
            p.lRot = Vector3(0.f, 0.f, 52.f);
            break;
        }
        case A_TPOSE: {
            p.headPos = Vector3(0.f, 0.02f * s1, 0.f);
            p.headRot = Vector3(0.f, 0.f, 0.f);
            p.rPos = Vector3(0.34f, 0.24f, 0.02f);
            p.rRot = Vector3(0.f, 0.f, -4.f);
            p.lPos = Vector3(-0.34f, 0.24f, 0.02f);
            p.lRot = Vector3(0.f, 0.f, 4.f);
            break;
        }
        case A_ROLL: {
            p.headPos = Vector3(0.f, 0.02f * s2, 0.f);
            p.headRot = Vector3(0.f, 8.f * c2, 0.f);
            p.rPos = Vector3(-0.10f + 0.12f * c2, 0.18f + 0.12f * s2, 0.24f);
            p.rRot = Vector3(25.f * c2, 0.f, 25.f * s2);
            p.lPos = Vector3(0.10f - 0.12f * c2, 0.18f - 0.12f * s2, 0.24f);
            p.lRot = Vector3(-25.f * c2, 0.f, -25.f * s2);
            break;
        }
        case A_HEART: {
            float pulse = 0.5f + 0.5f * s2;
            p.headPos = Vector3(0.f, 0.02f * pulse, 0.f);
            p.headRot = Vector3(6.f * pulse, 0.f, 0.f);
            p.rPos = Vector3(-0.10f - 0.02f * pulse, 0.22f, 0.22f);
            p.rRot = Vector3(0.f, 0.f, 38.f + 8.f * pulse);
            p.lPos = Vector3(0.10f + 0.02f * pulse, 0.22f, 0.22f);
            p.lRot = Vector3(0.f, 0.f, -38.f - 8.f * pulse);
            break;
        }
        case A_PUSH: {
            float push = s1;
            p.headPos = Vector3(0.f, -0.01f, 0.04f * push);
            p.headRot = Vector3(-4.f * push, 0.f, 0.f);
            p.rPos = Vector3(-0.06f, 0.20f, 0.30f + 0.12f * push);
            p.rRot = Vector3(-15.f, 0.f, 12.f);
            p.lPos = Vector3(0.06f, 0.20f, 0.30f + 0.12f * push);
            p.lRot = Vector3(-15.f, 0.f, -12.f);
            break;
        }
        case A_TWIRL: {
            p.headPos = Vector3(0.f, 0.02f * s1, 0.f);
            p.headRot = Vector3(0.f, 25.f * s1, 0.f);
            p.rPos = Vector3(0.22f * c1, 0.22f + 0.05f * s1, 0.24f * s1);
            p.rRot = Vector3(0.f, 0.f, -30.f);
            p.lPos = Vector3(-0.22f * c1, 0.22f - 0.05f * s1, -0.24f * s1);
            p.lRot = Vector3(0.f, 0.f, 30.f);
            break;
        }
        case A_TWIST: {
            p.headPos = Vector3(0.04f * s2, 0.f, 0.f);
            p.headRot = Vector3(0.f, 18.f * s2, 0.f);
            p.rPos = Vector3(-0.05f + 0.10f * s2, 0.02f, 0.12f);
            p.rRot = Vector3(0.f, 0.f, -18.f - 15.f * s2);
            p.lPos = Vector3(0.05f + 0.10f * s2, 0.02f, 0.12f);
            p.lRot = Vector3(0.f, 0.f, 18.f - 15.f * s2);
            break;
        }
        case A_POP: {
            float q = std::floor(beat * 4.f) * 0.25f;
            float side = (std::sin(q * kPi) >= 0.f) ? 1.f : -1.f;
            p.headPos = Vector3(0.05f * side, 0.f, 0.f);
            p.headRot = Vector3(0.f, 20.f * side, 10.f * side);
            p.rPos = side > 0.f ? Vector3(0.18f, 0.34f, 0.18f) : Vector3(0.02f, 0.04f, 0.18f);
            p.rRot = Vector3(0.f, 0.f, side > 0.f ? -40.f : -10.f);
            p.lPos = side > 0.f ? Vector3(-0.02f, 0.04f, 0.18f) : Vector3(-0.18f, 0.34f, 0.18f);
            p.lRot = Vector3(0.f, 0.f, side > 0.f ? 10.f : 40.f);
            break;
        }
        case A_ROOF: {
            float p1 = 0.5f + 0.5f * s1;
            float p2 = 1.f - p1;
            p.headPos = Vector3(0.f, 0.04f * s1, 0.f);
            p.headRot = Vector3(-12.f, 0.f, 0.f);
            p.rPos = Vector3(-0.08f, 0.34f + 0.36f * p1, 0.18f);
            p.rRot = Vector3(0.f, 0.f, 0.f);
            p.lPos = Vector3(0.08f, 0.34f + 0.36f * p2, 0.18f);
            p.lRot = Vector3(0.f, 0.f, 0.f);
            break;
        }
        case A_WIGGLE: {
            float s4 = std::sin(a * 4.f);
            p.headPos = Vector3(0.05f * s4, 0.015f * std::sin(a * 4.f + 1.f), 0.f);
            p.headRot = Vector3(0.f, 10.f * s4, 8.f * s4);
            p.rPos = Vector3(0.06f * std::sin(a * 4.f + 0.5f), 0.06f * std::cos(a * 4.f), 0.12f);
            p.rRot = Vector3(0.f, 0.f, -30.f + 25.f * s4);
            p.lPos = Vector3(0.06f * std::sin(a * 4.f + 0.5f), -0.06f * std::cos(a * 4.f), 0.12f);
            p.lRot = Vector3(0.f, 0.f, 30.f + 25.f * s4);
            break;
        }
        case A_BOW: {
            float bow = 0.5f - 0.5f * std::cos(a * 0.5f);
            p.headPos = Vector3(0.f, -0.08f * bow, 0.08f * bow);
            p.headRot = Vector3(38.f * bow, 0.f, 0.f);
            p.rPos = Vector3(-0.05f, 0.08f * bow, 0.10f + 0.12f * bow);
            p.rRot = Vector3(-22.f * bow, 0.f, 15.f);
            p.lPos = Vector3(0.05f, 0.08f * bow, 0.10f + 0.12f * bow);
            p.lRot = Vector3(-22.f * bow, 0.f, -15.f);
            break;
        }
        case A_BOUNCE:
        default: {
            float sw = s1;
            p.headPos = Vector3(0.f, 0.05f * ab - 0.015f, 0.02f * sw);
            p.headRot = Vector3(8.f * ab, 10.f * sw, 4.f * sw);
            p.rPos = Vector3(0.06f * (1.f + ab), 0.26f * ab + 0.06f * std::sin(a + 1.2f), 0.12f + 0.08f * sw);
            p.rRot = Vector3(18.f * sw, 0.f, 22.f + 10.f * ab);
            p.lPos = Vector3(-0.06f * (1.f + ab), 0.24f * (1.f - ab * 0.5f), 0.12f - 0.08f * sw);
            p.lRot = Vector3(18.f * sw, 0.f, -22.f - 10.f * (1.f - ab));
            break;
        }
    }
    if (energetic) {
        const float e = 1.16f;
        p.headPos = p.headPos * e;
        p.headRot = p.headRot * e;
        p.rPos = p.rPos * e;
        p.rRot = p.rRot * e;
        p.lPos = p.lPos * e;
        p.lRot = p.lRot * e;
    }
    return p;
}

static void CaptureExistingBone(BoneState& b, void* tr) {
    if (!tr || !IsAlive(tr)) return;
    b.tr = tr;
    b.baseLocalPos = GetLocalPosition(tr);
    b.baseLocalRot = GetLocalRotation(tr);
    b.baseScale = GetLocalScale(tr);
    b.baseWorldPos = GetPosition(tr);
    b.baseWorldRot = GetRotation(tr);
    b.captured = true;
}

static void ResetBoneSlot(BoneState& b) {
    if (b.slotWrote) {
        if (b.slotOwner && IsAlive(b.slotOwner)) {
            if (b.slotKind == 1) {
                if (b.slotOff) {
                    void** slot = reinterpret_cast<void**>((char*) b.slotOwner + b.slotOff);
                    if (*slot == b.tr) *slot = b.slotOrig;
                }
            } else if (b.slotKind == 2) {
                bool done = false;
                if (b.slotCls && b.slotFieldName && FindField(b.slotCls, b.slotFieldName)) {
                    void* cur = GetInstObject(b.slotOwner, b.slotCls, b.slotFieldName);
                    if (cur == b.tr) SetInstObject(b.slotOwner, b.slotCls, b.slotFieldName, b.slotOrig);
                    done = true;
                }
                if (!done) {
                    void** slot = reinterpret_cast<void**>((char*) b.slotOwner + 0x18);
                    if (*slot == b.tr) *slot = b.slotOrig;
                }
            }
        }
        b.slotWrote = false;
    }
    if (b.tempGo) {
        if (IsAlive(b.tempGo)) Destroy(b.tempGo);
        b.tempGo = nullptr;
    }
    if (b.tempHandle) {
        SafeGcHandleFree(b.tempHandle);
        b.tempHandle = 0;
    }
}

static void RestoreBone(BoneState& b) {
    if (b.captured && b.tr && IsAlive(b.tr)) {
        SetLocalPosition(b.tr, b.baseLocalPos);
        SetLocalRotation(b.tr, b.baseLocalRot);
        SetLocalScale(b.tr, b.baseScale);
    }
    ResetBoneSlot(b);
    b = BoneState{};
}

static void RestoreAllBones() {
    for (int i = 0; i < 3; i++) RestoreBone(g.bones[i]);
}

static bool PrepareTempBone(BoneState& b, void* parentTr, Vector3 localPos, const char* name) {
    void* go = CreateEmptyGameObject(name);
    if (!go) return false;
    void* tr = GOTransform(go);
    if (!tr) { Destroy(go); return false; }
    if (parentTr && IsAlive(parentTr)) {
        SetParent(tr, parentTr);
        SetLocalPosition(tr, localPos);
        SetLocalRotation(tr, Identity());
        SetLocalScale(tr, Vector3(1.f, 1.f, 1.f));
    }
    b.tempGo = go;
    b.tempTr = true;
    if (api.gchandle_new) b.tempHandle = api.gchandle_new(go, true);
    CaptureExistingBone(b, tr);
    return true;
}

static Vector3 DefaultTargetLocalPos(int bone, int rigKind) {
    float y = bone == 0 ? (rigKind == 3 ? 1.55f : 1.45f) : (rigKind == 3 ? 1.05f : 1.0f);
    float x = bone == 1 ? 0.28f : (bone == 2 ? -0.28f : 0.f);
    float z = bone == 0 ? 0.02f : 0.22f;
    return Vector3(x, y, z);
}

static void ApplyBonePose(BoneState& b, Vector3 posOff, Vector3 rotDeg, Quaternion rootRot, float scaleMul) {
    if (!b.captured || !b.tr || !IsAlive(b.tr)) return;
    Vector3 offWorld = Rotate(rootRot, posOff);
    Quaternion drot = Euler(rotDeg.x, rotDeg.y, rotDeg.z);
    void* parent = GetParent(b.tr);
    bool parentOk = parent && IsAlive(parent);
    Vector3 baseWorldNow;
    Quaternion baseWorldRotNow;
    if (parentOk) {
        baseWorldNow = TransformPoint(parent, b.baseLocalPos);
        baseWorldRotNow = Mul(GetRotation(parent), b.baseLocalRot);
    } else {
        baseWorldNow = b.baseWorldPos;
        baseWorldRotNow = b.baseWorldRot;
    }
    Vector3 desiredWorldPos = baseWorldNow + offWorld;
    Quaternion spin = Mul(Mul(rootRot, drot), Inv(rootRot));
    Quaternion desiredWorldRot = Mul(spin, baseWorldRotNow);
    if (parentOk) {
        Vector3 localPos = InverseTransformPoint(parent, desiredWorldPos);
        SetLocalPosition(b.tr, localPos);
        Quaternion parentRot = GetRotation(parent);
        SetLocalRotation(b.tr, Mul(Inv(parentRot), desiredWorldRot));
    } else {
        SetPosition(b.tr, desiredWorldPos);
        SetRotation(b.tr, desiredWorldRot);
    }
    SetLocalScale(b.tr, b.baseScale * scaleMul);
}

static void* KordAvatarBone(Menu& M, void* av, const char* field, size_t rawOff) {
    void* tr = M.kordAvatarCls ? GetInstObject(av, M.kordAvatarCls, field) : nullptr;
    if (!tr || !IsAlive(tr)) {
        tr = *reinterpret_cast<void**>((char*) av + rawOff);
        if (tr && !IsAlive(tr)) tr = nullptr;
    }
    return tr;
}

static bool CaptureKordRig(Menu& M) {
    void* av = M.KordLocalAvatar();
    if (!av || !IsAlive(av)) return false;
    g.rigKind = 1;
    g.rigObj = av;
    g.rigRoot = CompTransform(av);
    CaptureExistingBone(g.bones[0], KordAvatarBone(M, av, "_head", 0x30));
    CaptureExistingBone(g.bones[1], KordAvatarBone(M, av, "_rightHand", 0x40));
    CaptureExistingBone(g.bones[2], KordAvatarBone(M, av, "_leftHand", 0x38));
    return g.bones[0].captured || g.bones[1].captured || g.bones[2].captured;
}

static bool CaptureGtRig(Menu& M) {
    void* rig = M.GtLocalRig();
    if (!rig || !IsAlive(rig)) return false;
    void* root = CompTransform(rig);
    g.rigKind = 2;
    g.rigObj = rig;
    g.rigRoot = root;
    static void* vrmapCls = nullptr;
    static bool triedMap = false;
    if (!triedMap) {
        triedMap = true;
        vrmapCls = FindClassAnywhere("VRMap");
    }
    const char* names[3] = {"head", "rightHand", "leftHand"};
    const size_t rawOff[3] = {0x40, 0x48, 0x50};
    const char* tempNames[3] = {"IIUni_EmoteHead", "IIUni_EmoteR", "IIUni_EmoteL"};
    for (int i = 0; i < 3; i++) {
        size_t slotOff = rawOff[i];
        if (M.gtRigCls && vrmapCls && api.field_get_offset) {
            void* hf = FindField(M.gtRigCls, names[i]);
            void* of = FindField(vrmapCls, "overrideTarget");
            if (hf && of) {
                size_t ho = api.field_get_offset(hf);
                size_t oo = api.field_get_offset(of);
                if (ho >= 0x10 && ho < 0x200 && oo >= 0x10 && oo < 0x80) slotOff = ho + oo;
            }
        }
        if (slotOff < 0x20 || slotOff > 0x180) slotOff = rawOff[i];
        void* tr = *reinterpret_cast<void**>((char*) rig + slotOff);
        if (tr && !IsAlive(tr)) tr = nullptr;
        BoneState& b = g.bones[i];
        if (tr) {
            CaptureExistingBone(b, tr);
        } else if (PrepareTempBone(b, root, DefaultTargetLocalPos(i, 2), tempNames[i])) {
            b.slotKind = 1;
            b.slotOwner = rig;
            b.slotOff = slotOff;
            b.slotOrig = nullptr;
            *reinterpret_cast<void**>((char*) rig + slotOff) = b.tr;
            b.slotWrote = true;
        }
    }
    return g.bones[0].captured || g.bones[1].captured || g.bones[2].captured;
}

static void* FgIkClass() {
    static void* cls = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        cls = FindClassAnywhere("IKRigger");
    }
    return cls;
}

static void* FgRigFieldObj(Menu& M, void* rig, const char* field, size_t rawOff) {
    void* v = M.fgRigCls ? GetInstObject(rig, M.fgRigCls, field) : nullptr;
    if (!v || !IsAlive(v)) {
        v = *reinterpret_cast<void**>((char*) rig + rawOff);
        if (v && !IsAlive(v)) v = nullptr;
    }
    return v;
}

static bool CaptureFgRig(Menu& M) {
    void* rig = M.FgRig();
    if (!rig || !IsAlive(rig)) return false;
    void* root = CompTransform(rig);
    g.rigKind = 3;
    g.rigObj = rig;
    g.rigRoot = root;
    void* ikCls = FgIkClass();
    const char* rigFields[3] = {"head", "rightHand", "leftHand"};
    const size_t rigOff[3] = {0x20, 0x28, 0x30};
    const char* tempNames[3] = {"IIUni_FgEmoteHead", "IIUni_FgEmoteR", "IIUni_FgEmoteL"};
    for (int i = 0; i < 3; i++) {
        void* ik = FgRigFieldObj(M, rig, rigFields[i], rigOff[i]);
        if (!ik || !IsAlive(ik)) continue;
        void* tr = nullptr;
        if (ikCls) tr = GetInstObject(ik, ikCls, "overrideTarget");
        if ((!tr || !IsAlive(tr)) && !(ikCls && FindField(ikCls, "overrideTarget"))) {
            tr = *reinterpret_cast<void**>((char*) ik + 0x18);
            if (tr && !IsAlive(tr)) tr = nullptr;
        }
        BoneState& b = g.bones[i];
        if (tr) {
            CaptureExistingBone(b, tr);
        } else if (PrepareTempBone(b, root, DefaultTargetLocalPos(i, 3), tempNames[i])) {
            bool wrote = false;
            if (ikCls && FindField(ikCls, "overrideTarget")) {
                SetInstObject(ik, ikCls, "overrideTarget", b.tr);
                wrote = true;
            } else {
                *reinterpret_cast<void**>((char*) ik + 0x18) = b.tr;
                wrote = true;
            }
            if (wrote) {
                b.slotKind = 2;
                b.slotOwner = ik;
                b.slotCls = ikCls;
                b.slotFieldName = "overrideTarget";
                b.slotOrig = nullptr;
                b.slotWrote = true;
            }
        }
    }
    return g.bones[0].captured || g.bones[1].captured || g.bones[2].captured;
}

static std::string LowerAscii(const std::string& s) {
    std::string out = s;
    for (char& ch : out)
        if (ch >= 'A' && ch <= 'Z') ch = (char) (ch - 'A' + 'a');
    return out;
}

static void* FindGenericHead(Menu& M, Vector3 camPos) {
    if (M.playerT && IsAlive(M.playerT)) {
        std::vector<void*> stack;
        stack.push_back(M.playerT);
        for (int iter = 0; iter < 256 && !stack.empty(); iter++) {
            void* cur = stack.back();
            stack.pop_back();
            if (!cur || !IsAlive(cur)) continue;
            std::string low = LowerAscii(NameOf(CompGameObject(cur)));
            if (low.find("head") != std::string::npos && low.find("hand") == std::string::npos &&
                low.find("hat") == std::string::npos && low.find("above") == std::string::npos)
                return cur;
            int cc = ChildCount(cur);
            if (cc > 64) cc = 64;
            for (int i = 0; i < cc; i++) {
                void* ch = GetChild(cur, i);
                if (ch && IsAlive(ch)) stack.push_back(ch);
            }
        }
    }
    if (!cTransform) return nullptr;
    Vector3 ref = camPos;
    if (M.playerT && IsAlive(M.playerT)) ref = GetPosition(M.playerT) + Vector3(0.f, 1.15f, 0.f);
    void* best = nullptr;
    float bestD = 1.2f;
    for (void* t : FindObjectsOfType(cTransform)) {
        if (!t || !IsAlive(t)) continue;
        std::string low = LowerAscii(NameOf(CompGameObject(t)));
        if (low.find("head") == std::string::npos) continue;
        if (low.find("hand") != std::string::npos || low.find("hat") != std::string::npos ||
            low.find("above") != std::string::npos)
            continue;
        float d = Distance(GetPosition(t), ref);
        if (d < bestD) {
            bestD = d;
            best = t;
        }
    }
    return best;
}

static bool CaptureGenericRig(Menu& M) {
    void* r = M.FindHandTransform(true);
    void* l = M.FindHandTransform(false);
    Vector3 camPos = (M.camT && IsAlive(M.camT)) ? GetPosition(M.camT)
                    : ((M.playerT && IsAlive(M.playerT)) ? GetPosition(M.playerT) : Vector3(0.f, 0.f, 0.f));
    void* h = FindGenericHead(M, camPos);
    if (!r && !l && !h) return false;
    g.rigKind = 4;
    g.rigObj = (M.playerT && IsAlive(M.playerT)) ? M.playerT
              : ((M.playerGO && IsAlive(M.playerGO)) ? M.playerGO : nullptr);
    g.rigRoot = (M.playerT && IsAlive(M.playerT)) ? M.playerT : nullptr;
    if (!g.rigRoot) {
        void* any = h ? h : (r ? r : l);
        g.rigRoot = any ? GetParent(any) : nullptr;
    }
    CaptureExistingBone(g.bones[0], h);
    CaptureExistingBone(g.bones[1], r);
    CaptureExistingBone(g.bones[2], l);
    return g.bones[0].captured || g.bones[1].captured || g.bones[2].captured;
}

static bool CaptureRig(Menu& M) {
    for (int i = 0; i < 3; i++) g.bones[i] = BoneState{};
    g.rigKind = 0;
    g.rigObj = nullptr;
    g.rigRoot = nullptr;
    bool ok = false;
    if (M.isKord) ok = CaptureKordRig(M);
    else if (M.isGt) ok = CaptureGtRig(M);
    else if (M.isFg) ok = CaptureFgRig(M);
    if (!ok) {
        // Clean up any partial provider capture before trying the generic path.
        for (int i = 0; i < 3; i++) RestoreBone(g.bones[i]);
        g.rigKind = 0;
        g.rigObj = nullptr;
        g.rigRoot = nullptr;
        ok = CaptureGenericRig(M);
    }
    return ok;
}

static bool RigStillValid() {
    if (!g.rigObj || !IsAlive(g.rigObj)) return false;
    if (g.rigRoot && !IsAlive(g.rigRoot)) return false;
    bool any = false;
    for (int i = 0; i < 3; i++) {
        if (g.bones[i].captured && g.bones[i].tr && IsAlive(g.bones[i].tr)) any = true;
    }
    return any || g.rigKind == 0;
}

// ===========================================================================
// Songs / playback / lifecycle helpers
// ===========================================================================
static int StartEmoteAudio(int idx, bool loop) {
    if (g.songMode == 2) return 0;
    if (idx < 0 || idx >= kEmoteCount) return 0;
    auto song = GetSong(idx);
    if (!song) return 0;
    bool tryMic = g.songMode == 0;
    return SB::PlaySyntheticPcm(song, std::string("Emote song: ") + kEmotes[idx].name, loop,
                                tryMic, true);
}

static void NotifyEmotePlay(Menu& M, int idx, int audioMask, bool rigOk) {
    if (idx < 0 || idx >= kEmoteCount) return;
    std::string msg = std::string("Emote: ") + kEmotes[idx].name;
    if (g.songMode == 2) msg += " (song muted)";
    else if (audioMask == 0) msg += " (song unavailable)";
    else if (audioMask == 1) msg += " (mic)";
    else if (audioMask == 2) msg += " (local)";
    else if (audioMask == 3) msg += " (mic + local)";
    if (!rigOk) msg += " - no rig (song only)";
    M.Notify(msg, 2.2f);
}

static void StopActiveInternal(Menu& M, bool stopAudio, bool notify) {
    bool had = g.activeIdx >= 0;
    RestoreAllBones();
    g.activeIdx = -1;
    g.emoteT = 0.f;
    g.duration = 0.f;
    g.audioLoopFlag = false;
    g.rigKind = 0;
    g.rigObj = nullptr;
    g.rigRoot = nullptr;
    if (stopAudio) {
        SB::StopMic(false);
        SB::StopPreview();
    }
    if (notify) {
        if (had) M.Notify("Emote stopped", 1.6f);
        else M.Notify("No emote is playing", 1.6f);
    }
    (void) M;
}

void PlayIndex(Menu& M, int idx, bool fromWheel) {
    if (idx < 0) idx = 0;
    if (idx >= kEmoteCount) idx = kEmoteCount - 1;
    // Switching emotes: restore the previous rig pose and silence its song.
    RestoreAllBones();
    SB::StopMic(false);
    SB::StopPreview();
    g.activeIdx = idx;
    g.emoteT = 0.f;
    g.duration = kEmotes[idx].duration;
    g.audioLoopFlag = g.loopOn;
    bool rigOk = CaptureRig(M);
    int mask = StartEmoteAudio(idx, g.loopOn);
    NotifyEmotePlay(M, idx, mask, rigOk);
    Log("emote: start #%d '%s' rigKind=%d rigOk=%d audio=%d loop=%d speed=%.2f wheel=%d",
        idx, kEmotes[idx].name, g.rigKind, rigOk ? 1 : 0, mask, g.loopOn ? 1 : 0,
        g.animSpeed, fromWheel ? 1 : 0);
}

void PlayRandom(Menu& M) {
    static uint32_t seed = 0x51ED270Bu;
    seed = seed * 1664525u + 1013904223u;
    int idx = (int) ((seed >> 8) % (uint32_t) kEmoteCount);
    if (idx == g.activeIdx) idx = (idx + 1 + (int) ((seed >> 16) % (uint32_t) (kEmoteCount - 1))) % kEmoteCount;
    PlayIndex(M, idx, false);
}

void StopEmote(Menu& M, bool notify) { StopActiveInternal(M, true, notify); }

void PageStep(Menu& M, int dir, bool notify) {
    int before = g.wheelPage;
    int np = before + (dir >= 0 ? 1 : -1);
    if (np < 0) np = kWheelPages - 1;
    if (np >= kWheelPages) np = 0;
    g.wheelPage = np;
    g.wheelHover = -1;
    if (notify) {
        int first = g.wheelPage * kWheelSlots;
        std::string msg = "Emote Wheel page " + std::to_string(g.wheelPage + 1) + "/" +
                          std::to_string(kWheelPages) + ": " + kEmotes[first].name + ", " +
                          kEmotes[first + 1].name + ", ...";
        M.Notify(msg, 1.8f);
    }
    Log("emote wheel: page %d/%d", g.wheelPage + 1, kWheelPages);
}

void ActionStop(Menu& M) { StopEmote(M, true); }
void ActionPrev(Menu& M) { PageStep(M, -1, true); }
void ActionNext(Menu& M) { PageStep(M, 1, true); }
void ActionRandom(Menu& M) { PlayRandom(M); }

void SetSongMode(Menu& M, int idx) {
    if (idx < 0 || idx > 2) idx = 0;
    g.songMode = idx;
    if (g.activeIdx >= 0) {
        SB::StopMic(false);
        SB::StopPreview();
        if (g.songMode != 2) {
            int mask = StartEmoteAudio(g.activeIdx, g.loopOn);
            Log("emote: song mode %d restarted '%s' audio=%d", g.songMode, kEmotes[g.activeIdx].name, mask);
        }
    }
    (void) M;
}

void SetAnimSpeed(float mult) { g.animSpeed = ClampF(mult, 0.5f, 2.0f); }
void SetLoop(bool on) { g.loopOn = on; }

void OnWheelEnabled(Menu& M, bool on) {
    g.wheelHover = -1;
    if (!on) {
        if (g.wheelRoot && IsAlive(g.wheelRoot) && g.wheelVisible) {
            SetActive(g.wheelRoot, false);
            g.wheelVisible = false;
        }
        return;
    }
    g.wheelWarnedNoUi = false;
    if (M.uiCreated && (!M.uiUseUGUI || !M.uiFont)) {
        g.wheelWarnedNoUi = true;
        M.Notify("Emote Wheel needs the UGUI UI backend", 2.2f);
        return;
    }
    M.Notify("Hold Y (menu closed) to open the Emote Wheel", 2.4f);
}

int EmoteCount() { return kEmoteCount; }
const char* EmoteModId(int idx) {
    return (idx >= 0 && idx < kEmoteCount) ? kEmotes[idx].id : "";
}
const char* EmoteName(int idx) {
    return (idx >= 0 && idx < kEmoteCount) ? kEmotes[idx].name : "";
}

std::string StatusLine(Menu& M) {
    (void) M;
    std::string s = "emotes=" + std::to_string(kEmoteCount);
    s += " page=" + std::to_string(g.wheelPage + 1) + "/" + std::to_string(kWheelPages);
    s += " active=";
    if (g.activeIdx >= 0 && g.activeIdx < kEmoteCount) {
        s += kEmotes[g.activeIdx].name;
        char buf[48];
        snprintf(buf, sizeof(buf), " %.1fs", std::max(0.f, g.duration - g.emoteT));
        s += buf;
    } else {
        s += "none";
    }
    s += " rig=" + std::to_string(g.rigKind);
    s += " songMode=" + std::to_string(g.songMode);
    return s;
}

// ===========================================================================
// World-space emote wheel (dedicated UGUI canvas, opened by holding Y while menu is closed)
// ===========================================================================
static constexpr float kWheelSize = 700.f;
static constexpr float kPanelHalf = 331.f;
static constexpr float kSlotRadius = 214.f;
static constexpr float kSlotHalfW = 66.f;
static constexpr float kSlotHalfH = 50.f;

static Vector2 SlotCenterPx(int i) {
    float ang = (90.f - (float) i * 45.f) * 0.0174532924f;
    return Vector2(std::cos(ang) * kSlotRadius, std::sin(ang) * kSlotRadius);
}

static Rect RectCentered(float cx, float cy, float w, float h) {
    return Rect{cx - w * 0.5f, cy - h * 0.5f, cx + w * 0.5f, cy + h * 0.5f};
}
static Rect WheelPrevRect() { return RectCentered(-306.f, 0.f, 44.f, 84.f); }
static Rect WheelNextRect() { return RectCentered(306.f, 0.f, 44.f, 84.f); }
static Rect WheelRandomRect() { return RectCentered(-252.f, 300.f, 116.f, 34.f); }
static Rect WheelCloseRect() { return RectCentered(296.f, 300.f, 40.f, 34.f); }
static Rect WheelSlotRect(int i) {
    Vector2 c = SlotCenterPx(i);
    return RectCentered(c.x, c.y, kSlotHalfW * 2.f, kSlotHalfH * 2.f);
}

static void* MakeWheelObject(const char* name) {
    void* go = CreatePrimitive(3); // Cube stripped to a bare GameObject, like the menu UI.
    if (!go) return nullptr;
    void* col = GOGetComponent(go, cCollider);
    if (col) Destroy(col);
    void* rend = GOGetComponent(go, cRenderer);
    if (rend) Destroy(rend);
    if (Obj_set_name.valid()) CallI<void>(Obj_set_name, go, NewStringRaw(name));
    return go;
}

static void WheelSetupRect(void* rt, float x, float y, float w, float h) {
    if (!rt) return;
    CallI<void>(RT_set_anchorMin, rt, Vector2(0.5f, 0.5f));
    CallI<void>(RT_set_anchorMax, rt, Vector2(0.5f, 0.5f));
    CallI<void>(RT_set_pivot, rt, Vector2(0.5f, 0.5f));
    CallI<void>(RT_set_sizeDelta, rt, Vector2(w, h));
    CallI<void>(RT_set_anchoredPosition, rt, Vector2(x, y));
    Vector3 lp = GetLocalPosition(rt);
    if (std::fabs(lp.z) > 0.0001f) { lp.z = 0.f; SetLocalPosition(rt, lp); }
}

static bool WheelBuildImage(WheelImage& im, const char* name, float x, float y, float w, float h,
                            void* sprite, float ppuMult) {
    if (!g.wheelRt || !cImage || !Text_set_color.valid()) return false;
    void* go = MakeWheelObject(name);
    if (!go) return false;
    void* img = AddComponent(go, cImage);
    if (!img) { Destroy(go); return false; }
    void* tr = GOTransform(go);
    if (!tr) { Destroy(go); return false; }
    CallI<void>(Tr_SetParent, tr, g.wheelRt);
    SetLocalRotation(tr, Identity());
    SetLocalScale(tr, Vector3(1.f, 1.f, 1.f));
    void* rt = GOGetComponent(go, cRectTransform);
    if (!rt) rt = CompGetComponent(tr, cRectTransform);
    SetGraphicRaycastTarget(img, false);
    bool sliced = sprite && Img_set_sprite.valid() && Img_set_type.valid();
    if (Img_set_sprite.valid()) CallI<void>(Img_set_sprite, img, sliced ? sprite : nullptr);
    if (Img_set_type.valid()) CallI<void>(Img_set_type, img, sliced ? 1 : 0);
    if (sliced && ppuMult > 0.f && Img_set_pixelsPerUnitMultiplier.valid())
        CallI<void>(Img_set_pixelsPerUnitMultiplier, img, ppuMult);
    im.go = go;
    im.img = img;
    im.rt = rt;
    im.hasCol = false;
    if (rt) WheelSetupRect(rt, x, y, w, h);
    return true;
}

static bool WheelBuildText(WheelText& t, const char* name, float x, float y, float w, float h,
                           int fontSize, bool bold, bool wrap, void* font, const char* initial) {
    if (!g.wheelRt || !cUIText || !Text_set_text.valid() || !Text_set_font.valid() ||
        !Text_set_color.valid())
        return false;
    void* go = MakeWheelObject(name);
    if (!go) return false;
    void* txt = AddComponent(go, cUIText);
    if (!txt) { Destroy(go); return false; }
    void* ctr = GOTransform(go);
    if (!ctr) { Destroy(go); return false; }
    CallI<void>(Tr_SetParent, ctr, g.wheelRt);
    SetLocalRotation(ctr, Identity());
    SetLocalScale(ctr, Vector3(1.f, 1.f, 1.f));
    void* rt = GOGetComponent(go, cRectTransform);
    if (!rt) rt = CompGetComponent(ctr, cRectTransform);
    CallI<void>(Text_set_font, txt, font);
    CallI<void>(Text_set_fontSize, txt, fontSize);
    CallI<void>(Text_set_alignment, txt, 4); // MiddleCenter
    if (Text_set_supportRichText.valid()) CallI<void>(Text_set_supportRichText, txt, true);
    if (Text_set_resizeTextForBestFit.valid()) CallI<void>(Text_set_resizeTextForBestFit, txt, false);
    if (Text_set_horizontalOverflow.valid()) CallI<void>(Text_set_horizontalOverflow, txt, wrap ? 0 : 1);
    if (Text_set_verticalOverflow.valid()) CallI<void>(Text_set_verticalOverflow, txt, 1);
    if (Text_set_raycastTarget.valid()) CallI<void>(Text_set_raycastTarget, txt, false);
    if (Text_set_fontStyle.valid()) CallI<void>(Text_set_fontStyle, txt, bold ? 1 : 0);
    t.go = go;
    t.text = txt;
    t.rt = rt;
    t.last = initial ? initial : "";
    t.col = Color(1.f, 1.f, 1.f, 1.f);
    t.hasCol = true;
    SetGraphicColor(txt, t.col);
    if (Text_set_text.valid()) CallI<void>(Text_set_text, txt, NewStringRaw(t.last.c_str()));
    if (rt) WheelSetupRect(rt, x, y, w, h);
    return true;
}

static void WImgSet(WheelImage& im, Color c, bool force) {
    if (!im.img) return;
    if (!force && im.hasCol && SameCol(im.col, c)) return;
    SetGraphicColor(im.img, c);
    im.col = c;
    im.hasCol = true;
}

static void WTextSet(WheelText& t, Color c, bool force) {
    if (!t.text) return;
    if (force || !t.hasCol || !SameCol(t.col, c)) {
        SetGraphicColor(t.text, c);
        t.col = c;
        t.hasCol = true;
    }
}

static void WTextStr(WheelText& t, const std::string& s, bool force) {
    if (!t.text) return;
    if (!force && t.last == s) return;
    t.last = s;
    if (Text_set_text.valid()) CallI<void>(Text_set_text, t.text, NewStringRaw(s.c_str()));
}

void DestroyWheel(Menu& M) {
    (void) M;
    if (g.wheelRoot && IsAlive(g.wheelRoot)) Destroy(g.wheelRoot);
    g.wheelRoot = nullptr;
    g.wheelCanvas = nullptr;
    g.wheelRt = nullptr;
    g.wheelCg = nullptr;
    g.wheelBuilt = false;
    g.wheelVisible = false;
    g.wheelHover = -1;
    g.wGlow = WheelImage{};
    g.wPanel = WheelImage{};
    for (int i = 0; i < kWheelSlots; i++) {
        g.wSlotBg[i] = WheelImage{};
        g.wSlotAccent[i] = WheelImage{};
        g.wSlotT[i] = WheelText{};
    }
    g.wHubGlow = WheelImage{};
    g.wHubRing = WheelImage{};
    g.wHubBg = WheelImage{};
    g.wHubT = WheelText{};
    g.wPrevBg = WheelImage{};
    g.wNextBg = WheelImage{};
    g.wRandomBg = WheelImage{};
    g.wCloseBg = WheelImage{};
    g.wPrevT = WheelText{};
    g.wNextT = WheelText{};
    g.wRandomT = WheelText{};
    g.wCloseT = WheelText{};
    g.wTitleT = WheelText{};
    g.wStatusT = WheelText{};
    g.wPageT = WheelText{};
}

static bool BuildWheel(Menu& M) {
    if (g.wheelBuilt) return true;
    if (!M.uiCreated || !M.uiUseUGUI || !M.uiFont || !cCanvas || !cImage || !cUIText ||
        !Text_set_color.valid())
        return false;
    void* root = MakeWheelObject("IIUniEmoteWheelRoot");
    if (!root) return false;
    void* canvas = AddComponent(root, cCanvas);
    if (!canvas) { Destroy(root); return false; }
    void* rootTr = GOTransform(root);
    void* rootRt = GOGetComponent(root, cRectTransform);
    if (!rootRt) rootRt = CompGetComponent(rootTr, cRectTransform);
    if (!rootRt) rootRt = rootTr;
    if (!rootRt) { Destroy(root); return false; }
    g.wheelRoot = root;
    g.wheelCanvas = canvas;
    g.wheelRt = rootRt;
    CallI<void>(Canvas_set_renderMode, canvas, 2); // WorldSpace
    if (M.cam && Canvas_set_worldCamera.valid()) CallI<void>(Canvas_set_worldCamera, canvas, M.cam);
    if (cCanvasScaler) {
        void* scaler = AddComponent(root, cCanvasScaler);
        if (scaler && CS_set_dynamicPixelsPerUnit.valid())
            CallI<void>(CS_set_dynamicPixelsPerUnit, scaler, 1.f);
    }
    g.wheelCg = AddCanvasGroup(root);
    if (g.wheelCg) SetCanvasGroupAlpha(g.wheelCg, 1.f);
    CallI<void>(RT_set_sizeDelta, rootRt, Vector2(kWheelSize, kWheelSize));
    CallI<void>(RT_set_anchorMin, rootRt, Vector2(0.5f, 0.5f));
    CallI<void>(RT_set_anchorMax, rootRt, Vector2(0.5f, 0.5f));
    CallI<void>(RT_set_pivot, rootRt, Vector2(0.5f, 0.5f));
    SetLocalScale(rootRt, Vector3(g.wheelGfxScale, g.wheelGfxScale, g.wheelGfxScale));
    if (M.camT && IsAlive(M.camT)) {
        Vector3 cp = GetPosition(M.camT);
        Quaternion cr = GetRotation(M.camT);
        Vector3 fw = Rotate(cr, Vector3(0.f, 0.f, 1.f));
        SetPosition(rootRt, cp + fw * 0.95f);
        SetRotation(rootRt, cr);
    }
    SetActive(root, false);

    int st = M.uiStyleIdx;
    bool rounded = st == 0 || st == 2 || st == 3 || st == 6 || st == 7 || st == 8 || st == 10;
    void* sprite = rounded ? GetRoundedSprite() : nullptr;
    float ppu = st == 0 ? 0.78f : (st == 2 ? 1.0f : (st == 3 ? 0.90f : (st == 6 ? 0.85f :
                (st == 7 ? 1.15f : (st == 8 ? 0.86f : (st == 10 ? 0.92f : 1.0f))))));
    // Rounder sprite parameters for the circular hub (9-slice radius grows as ppu drops).
    float hubPpuGlow = rounded ? 0.14f : ppu;
    float hubPpuRing = rounded ? 0.15f : ppu;
    float hubPpuBg = rounded ? 0.13f : ppu;
    void* hubSprite = rounded ? sprite : nullptr;

    WheelBuildImage(g.wGlow, "IIUniEmoteWheelGlow", 0.f, 0.f, kWheelSize, kWheelSize, sprite, ppu);
    WheelBuildImage(g.wPanel, "IIUniEmoteWheelPanel", 0.f, 0.f, 660.f, 660.f, sprite, ppu);
    for (int i = 0; i < kWheelSlots; i++) {
        Vector2 c = SlotCenterPx(i);
        WheelBuildImage(g.wSlotBg[i], "IIUniEmoteSlotBg", c.x, c.y, kSlotHalfW * 2.f, kSlotHalfH * 2.f,
                        sprite, ppu);
        WheelBuildImage(g.wSlotAccent[i], "IIUniEmoteSlotAccent", c.x - kSlotHalfW + 9.f, c.y, 5.f, 76.f,
                        sprite, ppu);
    }
    WheelBuildImage(g.wHubGlow, "IIUniEmoteHubGlow", 0.f, 0.f, 204.f, 204.f, hubSprite, hubPpuGlow);
    WheelBuildImage(g.wHubRing, "IIUniEmoteHubRing", 0.f, 0.f, 196.f, 196.f, hubSprite, hubPpuRing);
    WheelBuildImage(g.wHubBg, "IIUniEmoteHubBg", 0.f, 0.f, 186.f, 186.f, hubSprite, hubPpuBg);
    Rect pr = WheelPrevRect();
    Rect nr = WheelNextRect();
    Rect rr = WheelRandomRect();
    Rect cr = WheelCloseRect();
    WheelBuildImage(g.wPrevBg, "IIUniEmotePrevBg", pr.cx(), pr.cy(), pr.w(), pr.h(), sprite, ppu);
    WheelBuildImage(g.wNextBg, "IIUniEmoteNextBg", nr.cx(), nr.cy(), nr.w(), nr.h(), sprite, ppu);
    WheelBuildImage(g.wRandomBg, "IIUniEmoteRandomBg", rr.cx(), rr.cy(), rr.w(), rr.h(), sprite, ppu);
    WheelBuildImage(g.wCloseBg, "IIUniEmoteCloseBg", cr.cx(), cr.cy(), cr.w(), cr.h(), sprite, ppu);

    void* font = M.uiFont;
    WheelBuildText(g.wTitleT, "IIUniEmoteTitle", 0.f, 303.f, 380.f, 26.f, 18, true, false, font, "EMOTE WHEEL");
    for (int i = 0; i < kWheelSlots; i++) {
        Vector2 c = SlotCenterPx(i);
        WheelBuildText(g.wSlotT[i], "IIUniEmoteSlotT", c.x, c.y, 120.f, 86.f, 14, true, true, font, "");
    }
    WheelBuildText(g.wHubT, "IIUniEmoteHubT", 0.f, 0.f, 168.f, 64.f, 20, true, false, font, "PLAY");
    WheelBuildText(g.wPrevT, "IIUniEmotePrevT", pr.cx(), pr.cy(), 40.f, 60.f, 24, true, false, font, "<");
    WheelBuildText(g.wNextT, "IIUniEmoteNextT", nr.cx(), nr.cy(), 40.f, 60.f, 24, true, false, font, ">");
    WheelBuildText(g.wRandomT, "IIUniEmoteRandomT", rr.cx(), rr.cy(), 110.f, 28.f, 12, true, false, font, "RANDOM");
    WheelBuildText(g.wCloseT, "IIUniEmoteCloseT", cr.cx(), cr.cy(), 36.f, 28.f, 15, true, false, font, "X");
    WheelBuildText(g.wStatusT, "IIUniEmoteStatusT", 0.f, -300.f, 580.f, 22.f, 13, false, false, font, "");
    WheelBuildText(g.wPageT, "IIUniEmotePageT", 0.f, -320.f, 580.f, 16.f, 11, false, false, font, "");

    g.wheelBuilt = true;
    g.wheelVisible = false;
    g.wheelHover = -1;
    RefreshWheelColors(M, true);
    Log("emote wheel: built canvas root=%p rt=%p elems style=%d rounded=%d", root, rootRt, st, rounded ? 1 : 0);
    return true;
}

void RefreshWheelColors(Menu& M, bool force) {
    if (!g.wheelBuilt || !g.wheelRoot || !IsAlive(g.wheelRoot)) return;
    Color acc = M.themeAccent, acc2 = M.themeAccent2;
    float op = ClampF(M.uiOpacity, 0.f, 1.f);
    int st = M.uiStyleIdx;
    bool galaxy = st == 0, glass = st == 3, minimal = st == 4, bold = st == 5, neon = st == 6;
    float pulse = M.reduceMotion ? 0.f : std::sin(M.uiAccentPhase * 2.1f);
    float pulse2 = M.reduceMotion ? 0.f : std::sin(M.uiAccentPhase * 3.0f);
    float p1 = 0.5f + 0.5f * pulse, p2 = 0.5f + 0.5f * pulse2;
    float np = (neon && !M.reduceMotion) ? (0.5f + 0.5f * std::sin(M.uiAccentPhase * 4.7f)) : 0.f;
    Color accent = MixCol(acc, acc2, 0.25f + 0.35f * p1);
    Color accentHot = MixCol(acc2, Color(1.f, 1.f, 1.f, 1.f), 0.28f + 0.22f * p2);
    Color panel = galaxy ? Color(0.016f + acc.r * 0.020f, 0.020f + acc.g * 0.016f,
                                 0.052f + acc.b * 0.030f, 0.965f * op)
                : minimal ? Color(0.026f, 0.030f, 0.042f, 0.975f * op)
                : bold ? Color(0.020f + acc.r * 0.055f, 0.024f + acc.g * 0.055f,
                               0.045f + acc.b * 0.075f, 0.975f * op)
                : glass ? Color(0.030f + acc.r * 0.030f, 0.040f + acc.g * 0.030f,
                                0.080f + acc.b * 0.040f, 0.84f * op)
                : Color(0.032f + acc.r * 0.022f, 0.042f + acc.g * 0.022f,
                        0.082f + acc.b * 0.028f, 0.955f * op);
    float glowA = (minimal ? 0.f : (0.20f + 0.12f * p1 + (neon ? 0.14f * np : 0.f))) * op;
    Color glow = Color(accent.r, accent.g, accent.b, glowA);
    Color card = galaxy ? Color(0.040f, 0.056f, 0.135f, 0.94f * op)
               : minimal ? Color(0.048f, 0.052f, 0.066f, 0.96f * op)
               : Color(0.035f + acc.r * 0.035f, 0.045f + acc.g * 0.035f,
                       0.085f + acc.b * 0.040f, 0.93f * op);
    Color cardHover = MixCol(card, accent, 0.32f);
    cardHover.a = ClampF(card.a + 0.04f, 0.f, 1.f);
    Color cardPlay = MixCol(card, accent, 0.46f);
    cardPlay.a = 0.985f * op;
    Color textMain(0.94f, 0.96f, 1.f, op);
    Color textDim(0.72f, 0.77f, 0.88f, 0.88f * op);
    Color danger(1.f, 0.38f, 0.40f, 1.f);

    WImgSet(g.wGlow, glow, force);
    WImgSet(g.wPanel, panel, force);
    WTextStr(g.wTitleT, "EMOTE WHEEL", force);
    WTextSet(g.wTitleT, Color(accentHot.r, accentHot.g, accentHot.b, op), force);

    for (int i = 0; i < kWheelSlots; i++) {
        int idx = g.wheelPage * kWheelSlots + i;
        if (idx < 0 || idx >= kEmoteCount) continue;
        WTextStr(g.wSlotT[i], kEmotes[idx].name, force);
        bool active = g.activeIdx == idx;
        bool hovered = g.wheelHover == WH_SLOT0 + i;
        WImgSet(g.wSlotBg[i], active ? cardPlay : (hovered ? cardHover : card), force);
        Color ac = active ? accentHot : (hovered ? accent : MixCol(accent, Color(1.f, 1.f, 1.f, 1.f), 0.12f));
        float aa = active ? 1.f : (hovered ? 0.95f : 0.58f);
        WImgSet(g.wSlotAccent[i], Color(ac.r, ac.g, ac.b, aa * op), force);
        WTextSet(g.wSlotT[i], active ? Color(1.f, 1.f, 1.f, op)
                                    : (hovered ? Color(1.f, 1.f, 1.f, 0.98f * op) : textMain), force);
    }

    bool hubHover = g.wheelHover == WH_HUB;
    bool hubActive = g.activeIdx >= 0;
    Color hubRing = hubHover ? accentHot : accent;
    Color hubBg = MixCol(panel, Color(0.f, 0.f, 0.f, 1.f), 0.22f);
    hubBg.a = 0.97f * op;
    float hubGlowA = (hubActive ? (0.30f + 0.14f * p1) : (0.16f + 0.08f * p1) + (hubHover ? 0.10f : 0.f)) * op;
    WImgSet(g.wHubGlow, Color((hubActive ? accentHot : accent).r, (hubActive ? accentHot : accent).g,
                              (hubActive ? accentHot : accent).b, hubGlowA), force);
    WImgSet(g.wHubRing, Color(hubRing.r, hubRing.g, hubRing.b, 0.95f * op), force);
    WImgSet(g.wHubBg, hubBg, force);
    WTextStr(g.wHubT, hubActive ? "STOP" : "PLAY", force);
    WTextSet(g.wHubT, hubActive ? Color(1.f, 1.f, 1.f, op)
                                : Color(accentHot.r, accentHot.g, accentHot.b, op), force);
    WTextStr(g.wPrevT, "<", force);
    WTextStr(g.wNextT, ">", force);
    WTextStr(g.wRandomT, "RANDOM", force);
    WTextStr(g.wCloseT, "X", force);
    WTextSet(g.wPrevT, textMain, force);
    WTextSet(g.wNextT, textMain, force);
    WTextSet(g.wRandomT, textMain, force);
    WTextSet(g.wCloseT, textMain, force);
    WImgSet(g.wPrevBg, g.wheelHover == WH_PREV ? cardHover : card, force);
    WImgSet(g.wNextBg, g.wheelHover == WH_NEXT ? cardHover : card, force);
    WImgSet(g.wRandomBg, g.wheelHover == WH_RANDOM ? cardHover : card, force);
    WImgSet(g.wCloseBg, g.wheelHover == WH_CLOSE ? MixCol(card, danger, 0.58f) : MixCol(card, danger, 0.24f), force);

    std::string status;
    Color statusCol = textDim;
    if (g.activeIdx >= 0 && g.activeIdx < kEmoteCount) {
        float rem = std::max(0.f, g.duration - g.emoteT);
        int tenths = (int) std::round(rem * 10.f);
        char buf[64];
        snprintf(buf, sizeof(buf), " (%.1fs", (float) tenths * 0.1f);
        status = std::string("Now playing: ") + kEmotes[g.activeIdx].name + buf;
        if (g.songMode == 2) status += ", muted";
        if (g.loopOn) status += ", loop";
        status += ")";
        statusCol = Color(accentHot.r, accentHot.g, accentHot.b, op);
    } else {
        status = "Pick an emote or tap RANDOM - hub stops playback";
    }
    WTextStr(g.wStatusT, status, force);
    WTextSet(g.wStatusT, statusCol, force);
    WTextStr(g.wPageT, "PAGE " + std::to_string(g.wheelPage + 1) + "/" + std::to_string(kWheelPages) +
                          "  -  EMOTES " + std::to_string(g.wheelPage * kWheelSlots + 1) + "-" +
                          std::to_string(g.wheelPage * kWheelSlots + kWheelSlots) + " OF " +
                          std::to_string(kEmoteCount), force);
    WTextSet(g.wPageT, Color(textDim.r, textDim.g, textDim.b, 0.78f * op), force);
}

void SyncWheel(Menu& M) {
    if (!g.inited) return;
    Mod* wm = M.FindMod("emote_wheel");
    // Fortnite-style: hold Y (left controller secondary button / desktop Y key)
    // to open the wheel; release Y or open/close the menu to hide it.
    bool held = M.input.leftSecondary;
    bool want = wm && wm->enabled && held && !M.open && !M.wasOpen && M.uiCreated;
    if (want && (!M.uiUseUGUI || !M.uiFont || !cImage || !cUIText || !Text_set_color.valid())) {
        if (!g.wheelWarnedNoUi) {
            g.wheelWarnedNoUi = true;
            M.Notify("Emote Wheel needs the UGUI UI backend", 2.2f);
        }
        want = false;
    }
    if (!want) {
        if (g.wheelRoot && IsAlive(g.wheelRoot) && g.wheelVisible) SetActive(g.wheelRoot, false);
        g.wheelVisible = false;
        g.wheelHover = -1;
        return;
    }
    if (!g.wheelBuilt || !g.wheelRoot || !IsAlive(g.wheelRoot) || !g.wheelRt || !IsAlive(g.wheelRt)) {
        if (g.wheelBuilt) DestroyWheel(M);
        if (!BuildWheel(M)) return;
    }
    if (!g.wheelVisible) {
        SetActive(g.wheelRoot, true);
        g.wheelVisible = true;
    }
    if (!M.camT || !IsAlive(M.camT)) {
        SetActive(g.wheelRoot, false);
        g.wheelVisible = false;
        return;
    }
    Vector3 cp = GetPosition(M.camT);
    Quaternion cr = GetRotation(M.camT);
    Vector3 fw = Rotate(cr, Vector3(0.f, 0.f, 1.f));
    SetPosition(g.wheelRt, cp + fw * 0.95f);
    SetRotation(g.wheelRt, cr);
    SetLocalScale(g.wheelRt, Vector3(g.wheelGfxScale, g.wheelGfxScale, g.wheelGfxScale));
    RefreshWheelColors(M, false);
}

static int WheelHitTest(float x, float y) {
    if (x * x + y * y <= 90.f * 90.f) return WH_HUB;
    for (int i = 0; i < kWheelSlots; i++)
        if (WheelSlotRect(i).contains(x, y)) return WH_SLOT0 + i;
    if (WheelPrevRect().contains(x, y)) return WH_PREV;
    if (WheelNextRect().contains(x, y)) return WH_NEXT;
    if (WheelRandomRect().contains(x, y)) return WH_RANDOM;
    if (WheelCloseRect().contains(x, y)) return WH_CLOSE;
    return WH_NONE;
}

static void WheelClick(Menu& M, int code) {
    if (code >= WH_SLOT0 && code <= WH_SLOT7) {
        int idx = g.wheelPage * kWheelSlots + (code - WH_SLOT0);
        PlayIndex(M, idx, true);
        return;
    }
    if (code == WH_PREV) {
        PageStep(M, -1, true);
        return;
    }
    if (code == WH_NEXT) {
        PageStep(M, 1, true);
        return;
    }
    if (code == WH_RANDOM) {
        PlayRandom(M);
        return;
    }
    if (code == WH_HUB) {
        if (g.activeIdx >= 0) StopEmote(M, true);
        else PlayRandom(M);
        return;
    }
    if (code == WH_CLOSE) {
        if (Mod* wm = M.FindMod("emote_wheel")) wm->enabled = false;
        if (g.wheelRoot && IsAlive(g.wheelRoot)) SetActive(g.wheelRoot, false);
        g.wheelVisible = false;
        g.wheelHover = -1;
        M.uiDirtyText = true;
        M.Notify("Emote Wheel hidden (emote keeps playing)", 1.8f);
    }
}

void HandleWheelInput(Menu& M) {
    if (!g.inited) return;
    SyncWheel(M);
    if (!g.wheelVisible || !g.wheelRt || !IsAlive(g.wheelRt)) return;
    if (!M.input.hasRay) {
        if (g.wheelHover != WH_NONE) {
            g.wheelHover = WH_NONE;
            RefreshWheelColors(M, true);
        }
        return;
    }
    Ray r = M.input.ray;
    if (Length(r.direction) < 1e-6f) return;
    Vector3 lo = InverseTransformPoint(g.wheelRt, r.origin);
    Vector3 lt = InverseTransformPoint(g.wheelRt, r.origin + r.direction * 5.f);
    Vector3 ld = lt - lo;
    if (std::fabs(ld.z) < 1e-9f) return;
    float planeZ = -14.f;
    float t = (planeZ - lo.z) / ld.z;
    if (t < 0.f || t > 1.f) {
        if (g.wheelHover != WH_NONE) {
            g.wheelHover = WH_NONE;
            RefreshWheelColors(M, true);
        }
        return;
    }
    Vector3 p = lo + ld * t;
    bool overPanel = std::fabs(p.x) <= kPanelHalf && std::fabs(p.y) <= kPanelHalf;
    if (!overPanel) {
        if (g.wheelHover != WH_NONE) {
            g.wheelHover = WH_NONE;
            RefreshWheelColors(M, true);
        }
        return;
    }
    Vector3 hitWorld = TransformPoint(g.wheelRt, Vector3(p.x, p.y, planeZ));
    Color pc = MixCol(MixCol(M.themeAccent, M.themeAccent2, 0.35f), Color(1.f, 1.f, 1.f, 1.f), 0.15f);
    M.UpdatePointerDot(hitWorld, true, pc);
    int hov = WheelHitTest(p.x, p.y);
    if (hov != g.wheelHover) {
        g.wheelHover = hov;
        RefreshWheelColors(M, true);
    }
    if (M.input.clickEdge) {
        // The wheel owns clicks anywhere over its panel so the world click
        // handler never fires on objects behind the wheel.
        M.input.clickEdge = false;
        if (hov != WH_NONE) {
            M.PlayUiSound(M.SFX_CLICK, 0.85f);
            M.Haptic(0.3f, 0.03f);
            WheelClick(M, hov);
        }
    }
}

// ===========================================================================
// Lifecycle / per-frame drive
// ===========================================================================
void Init(Menu& M) {
    (void) M;
    g.activeIdx = -1;
    g.emoteT = 0.f;
    g.duration = 0.f;
    g.animSpeed = 1.f;
    g.loopOn = false;
    g.songMode = 0;
    g.audioLoopFlag = false;
    g.rigKind = 0;
    g.rigObj = nullptr;
    g.rigRoot = nullptr;
    for (int i = 0; i < 3; i++) g.bones[i] = BoneState{};
    g.wheelPage = 0;
    g.wheelHover = -1;
    g.inited = true;
    Log("emote module: init (%d emotes, %d wheel pages)", kEmoteCount, kWheelPages);
}

void Reset(Menu& M) {
    StopActiveInternal(M, false, false);
    g.animSpeed = 1.f;
    g.loopOn = false;
    g.songMode = 0;
    g.audioLoopFlag = false;
    g.wheelPage = 0;
    g.wheelHover = -1;
    if (g.wheelRoot && IsAlive(g.wheelRoot) && g.wheelVisible) {
        SetActive(g.wheelRoot, false);
        g.wheelVisible = false;
    }
}

void Shutdown(Menu& M) {
    StopActiveInternal(M, true, false);
    DestroyWheel(M);
    for (int i = 0; i < kEmoteCount; i++) gSongCache[i].reset();
    gSongOrderN = 0;
    g.inited = false;
}

void Tick(Menu& M, float realDt) {
    if (!g.inited) return;
    float rd = realDt;
    if (rd < 0.f) rd = 0.f;
    if (rd > 0.1f) rd = 0.1f;

    if (g.activeIdx >= 0 && g.rigKind != 0 && !RigStillValid()) {
        Log("emote: rig lost while playing '%s'; stopping", kEmotes[g.activeIdx].name);
        StopActiveInternal(M, true, false);
        M.Notify("Emote stopped: avatar rig lost", 1.8f);
    }
    if (g.activeIdx >= 0) {
        g.emoteT += rd;
        if (g.emoteT >= g.duration && g.duration > 0.01f) {
            if (g.loopOn) {
                g.emoteT = std::fmod(g.emoteT, g.duration);
                if (g.audioLoopFlag != g.loopOn) {
                    SB::StopMic(false);
                    SB::StopPreview();
                    StartEmoteAudio(g.activeIdx, g.loopOn);
                    g.audioLoopFlag = g.loopOn;
                }
            } else {
                Log("emote: finished '%s'", kEmotes[g.activeIdx].name);
                StopActiveInternal(M, true, false);
            }
        }
    }
    if (g.activeIdx >= 0 && g.activeIdx < kEmoteCount) {
        const EmoteDef& d = kEmotes[g.activeIdx];
        float beat = g.emoteT * g.animSpeed * d.bps;
        BonePose p = EvalPose(d.style, beat, (d.flags & 1) != 0);
        Quaternion rootRot = Identity();
        if (g.rigRoot && IsAlive(g.rigRoot)) rootRot = GetRotation(g.rigRoot);
        else if (g.rigObj && IsAlive(g.rigObj)) {
            void* rt = CompTransform(g.rigObj);
            if (rt && IsAlive(rt)) rootRot = GetRotation(rt);
        }
        float pulse = 1.f + 0.012f * std::sin(beat * 2.f * kPi);
        ApplyBonePose(g.bones[0], p.headPos, p.headRot, rootRot, 1.f);
        ApplyBonePose(g.bones[1], p.rPos, p.rRot, rootRot, pulse);
        ApplyBonePose(g.bones[2], p.lPos, p.lRot, rootRot, pulse);
    }
    SyncWheel(M);
}

} // namespace EM

// ===========================================================================
// Mod registration (called from Menu::BuildMods)
// ===========================================================================
void Menu::BuildEmoteMods() {
    AddMod(8, "emote_wheel", "Emote Wheel (Fortnite-style)", ModType::Toggle,
           [this](bool on) { EM::OnWheelEnabled(*this, on); }, nullptr, nullptr, {}, false, nullptr,
           "Enable the Fortnite-style emote wheel: hold Y (left controller) or the desktop Y key while the menu is closed to open the world-space wheel. Aim and pull Trigger on a slot to play its emote and song; the hub stops or plays, and the arrows flip pages.");
    AddMod(8, "emote_wheel_prev", "Emote Wheel: Previous Page", ModType::Action, nullptr,
           [this]() { EM::ActionPrev(*this); }, nullptr, {}, false, nullptr,
           "Flip the emote wheel back one page (8 emotes per page, 8 pages).");
    AddMod(8, "emote_wheel_next", "Emote Wheel: Next Page", ModType::Action, nullptr,
           [this]() { EM::ActionNext(*this); }, nullptr, {}, false, nullptr,
           "Flip the emote wheel forward one page (8 emotes per page, 8 pages).");
    AddMod(8, "emote_wheel_random", "Emote Wheel: Random Emote", ModType::Action, nullptr,
           [this]() { EM::ActionRandom(*this); }, nullptr, {}, false, nullptr,
           "Pick a random emote from all 64 and play its animation and song.");
    AddMod(8, "emote_stop", "Stop Current Emote", ModType::Action, nullptr,
           [this]() { EM::ActionStop(*this); }, nullptr, {}, false, nullptr,
           "Stop the active emote, restore the avatar rig from its saved pose, and silence the emote song.");
    AddMod(8, "emote_song_mode", "Emote Song Output", ModType::Cycle, nullptr, nullptr,
           [this](int idx) { EM::SetSongMode(*this, idx); },
           {"Local + Mic", "Local Only", "Mute Songs"}, false, nullptr,
           "Choose where emote songs play: Local + Mic sends the synth song through Kord voice when available and always plays locally, Local Only plays in your headset, Mute Songs animates silently.");
    AddSlider(8, "emote_animspeed", "Emote Animation Speed", 0.5f, 2.0f, 0.1f, 1.0f,
              [this](float v) { EM::SetAnimSpeed(v); }, "x", 1,
              "Play emote choreography faster or slower without changing the song output.");
    AddMod(8, "emote_loop", "Loop Current Emote", ModType::Toggle,
           [this](bool on) { EM::SetLoop(on); }, nullptr, nullptr, {}, false, nullptr,
           "Repeat the current emote and its song at the end until stopped. Turning off finishes the current run normally.");
    for (int i = 0; i < EM::EmoteCount(); i++) {
        std::string label = std::string("Emote: ") + EM::EmoteName(i);
        std::string desc = std::string("Play the ") + EM::EmoteName(i) +
                           " emote animation with its original synthesized chiptune song, played through your voice mic + local headset by default while the emote runs.";
        AddMod(8, EM::EmoteModId(i), label.c_str(), ModType::Action, nullptr,
               [this, i]() { EM::PlayIndex(*this, i, false); }, nullptr, {}, false, nullptr, desc.c_str());
    }
}

} // namespace UM

