#include "Soundboard.hpp"
#include "UniversalMenu.hpp"

#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#define DR_WAV_IMPLEMENTATION
#include "dr_wav.h"
#define DR_MP3_IMPLEMENTATION
#include "dr_mp3.h"
#define DR_FLAC_IMPLEMENTATION
#include "dr_flac.h"

#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"

extern "C" {
#include "sam/sam_tts.h"
}

namespace UM {
namespace SB {

using namespace UR;
using namespace U;

namespace {

constexpr int kMicRate = 16000;
constexpr int kMicClipSamples = 16000;
constexpr int kMicBlockSamples = 1600;
constexpr int kMicPartCount = kMicBlockSamples / 160; // 10 pinned arrays: 160..1600
constexpr int kMaxDecodedSamples = kMicRate * 60 * 10; // 10 minutes
constexpr int kUploadPort = 8088;
constexpr size_t kMaxUploadBytes = 24u * 1024u * 1024u;
constexpr int kTtsRate = 22050;                 // SAM output rate
constexpr int kSamMaxSamples = kTtsRate * 30;   // matches the patched SAM buffer
constexpr size_t kMaxTtsChars = 200;

// ---------------------------------------------------------------------------
// Library / upload state
// ---------------------------------------------------------------------------
std::atomic<bool> gInited{false};
std::string gPackage;
std::string gUploadDir;
std::string gIp;
std::vector<std::string> gDirs;
std::vector<std::string> gFiles;      // display file names (same order as paths)
std::vector<std::string> gFilePaths;  // full paths
std::atomic<bool> gDirty{false};
int gSelected = 0;
float gGainPct = 100.f;
float gGain = 1.f;

// ---------------------------------------------------------------------------
// HTTP upload server
// ---------------------------------------------------------------------------
std::mutex gServerMutex;
int gListenFd = -1;
std::thread gServerThread;
std::atomic<bool> gServerRunning{false};

// ---------------------------------------------------------------------------
// Async decoder state (worker thread -> main thread)
// ---------------------------------------------------------------------------
struct DecodeResult {
    std::shared_ptr<std::vector<float>> pcm;
    std::string name;
    std::string error;
};

std::mutex gDecodeMutex;
std::shared_ptr<DecodeResult> gDecodeResult;
std::atomic<int> gDecodeGen{0};
std::atomic<bool> gDecodeDone{false};
bool gLoading = false;
int gPendingMode = 0; // 1 = mic, 2 = local preview
bool gPendingLoop = false;
int gPendingIndex = -1;

// ---------------------------------------------------------------------------
// Mic routing state (Kord Svyaz.RealtimeAvatarVoice)
// ---------------------------------------------------------------------------
void* gVoiceCls = nullptr;
void* gMicVoice = nullptr;
void* gMicOrigClip = nullptr;
void* gMicClip = nullptr;
GcHandle gMicClipHandle = 0;
void* gPartArrs[kMicPartCount] = {};
GcHandle gPartHandles[kMicPartCount] = {};
float* gPartData[kMicPartCount] = {};
bool gPartArraysOk = false;

std::shared_ptr<std::vector<float>> gMicPcm;
int gMicPos = 0;
bool gMicLoop = false;
bool gMicExhausted = false;
bool gMicPlaying = false;
bool gMicSwapped = false;
bool gMicWasLoopToggle = false;
int gLastR = 0;
int gWriteIdx = 0;
int gUnread = 0;
float gOrigGateDb = -50.f;
int gOrigBitrateField = 16000;

struct EncApi {
    bool tried = false;
    bool logged = false;
    MethodRef setBitrate, getBitrate, setComplexity, getComplexity;
};
EncApi gEncApi;
bool gEncTouched = false;
void* gEncObj = nullptr;
int gOrigEncBitrate = -1;
int gOrigEncComplexity = -1;

// ---------------------------------------------------------------------------
// Local preview state (reuses the menu's 2D soundboard AudioSource)
// ---------------------------------------------------------------------------
void* gPreviewClip = nullptr;
GcHandle gPreviewHandle = 0;
bool gPreviewPlaying = false;
bool gPreviewLoop = false;
std::string gPreviewName;

MethodRef gAS_get_clip;

// ---------------------------------------------------------------------------
// Robot voice (SAM text-to-speech) state + parameter presets
// ---------------------------------------------------------------------------
struct TtsVoicePreset {
    const char* id;
    const char* name;
    unsigned char speed;
    unsigned char pitch;
    unsigned char throat;
    unsigned char mouth;
};
const TtsVoicePreset kTtsVoices[] = {
    {"robot", "Robot", 72, 64, 128, 128},
    {"deep", "Deep Robot", 70, 36, 128, 120},
    {"chipmunk", "Chipmunk", 92, 96, 128, 128},
    {"alien", "Alien", 100, 64, 150, 200},
    {"announcer", "Announcer", 82, 72, 110, 105},
    {"elf", "Elf", 72, 64, 110, 160},
    {"oldlady", "Old Lady", 82, 32, 145, 145},
};
constexpr int kTtsVoiceCount = (int) (sizeof(kTtsVoices) / sizeof(kTtsVoices[0]));

std::mutex gTtsMutex;
std::string gTtsPendingText;
int gTtsPendingVoice = 0;
int gTtsPendingMode = 1;
bool gTtsHasPending = false;
std::string gTtsLastText;
int gTtsLastVoice = 0;
std::atomic<bool> gTtsStopRequested{false};
std::mutex gTtsSynthMutex;

// In-menu robot voice entry. Only touched on the Unity main thread.
std::string gTtsTypedText;
std::string gTtsTypingBackup;
int gTtsTypedVoice = 0;
bool gTtsTyping = false;

// Web GUI commands (HTTP server thread -> main thread Tick).
std::mutex gWebMutex;
bool gWebSelectPending = false;
std::string gWebSelectName;
bool gWebPlayPending = false;
std::string gWebPlayName;
int gWebPlayMode = 1;
bool gWebPlayLoop = false;
std::string gWebStatusSelected;
bool gWebStatusMic = false, gWebStatusPreview = false, gWebStatusLoading = false, gWebStatusLoop = false;

int TtsVoiceFromName(const std::string& raw) {
    std::string s;
    s.reserve(raw.size());
    for (char c : raw) s.push_back((char) std::tolower((unsigned char) c));
    if (s.empty()) return 0;
    for (int i = 0; i < kTtsVoiceCount; i++) {
        if (s == kTtsVoices[i].id) return i;
    }
    char* endp = nullptr;
    long idx = strtol(s.c_str(), &endp, 10);
    if (endp && *endp == 0 && idx >= 0 && idx < kTtsVoiceCount) return (int) idx;
    return 0;
}

std::string CleanTtsDisplay(const std::string& in) {
    std::string out;
    out.reserve(std::min<size_t>(in.size(), kMaxTtsChars));
    bool lastSpace = true;
    for (unsigned char c : in) {
        if (c == '\r' || c == '\n' || c == '\t' || c == ' ') {
            if (!lastSpace && out.size() < kMaxTtsChars) {
                out.push_back(' ');
                lastSpace = true;
            }
            continue;
        }
        if (c < 32 || c > 126) continue;
        out.push_back((char) c);
        lastSpace = false;
        if (out.size() >= kMaxTtsChars) break;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

// Converts typed text to the uppercase ASCII alphabet SAM's reciter expects.
// If keepPunct is false only letters, digits and single spaces are kept.
std::string TtsUpperAscii(const std::string& in, bool keepPunct) {
    std::string out;
    out.reserve(std::min<size_t>(in.size(), kMaxTtsChars));
    bool lastSpace = true;
    for (unsigned char c : in) {
        if (c >= 'a' && c <= 'z') c = (unsigned char) (c - 'a' + 'A');
        bool keep = (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
        if (!keep && keepPunct &&
            (c == '.' || c == ',' || c == '?' || c == '!' || c == '\'' || c == '-' || c == ':' || c == ';')) {
            keep = true;
        }
        if (!keep) {
            if (!lastSpace && out.size() < kMaxTtsChars) {
                out.push_back(' ');
                lastSpace = true;
            }
            continue;
        }
        if (out.size() >= kMaxTtsChars) break;
        out.push_back((char) c);
        lastSpace = false;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

// ---------------------------------------------------------------------------
// Small filesystem / string helpers
// ---------------------------------------------------------------------------
bool IsDir(const std::string& p) {
    struct stat st;
    return !p.empty() && stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool MkdirOne(const std::string& p) {
    if (p.empty() || p == "/") return true;
    if (mkdir(p.c_str(), 0775) == 0) return true;
    return IsDir(p);
}

bool MkdirP(const std::string& path) {
    if (path.empty()) return false;
    if (IsDir(path)) return true;
    std::string cur;
    cur.reserve(path.size());
    size_t i = 0;
    if (path[0] == '/') {
        cur = "/";
        i = 1;
    }
    while (i < path.size()) {
        while (i < path.size() && path[i] == '/') i++;
        if (i >= path.size()) break;
        size_t j = i;
        while (j < path.size() && path[j] != '/') j++;
        if (!cur.empty() && cur.back() != '/') cur += '/';
        cur.append(path, i, j - i);
        if (!MkdirOne(cur)) return false;
        i = j;
    }
    return IsDir(path);
}

std::string LowerExt(const std::string& name) {
    size_t dot = name.rfind('.');
    if (dot == std::string::npos || dot + 1 >= name.size()) return "";
    std::string e = name.substr(dot);
    for (char& c : e) c = (char) std::tolower((unsigned char) c);
    return e;
}

bool HasSupportedExt(const std::string& name) {
    std::string e = LowerExt(name);
    return e == ".wav" || e == ".mp3" || e == ".ogg" || e == ".oga" || e == ".flac";
}

std::string SanitizeFilename(const std::string& in) {
    std::string n = in;
    size_t slash = n.find_last_of("/\\");
    if (slash != std::string::npos) n = n.substr(slash + 1);
    while (!n.empty() && (n.front() == '.' || n.front() == ' ')) n.erase(n.begin());
    std::string clean;
    clean.reserve(n.size());
    for (unsigned char ch : n) {
        if (std::isalnum(ch) || ch == '.' || ch == '_' || ch == '-' || ch == '(' || ch == ')' ||
            ch == '[' || ch == ']' || ch == ' ') {
            clean.push_back((char) ch);
        } else {
            clean.push_back('_');
        }
    }
    if (clean.empty()) return "";
    size_t dot = clean.rfind('.');
    std::string ext = dot == std::string::npos ? "" : clean.substr(dot);
    if (!HasSupportedExt(clean)) return "";
    std::string base = dot == std::string::npos ? clean : clean.substr(0, dot);
    if (base.empty()) base = "sound";
    if (base.size() > 72) base.resize(72);
    return base + ext;
}

std::string JsonEscape(const std::string& s) {
    std::string o;
    o.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '"': o += "\\\""; break;
            case '\\': o += "\\\\"; break;
            case '\b': o += "\\b"; break;
            case '\f': o += "\\f"; break;
            case '\n': o += "\\n"; break;
            case '\r': o += "\\r"; break;
            case '\t': o += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    snprintf(buf, sizeof(buf), "\\u%04x", (unsigned) c);
                    o += buf;
                } else {
                    o.push_back((char) c);
                }
        }
    }
    return o;
}

std::string GetPackageName() {
    FILE* f = fopen("/proc/self/cmdline", "rb");
    if (!f) return "com.pangames.kord";
    char buf[512] = {};
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    if (n == 0) return "com.pangames.kord";
    std::string s(buf, strnlen(buf, n));
    size_t colon = s.find(':');
    if (colon != std::string::npos) s.resize(colon);
    size_t slash = s.find('/');
    if (slash != std::string::npos) s.resize(slash);
    return s.empty() ? std::string("com.pangames.kord") : s;
}

std::string GetLocalIp() {
    struct ifaddrs* ifa = nullptr;
    if (getifaddrs(&ifa) != 0 || !ifa) return "device-ip";
    std::string best;
    for (struct ifaddrs* p = ifa; p; p = p->ifa_next) {
        if (!p->ifa_addr || p->ifa_addr->sa_family != AF_INET) continue;
        if (!(p->ifa_flags & IFF_UP)) continue;
        if (p->ifa_flags & IFF_LOOPBACK) continue;
        char ip[INET_ADDRSTRLEN] = {};
        auto* sin = reinterpret_cast<struct sockaddr_in*>(p->ifa_addr);
        if (!inet_ntop(AF_INET, &sin->sin_addr, ip, sizeof(ip))) continue;
        if (strncmp(ip, "127.", 4) == 0 || strncmp(ip, "169.254.", 8) == 0) continue;
        if (p->ifa_name && (strcmp(p->ifa_name, "wlan0") == 0 || strcmp(p->ifa_name, "wlan1") == 0)) {
            best = ip;
            break;
        }
        if (best.empty()) best = ip;
    }
    freeifaddrs(ifa);
    return best.empty() ? "device-ip" : best;
}

std::vector<std::pair<std::string, std::string>> ScanDir(const std::string& dir) {
    std::vector<std::pair<std::string, std::string>> out;
    DIR* d = opendir(dir.c_str());
    if (!d) return out;
    while (struct dirent* de = readdir(d)) {
        const char* nm = de->d_name;
        if (!nm || nm[0] == '.') continue;
        std::string name(nm);
        if (!HasSupportedExt(name)) continue;
        std::string full = dir + "/" + name;
        struct stat st;
        if (stat(full.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) continue;
        out.emplace_back(name, full);
    }
    closedir(d);
    return out;
}

std::vector<std::pair<std::string, std::string>> ScanAllFiles() {
    std::vector<std::pair<std::string, std::string>> all;
    for (const auto& d : gDirs) {
        auto part = ScanDir(d);
        for (auto& e : part) {
            bool dup = false;
            for (const auto& x : all) {
                if (x.first == e.first) { dup = true; break; }
            }
            if (!dup) all.push_back(std::move(e));
        }
    }
    std::sort(all.begin(), all.end(), [](const auto& a, const auto& b) {
        std::string la = a.first, lb = b.first;
        for (char& c : la) c = (char) std::tolower((unsigned char) c);
        for (char& c : lb) c = (char) std::tolower((unsigned char) c);
        if (la != lb) return la < lb;
        return a.first < b.first;
    });
    return all;
}

const char* kUploadPage = R"SBHTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<title>ME universal Soundboard</title>
<style>
:root{--bg:#070b13;--panel:#111827cc;--panel2:#0d1422;--line:#25324a;--text:#eef4ff;--dim:#93a4bf;--accent:#37c8ff;--accent2:#a46bff;--good:#42e09b;--warn:#ffcf5c;--bad:#ff6b6b;--radius:16px}
*{box-sizing:border-box}
html,body{margin:0;padding:0;background:radial-gradient(1200px 700px at 15% -10%,#182650 0%,transparent 55%),radial-gradient(1000px 650px at 110% 5%,#33205a 0%,transparent 50%),var(--bg);color:var(--text);font-family:system-ui,-apple-system,"Segoe UI",Roboto,Arial,sans-serif;min-height:100%}
button,select,textarea{font:inherit}
button{cursor:pointer;border:1px solid var(--line);background:#18233a;color:var(--text);border-radius:10px;padding:9px 13px;font-weight:600;transition:transform .08s ease,background .15s,border-color .15s,opacity .15s}
button:hover{background:#21314f;border-color:#3b5482}
button:active{transform:scale(.97)}
button:disabled{opacity:.45;cursor:default;transform:none}
button.primary{background:linear-gradient(135deg,#1c8dff,#6f5bff);border-color:#6ea8ff}
button.primary:hover{background:linear-gradient(135deg,#2d9cff,#7e6cff)}
button.good{background:linear-gradient(135deg,#0f9f68,#1ec98a);border-color:#35e3a5;color:#04130d}
button.good:hover{background:linear-gradient(135deg,#17b378,#2bd897)}
button.danger{background:#3a1620;border-color:#7d2e40;color:#ffc9d2}
button.danger:hover{background:#512030}
button.ghost{background:transparent}
button.small{padding:6px 10px;font-size:12px;border-radius:8px}
.wrap{max-width:1180px;margin:0 auto;padding:22px 18px 54px}
header{display:flex;flex-wrap:wrap;gap:14px;align-items:center;justify-content:space-between;margin-bottom:18px}
.brand{display:flex;align-items:center;gap:13px}
.logo{width:46px;height:46px;border-radius:14px;display:grid;place-items:center;font-weight:900;font-size:18px;letter-spacing:-.5px;color:#06101e;background:linear-gradient(135deg,#52d6ff,#b07cff);box-shadow:0 8px 24px #2aa9ff44}
h1{margin:0;font-size:22px;letter-spacing:.3px}
.sub{color:var(--dim);font-size:13px;margin-top:2px}
.head-right{display:flex;flex-wrap:wrap;align-items:center;gap:9px}
.pill{display:inline-flex;align-items:center;gap:7px;border:1px solid var(--line);background:#0d1525cc;border-radius:999px;padding:7px 12px;font-size:12px;color:var(--dim);max-width:100%}
.pill b{color:var(--text);font-weight:600}
.dot{width:8px;height:8px;border-radius:50%;background:var(--dim);box-shadow:0 0 0 3px #ffffff10}
.dot.on{background:var(--good);box-shadow:0 0 12px #42e09baa}
.dot.off{background:var(--bad);box-shadow:0 0 12px #ff6b6baa}
.status-strip{display:grid;grid-template-columns:repeat(4,minmax(0,1fr));gap:10px;margin-bottom:16px}
.stat{background:var(--panel);border:1px solid var(--line);border-radius:13px;padding:11px 13px;min-width:0}
.stat .k{font-size:11px;color:var(--dim);text-transform:uppercase;letter-spacing:.09em}
.stat .v{font-size:15px;font-weight:700;margin-top:4px;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.stat .v.good{color:var(--good)} .stat .v.warn{color:var(--warn)} .stat .v.dim{color:var(--dim)}
.grid{display:grid;grid-template-columns:1.15fr .85fr;gap:16px;align-items:start}
@media(max-width:880px){.grid{grid-template-columns:1fr}.status-strip{grid-template-columns:repeat(2,minmax(0,1fr))}}
@media(max-width:480px){.status-strip{grid-template-columns:1fr}.wrap{padding:14px 12px 44px}}
.card{background:linear-gradient(180deg,#131d31dd,#0d1422dd);border:1px solid var(--line);border-radius:var(--radius);padding:16px;box-shadow:0 18px 40px #0006;margin-bottom:16px}
.card h2{margin:0 0 4px;font-size:16px;letter-spacing:.2px;display:flex;align-items:center;justify-content:space-between;gap:10px}
.card .hint{color:var(--dim);font-size:12.5px;line-height:1.45;margin:4px 0 12px}
#drop{border:2px dashed #3d5680;border-radius:13px;padding:26px 16px;text-align:center;background:#0b1322;transition:background .15s,border-color .15s;cursor:pointer}
#drop:hover,#drop.hot{border-color:var(--accent);background:#0e1c33}
#drop .big{font-weight:700;font-size:15px;margin-bottom:4px}
#drop .small{color:var(--dim);font-size:12.5px}
#file{display:none}
.progress{display:none;margin-top:12px;background:#0a1220;border:1px solid var(--line);border-radius:10px;overflow:hidden;height:26px;position:relative}
.progress.on{display:block}
.progress>i{display:block;height:100%;width:0%;background:linear-gradient(90deg,#1c8dff,#a46bff);transition:width .15s}
.progress>span{position:absolute;inset:0;display:grid;place-items:center;font-size:12px;font-weight:600;text-shadow:0 1px 3px #000}
.msg{font-size:12.5px;color:var(--dim);margin-top:9px;min-height:18px;white-space:pre-wrap}
.msg.err{color:#ff9aa8}.msg.ok{color:var(--good)}
.list{display:flex;flex-direction:column;gap:10px;margin-top:12px}
.empty{border:1px dashed var(--line);border-radius:12px;padding:22px;text-align:center;color:var(--dim);font-size:13px}
.file{background:#0d1626;border:1px solid var(--line);border-radius:13px;padding:12px;transition:border-color .15s,box-shadow .15s}
.file.selected{border-color:#4b8dff;box-shadow:0 0 0 1px #4b8dff55,0 0 22px #2b7cff22}
.file-top{display:flex;gap:10px;align-items:flex-start;justify-content:space-between}
.fname{font-weight:700;font-size:14px;word-break:break-word}
.fmeta{color:var(--dim);font-size:12px;margin-top:3px}
.tag{font-size:10.5px;font-weight:700;text-transform:uppercase;letter-spacing:.08em;padding:4px 8px;border-radius:999px;border:1px solid var(--line);color:var(--dim);white-space:nowrap}
.tag.sel{color:#06101e;background:linear-gradient(135deg,#52d6ff,#b07cff);border-color:transparent}
.acts{display:flex;flex-wrap:wrap;gap:7px;margin-top:10px}
audio{width:100%;height:34px;margin-top:9px;filter:invert(.88) hue-rotate(180deg);border-radius:8px}
.hidden-audio audio{display:none}
.tts-row{display:flex;flex-wrap:wrap;gap:9px;align-items:center;margin-top:10px}
textarea{width:100%;min-height:112px;resize:vertical;background:#0b1220;color:var(--text);border:1px solid var(--line);border-radius:12px;padding:12px;font-size:15px;line-height:1.45;outline:none}
textarea:focus{outline:none;border-color:var(--accent);box-shadow:0 0 0 3px #37c8ff22}
select{background:#0b1220;color:var(--text);border:1px solid var(--line);border-radius:10px;padding:10px 11px;font-size:14px}
.chips{display:flex;flex-wrap:wrap;gap:7px;margin-top:10px}
.chip{border:1px solid var(--line);background:#0c1525;color:var(--dim);border-radius:999px;padding:6px 11px;font-size:12px;cursor:pointer}
.chip:hover{color:var(--text);border-color:var(--accent)}
.counter{text-align:right;color:var(--dim);font-size:12px;margin-top:4px}
.tips{display:flex;flex-direction:column;gap:8px;color:var(--dim);font-size:13px;line-height:1.5}
.tips code{background:#0b1220;border:1px solid var(--line);border-radius:6px;padding:1px 6px;color:#b6dcff}
footer{color:#6e7f99;font-size:12px;text-align:center;margin-top:22px}
#toasts{position:fixed;right:14px;top:14px;z-index:99;display:flex;flex-direction:column;gap:8px;max-width:min(360px,calc(100vw - 28px))}
.toast{background:#17243bea;border:1px solid #38517a;border-left:4px solid var(--accent);border-radius:10px;padding:10px 12px;font-size:13px;box-shadow:0 12px 30px #0008;animation:tin .18s ease}
.toast.err{border-left-color:var(--bad)}.toast.ok{border-left-color:var(--good)}
@keyframes tin{from{opacity:0;transform:translateY(-6px)}to{opacity:1;transform:none}}
</style></head>
<body><div id="toasts"></div>
<div class="wrap">
<header>
  <div class="brand">
    <div class="logo">ME</div>
    <div><h1>ME universal Soundboard</h1><div class="sub">Headset soundboard and robot voice control panel</div></div>
  </div>
  <div class="head-right">
    <span class="pill"><span id="netDot" class="dot"></span><span id="netText">Connecting…</span></span>
    <span class="pill">URL <b id="urlText">—</b></span>
    <button type="button" id="copyBtn" class="small ghost">Copy URL</button>
    <button type="button" id="stopAllBtn" class="danger">Stop All</button>
  </div>
</header>

<div class="status-strip">
  <div class="stat"><div class="k">Selected in menu</div><div class="v" id="stSel">—</div></div>
  <div class="stat"><div class="k">Microphone out</div><div class="v dim" id="stMic">Idle</div></div>
  <div class="stat"><div class="k">Headset local audio</div><div class="v dim" id="stHear">Idle</div></div>
  <div class="stat"><div class="k">Activity</div><div class="v dim" id="stAct">Idle</div></div>
</div>

<div class="grid">
  <div>
    <div class="card">
      <h2>Upload custom sounds <button type="button" class="small" id="pickBtn">Choose files</button></h2>
      <div class="hint">WAV, MP3, OGG or FLAC — up to 24 MB each and 10 minutes long. Files are decoded on the headset to 16 kHz mono and appear in the menu's Custom Sound selector automatically.</div>
      <div id="drop"><div class="big">Drop audio files here</div><div class="small">or click to browse — multiple files supported</div></div>
      <input id="file" type="file" accept=".wav,.mp3,.ogg,.oga,.flac,audio/*" multiple>
      <div id="prog" class="progress"><i id="progBar"></i><span id="progTxt"></span></div>
      <div id="upMsg" class="msg"></div>
    </div>

    <div class="card">
      <h2>Sound library <span><button type="button" class="small" id="refreshBtn">Refresh</button></span></h2>
      <div class="hint">Play a custom sound through the headset microphone, hear it locally on the headset, or do both at once. "Play here" plays the file on this phone or PC for checking. "Use in menu" selects it in the Custom Sound row on the headset.</div>
      <div class="list" id="list"><div class="empty">Loading library…</div></div>
      <div id="listMsg" class="msg"></div>
    </div>
  </div>

  <div>
    <div class="card">
      <h2>Robot Voice</h2>
      <div class="hint">Type words and the headset speaks them offline with a classic robotic voice. You can also type in-headset with <b>Soundboard: Type Robot Voice</b> in the Audio tab.</div>
      <textarea id="tts" maxlength="200" placeholder="Type words for the robot to say…"></textarea>
      <div class="counter"><span id="ttsCount">0</span> / 200</div>
      <div class="chips" id="chips">
        <button type="button" class="chip" data-p="Hello!">Hello!</button>
        <button type="button" class="chip" data-p="GG">GG</button>
        <button type="button" class="chip" data-p="Nice shot!">Nice shot!</button>
        <button type="button" class="chip" data-p="Watch out!">Watch out!</button>
        <button type="button" class="chip" data-p="Follow me">Follow me</button>
        <button type="button" class="chip" data-p="I am a robot">I am a robot</button>
      </div>
      <div class="tts-row">
        <select id="voice" aria-label="Robot voice">
          <option value="robot">Robot</option><option value="deep">Deep Robot</option><option value="chipmunk">Chipmunk</option><option value="alien">Alien</option><option value="announcer">Announcer</option><option value="elf">Elf</option><option value="oldlady">Old Lady</option>
        </select>
        <button type="button" id="ttsMic" class="primary">Speak in Mic</button>
        <button type="button" id="ttsHear" class="good">Play &amp; Hear (Local)</button>
        <button type="button" id="ttsStop" class="danger">Stop Voice</button>
      </div>
      <div id="ttsMsg" class="msg"></div>
      <div class="hint" style="margin-top:12px;margin-bottom:0">Speak in Mic routes the voice through your Kord microphone stream — join a private lobby so others can hear it. Play &amp; Hear plays only on your headset. Robot voice and custom sounds are offline; only mic playback reaches other players.</div>
    </div>

    <div class="card">
      <h2>Quick guide</h2>
      <div class="tips">
        <div><b>In-headset typing:</b> Audio tab → <b>Soundboard: Type Robot Voice</b>. Point at the letters and pull Trigger. <b>DONE</b> saves; <b>CANCEL</b> restores the previous words.</div>
        <div><b>Speak typed words:</b> <b>Soundboard: Play Robot Voice (Mic)</b> sends them through your mic. <b>Soundboard: Play &amp; Hear Robot Voice</b> plays them on your headset so you can check them first.</div>
        <div><b>Custom sounds:</b> <b>Play Custom (Mic)</b>, <b>Hear Custom (Local)</b>, or <b>Play Custom &amp; Hear</b> for both at once. <b>Stop Custom</b> cancels everything.</div>
        <div><b>Private lobby only.</b> Use mods responsibly — anti-cheat and account bans are your own risk.</div>
      </div>
      <div class="hint" style="margin-top:12px;margin-bottom:0">Server URL: <code id="guideUrl">—</code> · port 8088 · <span id="fileCount">0</span> file(s) in library</div>
    </div>
  </div>
</div>
<footer>ME universal Soundboard · served offline from your headset · no internet connection required</footer>
</div>

<script>
const $ = id => document.getElementById(id);
const MAX_MB = 24;
let state = { files: [], selected: '', mic: false, preview: false, loading: false, loop: false, uploadUrl: '' };
let lastSig = '';
let polling = null;
let uploading = false;

function esc(s) {
  return String(s).replace(/[&<>"']/g, c => ({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
}
function fmtSize(n) {
  n = Number(n) || 0;
  if (n < 1024) return n + ' B';
  if (n < 1024 * 1024) return (n / 1024).toFixed(1) + ' KB';
  return (n / (1024 * 1024)).toFixed(2) + ' MB';
}
function fmtType(name) {
  const i = String(name).lastIndexOf('.');
  return i >= 0 ? String(name).slice(i + 1).toUpperCase() : 'AUDIO';
}
function toast(text, kind) {
  const t = document.createElement('div');
  t.className = 'toast' + (kind === 'err' ? ' err' : kind === 'ok' ? ' ok' : '');
  t.textContent = text;
  $('toasts').appendChild(t);
  setTimeout(() => { t.style.opacity = '0'; t.style.transform = 'translateY(-5px)'; t.style.transition = 'all .2s'; }, 2300);
  setTimeout(() => t.remove(), 2600);
}
async function readJson(r) {
  const text = await r.text();
  let j = null;
  try { j = JSON.parse(text); } catch (e) {}
  if (!j) throw new Error('Unexpected response (' + r.status + ')');
  if (!r.ok || j.ok === false) throw new Error(j.error || ('Request failed (' + r.status + ')'));
  return j;
}
async function post(url, params) {
  const r = await fetch(url, {
    method: 'POST',
    headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
    body: new URLSearchParams(params || {})
  });
  return readJson(r);
}
function setOnline(on) {
  $('netDot').className = 'dot ' + (on ? 'on' : 'off');
  $('netText').textContent = on ? 'Headset online' : 'Headset offline';
}
function updateStats(s) {
  const setVal = (id, text, cls) => {
    const el = $(id);
    el.textContent = text;
    el.className = 'v' + (cls ? ' ' + cls : '');
  };
  setVal('stSel', s.selected || 'None', s.selected ? '' : 'dim');
  const micOn = !!s.mic;
  const hearOn = !!s.preview;
  setVal('stMic', micOn ? 'Playing' : 'Idle', micOn ? 'good' : 'dim');
  setVal('stHear', hearOn ? 'Playing' : 'Idle', hearOn ? 'good' : 'dim');
  if (s.loading) setVal('stAct', 'Loading sound…', 'warn');
  else if (micOn && hearOn) setVal('stAct', 'Mic + local', 'good');
  else if (micOn) setVal('stAct', 'Mic playback', 'good');
  else if (hearOn) setVal('stAct', 'Local playback', 'good');
  else if (s.loop) setVal('stAct', 'Mic loop ON', 'warn');
  else setVal('stAct', 'Idle', 'dim');
  if (s.uploadUrl) {
    $('urlText').textContent = s.uploadUrl;
    $('guideUrl').textContent = s.uploadUrl;
  }
  $('fileCount').textContent = String((s.files || []).length);
}
function fileCardHTML(f, selected) {
  const n = f.name;
  const enc = encodeURIComponent(n);
  return '<div class="file' + (n === selected ? ' selected' : '') + '" data-name="' + esc(n) + '">' +
    '<div class="file-top"><div><div class="fname">' + esc(n) + '</div><div class="fmeta">' + esc(fmtType(n)) + ' · ' + esc(fmtSize(f.size)) + '</div></div>' +
    (n === selected ? '<span class="tag sel">Selected</span>' : '<span class="tag">' + esc(fmtType(n)) + '</span>') + '</div>' +
    '<div class="acts">' +
    '<button type="button" class="small primary" data-act="both">Play &amp; Hear</button>' +
    '<button type="button" class="small" data-act="mic">Play in Mic</button>' +
    '<button type="button" class="small" data-act="preview">Hear on headset</button>' +
    '<button type="button" class="small" data-act="select">Use in menu</button>' +
    '<button type="button" class="small" data-act="local">Play here</button>' +
    '<button type="button" class="small danger" data-act="delete">Delete</button>' +
    '</div>' +
    '<div class="audio-wrap"><audio controls preload="none" src="/file?name=' + enc + '"></audio></div>' +
    '</div>';
}
function renderFiles(s, force) {
  const files = s.files || [];
  const sig = files.map(f => f.name + ':' + f.size).join('|');
  const list = $('list');
  if (force || sig !== lastSig) {
    lastSig = sig;
    if (!files.length) {
      list.innerHTML = '<div class="empty">No sounds yet — upload WAV, MP3, OGG or FLAC files above.</div>';
      return;
    }
    list.innerHTML = files.map(f => fileCardHTML(f, s.selected)).join('');
  } else {
    list.querySelectorAll('.file').forEach(card => {
      const sel = card.getAttribute('data-name') === s.selected;
      card.classList.toggle('selected', sel);
      const tag = card.querySelector('.tag');
      if (tag) {
        if (sel) { tag.className = 'tag sel'; tag.textContent = 'Selected'; }
        else { tag.className = 'tag'; tag.textContent = fmtType(card.getAttribute('data-name')); }
      }
    });
  }
}
async function refresh(force) {
  try {
    const r = await fetch('/api/state', { cache: 'no-store' });
    const s = await readJson(r);
    setOnline(true);
    state = s;
    updateStats(s);
    renderFiles(s, !!force);
    return true;
  } catch (e) {
    setOnline(false);
    if (force) $('listMsg').textContent = 'Could not reach the headset server.';
    return false;
  }
}
async function pollSoon() {
  await refresh(false);
  setTimeout(() => refresh(false), 700);
  setTimeout(() => refresh(false), 1700);
}
function setProgress(pct, text) {
  const wrap = $('prog');
  if (pct <= 0) { wrap.classList.remove('on'); return; }
  wrap.classList.add('on');
  $('progBar').style.width = Math.max(0, Math.min(100, pct * 100)) + '%';
  $('progTxt').textContent = text || '';
}
function uploadOne(file, idx, total) {
  return new Promise(resolve => {
    const xhr = new XMLHttpRequest();
    xhr.open('POST', '/upload?name=' + encodeURIComponent(file.name));
    xhr.upload.onprogress = ev => {
      if (ev.lengthComputable) {
        const frac = ev.loaded / Math.max(1, ev.total);
        setProgress((idx + frac) / total, 'Uploading ' + (idx + 1) + '/' + total + ': ' + file.name + ' — ' + Math.round(frac * 100) + '%');
      }
    };
    xhr.onload = () => {
      let j = null;
      try { j = JSON.parse(xhr.responseText); } catch (e) {}
      if (xhr.status >= 200 && xhr.status < 300 && j && j.ok) {
        $('upMsg').textContent = 'Uploaded: ' + file.name;
        $('upMsg').className = 'msg ok';
        resolve(true);
      } else {
        const why = (j && j.error) ? j.error : ('Upload failed (' + xhr.status + ')');
        $('upMsg').textContent = 'Failed ' + file.name + ': ' + why;
        $('upMsg').className = 'msg err';
        resolve(false);
      }
    };
    xhr.onerror = () => {
      $('upMsg').textContent = 'Failed ' + file.name + ': network error';
      $('upMsg').className = 'msg err';
      resolve(false);
    };
    xhr.send(file);
  });
}
async function uploadFiles(fileList) {
  const files = Array.from(fileList || []);
  if (!files.length || uploading) return;
  uploading = true;
  $('pickBtn').disabled = true;
  $('pickBtn').textContent = 'Uploading…';
  let okCount = 0;
  for (let i = 0; i < files.length; i++) {
    const f = files[i];
    if (f.size > MAX_MB * 1024 * 1024) {
      $('upMsg').textContent = 'Skipped ' + f.name + ': over ' + MAX_MB + ' MB';
      $('upMsg').className = 'msg err';
      toast(f.name + ' is too large', 'err');
      continue;
    }
    const ok = await uploadOne(f, i, files.length);
    if (ok) { okCount++; toast('Uploaded ' + f.name, 'ok'); }
    else toast('Upload failed: ' + f.name, 'err');
  }
  setProgress(1, 'Upload complete');
  setTimeout(() => setProgress(0, ''), 1100);
  $('pickBtn').disabled = false;
  $('pickBtn').textContent = 'Choose files';
  uploading = false;
  $('file').value = '';
  if (okCount) {
    $('upMsg').textContent = 'Uploaded ' + okCount + ' file' + (okCount === 1 ? '' : 's') + '. Library updated.';
    $('upMsg').className = 'msg ok';
    await refresh(true);
  }
  pollSoon();
}
async function cmdPlay(name, mode) {
  try {
    await post('/play', { name: name, mode: mode });
    const label = mode === 'both' ? 'Playing in mic + hearing locally' : mode === 'mic' ? 'Playing in mic' : 'Hearing on headset';
    toast(label + ': ' + name, 'ok');
    pollSoon();
  } catch (e) {
    toast(e.message, 'err');
    $('listMsg').textContent = e.message;
    $('listMsg').className = 'msg err';
  }
}
async function cmdSelect(name) {
  try {
    await post('/select', { name: name });
    toast('Selected in menu: ' + name, 'ok');
    await pollSoon();
  } catch (e) { toast(e.message, 'err'); }
}
async function cmdDelete(name) {
  if (!confirm('Delete "' + name + '" from the headset soundboard folder?')) return;
  try {
    await post('/delete', { name: name });
    toast('Deleted ' + name, 'ok');
    await refresh(true);
    pollSoon();
  } catch (e) { toast(e.message, 'err'); }
}
async function stopAll() {
  try {
    await post('/tts/stop', { stop: '1' });
    toast('Stopped all headset playback', 'ok');
    pollSoon();
  } catch (e) { toast(e.message, 'err'); }
}
async function ttsSend(mode) {
  const text = $('tts').value.trim();
  const msg = $('ttsMsg');
  if (!text) {
    msg.textContent = 'Type some words for the robot first.';
    msg.className = 'msg err';
    return;
  }
  try {
    localStorage.setItem('me_tts_text', $('tts').value);
    localStorage.setItem('me_tts_voice', $('voice').value);
    await post('/tts', { text: text, voice: $('voice').value, mode: mode });
    msg.textContent = mode === 'preview' ? 'Playing robot voice on the headset…' : 'Sending robot voice to the microphone…';
    msg.className = 'msg ok';
    toast(mode === 'preview' ? 'Robot voice: hearing on headset' : 'Robot voice: queued for mic', 'ok');
    pollSoon();
  } catch (e) {
    msg.textContent = 'Robot voice failed: ' + e.message;
    msg.className = 'msg err';
    toast('Robot voice failed', 'err');
  }
}
function updateCount() {
  $('ttsCount').textContent = String($('tts').value.length);
}
function bindUi() {
  const fileInput = $('file');
  const drop = $('drop');
  $('pickBtn').onclick = e => { e.stopPropagation(); fileInput.click(); };
  drop.onclick = () => fileInput.click();
  fileInput.onchange = () => uploadFiles(fileInput.files);
  ['dragenter', 'dragover'].forEach(ev => drop.addEventListener(ev, e => { e.preventDefault(); drop.classList.add('hot'); }));
  ['dragleave', 'drop'].forEach(ev => drop.addEventListener(ev, e => { e.preventDefault(); drop.classList.remove('hot'); }));
  drop.addEventListener('drop', e => { if (e.dataTransfer && e.dataTransfer.files) uploadFiles(e.dataTransfer.files); });
  $('refreshBtn').onclick = () => refresh(true).then(ok => { if (ok) toast('Library refreshed'); });
  $('stopAllBtn').onclick = stopAll;
  $('ttsStop').onclick = stopAll;
  $('copyBtn').onclick = async () => {
    const url = state.uploadUrl || location.origin;
    try { await navigator.clipboard.writeText(url); toast('Copied ' + url, 'ok'); }
    catch (e) { toast('URL: ' + url); }
  };
  $('list').addEventListener('click', e => {
    const btn = e.target.closest('button[data-act]');
    if (!btn) return;
    const card = btn.closest('.file');
    if (!card) return;
    const name = card.getAttribute('data-name');
    const act = btn.getAttribute('data-act');
    const audio = card.querySelector('audio');
    if (act === 'local') {
      if (audio) {
        if (audio.paused) { audio.play().then(() => { btn.textContent = 'Pause here'; }).catch(() => toast('Could not play here', 'err')); }
        else { audio.pause(); btn.textContent = 'Play here'; }
      }
      return;
    }
    if (act === 'delete') { cmdDelete(name); return; }
    if (act === 'select') { cmdSelect(name); return; }
    if (act === 'preview') { cmdPlay(name, 'preview'); return; }
    if (act === 'mic') { cmdPlay(name, 'mic'); return; }
    if (act === 'both') { cmdPlay(name, 'both'); return; }
  });
  ["pause", "ended"].forEach(ev => $('list').addEventListener(ev, e => {
    if (e.target && e.target.tagName === 'AUDIO') {
      const card = e.target.closest('.file');
      const b = card && card.querySelector('button[data-act="local"]');
      if (b) b.textContent = 'Play here';
    }
  }, true));
  $('tts').addEventListener('input', updateCount);
  $('ttsMic').onclick = () => ttsSend('mic');
  $('ttsHear').onclick = () => ttsSend('preview');
  $('chips').addEventListener('click', e => {
    const chip = e.target.closest('.chip');
    if (!chip) return;
    $('tts').value = chip.getAttribute('data-p') || '';
    updateCount();
    $('tts').focus();
  });
  document.addEventListener('visibilitychange', () => { if (!document.hidden) refresh(false); });
}
function loadSaved() {
  try {
    const t = localStorage.getItem('me_tts_text');
    const v = localStorage.getItem('me_tts_voice');
    if (t) $('tts').value = t;
    if (v) {
      const opt = Array.from($('voice').options).some(o => o.value === v);
      if (opt) $('voice').value = v;
    }
  } catch (e) {}
  updateCount();
}
bindUi();
loadSaved();
refresh(true);
setInterval(() => { if (!document.hidden) refresh(false); }, 2200);
</script></body></html>
)SBHTML";

// ---------------------------------------------------------------------------
// High-quality band-limited resampler (windowed-sinc polyphase table)
// ---------------------------------------------------------------------------
void ResampleMono16k(const std::vector<float>& in, int srcRate, int dstRate, std::vector<float>& out) {
    if (in.empty() || srcRate <= 0 || dstRate <= 0) {
        out.clear();
        return;
    }
    if (srcRate == dstRate) {
        out = in;
        return;
    }
    constexpr int kHalf = 16;
    constexpr int kTaps = 2 * kHalf; // 32
    constexpr int kPhases = 64;
    const double pi = 3.14159265358979323846;
    const double cutoff = std::min(1.0, (double) dstRate / (double) srcRate);
    std::vector<float> coeffs((size_t) kPhases * kTaps, 0.f);

    for (int p = 0; p < kPhases; p++) {
        double frac = (double) p / (double) kPhases;
        double sum = 0.0;
        double tmp[kTaps];
        for (int k = 0; k < kTaps; k++) {
            double t = (double) (k - kHalf + 1) - frac;
            double x = t * cutoff;
            double sinc = (std::fabs(x) < 1e-9) ? 1.0 : std::sin(pi * x) / (pi * x);
            double u = (t + kHalf) / (2.0 * kHalf);
            double w = 0.35875 - 0.48829 * std::cos(2.0 * pi * u) +
                       0.14128 * std::cos(4.0 * pi * u) - 0.01168 * std::cos(6.0 * pi * u);
            if (std::fabs(t) >= kHalf || u < 0.0 || u > 1.0) w = 0.0;
            double c = sinc * w * cutoff;
            tmp[k] = c;
            sum += c;
        }
        if (std::fabs(sum) > 1e-12) {
            for (int k = 0; k < kTaps; k++) coeffs[(size_t) p * kTaps + k] = (float) (tmp[k] / sum);
        }
    }

    const double ratio = (double) srcRate / (double) dstRate;
    size_t outN = (size_t) std::floor((double) in.size() / ratio + 0.5);
    if (outN < 1 && !in.empty()) outN = 1;
    out.resize(outN);
    const long long inN = (long long) in.size();
    for (size_t n = 0; n < outN; n++) {
        double center = (double) n * ratio;
        long long base = (long long) std::floor(center);
        double frac = center - (double) base;
        int phase = (int) (frac * kPhases + 0.5);
        if (phase >= kPhases) {
            phase -= kPhases;
            base += 1;
        }
        const float* c = &coeffs[(size_t) phase * kTaps];
        long long start = base - kHalf + 1;
        float acc = 0.f;
        for (int k = 0; k < kTaps; k++) {
            long long idx = start + k;
            if (idx >= 0 && idx < inN) acc += in[(size_t) idx] * c[k];
        }
        out[n] = acc;
    }
}

bool DecodeFileTo16k(const std::string& path, std::vector<float>& out, std::string& err) {
    std::string ext = LowerExt(path);
    std::vector<float> mono;
    int channels = 0;
    int srcRate = 0;
    bool ok = false;

    auto appendChunk = [&](const float* interleaved, int frames, int ch) {
        if (frames <= 0 || ch <= 0) return;
        size_t old = mono.size();
        mono.resize(old + (size_t) frames);
        float inv = 1.f / (float) ch;
        for (int i = 0; i < frames; i++) {
            float s = 0.f;
            const float* p = interleaved + (size_t) i * ch;
            for (int c = 0; c < ch; c++) s += p[c];
            mono[old + (size_t) i] = s * inv;
        }
    };

    if (ext == ".wav") {
        drwav wav;
        if (!drwav_init_file(&wav, path.c_str(), nullptr)) {
            err = "Could not open WAV file";
            return false;
        }
        channels = (int) wav.channels;
        srcRate = (int) wav.sampleRate;
        if (channels <= 0 || srcRate <= 0) {
            drwav_uninit(&wav);
            err = "Invalid WAV format";
            return false;
        }
        std::vector<float> buf((size_t) 4096 * channels);
        drwav_uint64 got = 0;
        while ((got = drwav_read_pcm_frames_f32(&wav, 4096, buf.data())) > 0) {
            appendChunk(buf.data(), (int) got, channels);
            double seconds = (double) mono.size() / (double) srcRate;
            if (seconds > 610.0) break;
        }
        drwav_uninit(&wav);
        ok = !mono.empty();
        if (!ok) err = "WAV has no audio frames";
    } else if (ext == ".mp3") {
        drmp3 mp3;
        if (!drmp3_init_file(&mp3, path.c_str(), nullptr)) {
            err = "Could not open MP3 file";
            return false;
        }
        channels = (int) mp3.channels;
        srcRate = (int) mp3.sampleRate;
        if (channels <= 0 || srcRate <= 0) {
            drmp3_uninit(&mp3);
            err = "Invalid MP3 format";
            return false;
        }
        std::vector<float> buf((size_t) 4096 * channels);
        drmp3_uint64 got = 0;
        while ((got = drmp3_read_pcm_frames_f32(&mp3, 4096, buf.data())) > 0) {
            appendChunk(buf.data(), (int) got, channels);
            double seconds = (double) mono.size() / (double) srcRate;
            if (seconds > 610.0) break;
        }
        drmp3_uninit(&mp3);
        ok = !mono.empty();
        if (!ok) err = "MP3 has no audio frames";
    } else if (ext == ".flac") {
        drflac* flac = drflac_open_file(path.c_str(), nullptr);
        if (!flac) {
            err = "Could not open FLAC file";
            return false;
        }
        channels = (int) flac->channels;
        srcRate = (int) flac->sampleRate;
        if (channels <= 0 || srcRate <= 0) {
            drflac_close(flac);
            err = "Invalid FLAC format";
            return false;
        }
        std::vector<float> buf((size_t) 4096 * channels);
        drflac_uint64 got = 0;
        while ((got = drflac_read_pcm_frames_f32(flac, 4096, buf.data())) > 0) {
            appendChunk(buf.data(), (int) got, channels);
            double seconds = (double) mono.size() / (double) srcRate;
            if (seconds > 610.0) break;
        }
        drflac_close(flac);
        ok = !mono.empty();
        if (!ok) err = "FLAC has no audio frames";
    } else if (ext == ".ogg" || ext == ".oga") {
        int verr = 0;
        stb_vorbis* v = stb_vorbis_open_filename(path.c_str(), &verr, nullptr);
        if (!v) {
            err = "Could not open OGG file (err=" + std::to_string(verr) + ")";
            return false;
        }
        stb_vorbis_info info = stb_vorbis_get_info(v);
        channels = info.channels;
        srcRate = (int) info.sample_rate;
        if (channels <= 0 || srcRate <= 0) {
            stb_vorbis_close(v);
            err = "Invalid OGG format";
            return false;
        }
        std::vector<float> buf((size_t) 4096 * channels);
        for (;;) {
            int got = stb_vorbis_get_samples_float_interleaved(v, channels, buf.data(), 4096 * channels);
            if (got <= 0) break;
            appendChunk(buf.data(), got, channels);
            double seconds = (double) mono.size() / (double) srcRate;
            if (seconds > 610.0) break;
        }
        stb_vorbis_close(v);
        ok = !mono.empty();
        if (!ok) err = "OGG has no audio frames";
    } else {
        err = "Unsupported format (use WAV, MP3, OGG or FLAC)";
        return false;
    }

    if (!ok) {
        if (err.empty()) err = "Could not decode audio file";
        return false;
    }

    double duration = (double) mono.size() / (double) srcRate;
    if (duration > 600.5) {
        err = "Sound too long (max 10 minutes)";
        return false;
    }

    std::vector<float> resampled;
    if (srcRate == kMicRate) resampled = std::move(mono);
    else ResampleMono16k(mono, srcRate, kMicRate, resampled);
    if (resampled.empty()) {
        err = "Decoded audio is empty";
        return false;
    }
    if ((int) resampled.size() > kMaxDecodedSamples) resampled.resize(kMaxDecodedSamples);

    // 8 ms edge fades to avoid clicks at the start/end of a custom sound.
    int fade = std::min((int) (resampled.size() / 2), kMicRate * 8 / 1000);
    for (int i = 0; i < fade; i++) {
        float g = (float) i / (float) fade;
        resampled[(size_t) i] *= g;
        resampled[resampled.size() - 1 - (size_t) i] *= g;
    }

    out = std::move(resampled);
    Log("soundboard: decoded '%s' src=%dHz ch=%d -> %zu samples / %.2fs @16k",
        path.c_str(), srcRate, channels, out.size(), (double) out.size() / kMicRate);
    return true;
}

// ---------------------------------------------------------------------------
// Mod UI synchronisation
// ---------------------------------------------------------------------------
void SyncMods() {
    if (!g_menu) return;
    Mod* m = g_menu->FindMod("sb_custom");
    if (!m) return;
    m->values.clear();
    if (gFiles.empty()) {
        m->values.push_back("No files - use Upload Server");
    } else {
        for (const auto& f : gFiles) m->values.push_back(f);
    }
    int idx = (gSelected >= 0 && gSelected < (int) gFiles.size()) ? gSelected : 0;
    m->cycleIndex = idx;
}

// ---------------------------------------------------------------------------
// HTTP upload server implementation
// ---------------------------------------------------------------------------
std::string LowerString(std::string s) {
    for (char& c : s) c = (char) std::tolower((unsigned char) c);
    return s;
}

std::string UrlDecode(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    auto hex = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    for (size_t i = 0; i < in.size(); i++) {
        char c = in[i];
        if (c == '+') {
            out.push_back(' ');
        } else if (c == '%' && i + 2 < in.size()) {
            int a = hex(in[i + 1]), b = hex(in[i + 2]);
            if (a >= 0 && b >= 0) {
                out.push_back((char) ((a << 4) | b));
                i += 2;
            } else {
                out.push_back(c);
            }
        } else {
            out.push_back(c);
        }
    }
    return out;
}

std::string QueryParam(const std::string& target, const std::string& key) {
    size_t q = target.find('?');
    if (q == std::string::npos) return "";
    size_t i = q + 1;
    while (i < target.size()) {
        size_t amp = target.find('&', i);
        if (amp == std::string::npos) amp = target.size();
        std::string kv = target.substr(i, amp - i);
        size_t eq = kv.find('=');
        std::string k = eq == std::string::npos ? kv : kv.substr(0, eq);
        if (k == key) {
            return UrlDecode(eq == std::string::npos ? std::string() : kv.substr(eq + 1));
        }
        i = amp + 1;
    }
    return "";
}

bool SendAll(int fd, const char* data, size_t len) {
    size_t sent = 0;
    while (sent < len) {
        ssize_t n = send(fd, data + sent, len - sent, MSG_NOSIGNAL);
        if (n < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        if (n == 0) return false;
        sent += (size_t) n;
    }
    return true;
}

void SendHttpResponse(int fd, int code, const char* reason, const char* ctype, const std::string& body) {
    char hdr[512];
    int n = snprintf(hdr, sizeof(hdr),
                     "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n"
                     "Cache-Control: no-store\r\nConnection: close\r\n\r\n",
                     code, reason, ctype, body.size());
    if (n <= 0) return;
    std::string all;
    all.reserve((size_t) n + body.size());
    all.append(hdr, (size_t) n);
    all.append(body);
    SendAll(fd, all.data(), all.size());
}

const char* AudioMimeForName(const std::string& name) {
    std::string e = LowerExt(name);
    if (e == ".mp3") return "audio/mpeg";
    if (e == ".wav") return "audio/wav";
    if (e == ".ogg" || e == ".oga") return "audio/ogg";
    if (e == ".flac") return "audio/flac";
    return "application/octet-stream";
}

std::string FindUploadPath(const std::string& rawName) {
    std::string name = SanitizeFilename(rawName);
    if (name.empty()) return "";
    for (const auto& d : gDirs) {
        std::string p = d + "/" + name;
        struct stat st;
        if (stat(p.c_str(), &st) == 0 && S_ISREG(st.st_mode)) return p;
    }
    return "";
}

void SendHttpAudioFile(int fd, const std::string& path, const std::string& name, bool headOnly = false) {
    struct stat st{};
    if (stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) {
        SendHttpResponse(fd, 404, "Not Found", "application/json; charset=utf-8",
                         "{\"ok\":false,\"error\":\"File not found\"}");
        return;
    }
    size_t size = (size_t) st.st_size;
    char hdr[512];
    int n = snprintf(hdr, sizeof(hdr),
                     "HTTP/1.1 200 OK\r\nContent-Type: %s\r\nContent-Length: %zu\r\n"
                     "Accept-Ranges: none\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n",
                     AudioMimeForName(name), size);
    if (n <= 0) return;
    if (!SendAll(fd, hdr, (size_t) n) || headOnly) return;
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return;
    char buf[65536];
    size_t left = size;
    while (left > 0) {
        size_t want = left < sizeof(buf) ? left : sizeof(buf);
        size_t got = fread(buf, 1, want, f);
        if (got == 0) break;
        if (!SendAll(fd, buf, got)) break;
        left -= got;
    }
    fclose(f);
}

std::string ParamFromRequest(const std::string& target, const char* body, size_t bodyLen, const char* key) {
    std::string v = QueryParam(target, key);
    if (v.empty() && body && bodyLen > 0 && bodyLen <= 65536) {
        std::string bs(body, bodyLen);
        v = QueryParam("?" + bs, key);
    }
    return v;
}

void HandleUploadClient(int cfd) {
    struct timeval tv{};
    tv.tv_sec = 30;
    tv.tv_usec = 0;
    setsockopt(cfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(cfd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    std::string req;
    req.reserve(8192);
    size_t hdrEnd = std::string::npos;
    char buf[16384];
    while (req.size() < 64 * 1024) {
        ssize_t n = recv(cfd, buf, sizeof(buf), 0);
        if (n <= 0) break;
        req.append(buf, (size_t) n);
        hdrEnd = req.find("\r\n\r\n");
        if (hdrEnd != std::string::npos) break;
    }
    if (hdrEnd == std::string::npos) {
        SendHttpResponse(cfd, 400, "Bad Request", "application/json; charset=utf-8",
                         "{\"ok\":false,\"error\":\"Malformed HTTP request\"}");
        return;
    }
    size_t lineEnd = req.find("\r\n");
    std::string first = lineEnd == std::string::npos ? req.substr(0, hdrEnd) : req.substr(0, lineEnd);
    size_t sp1 = first.find(' ');
    size_t sp2 = sp1 == std::string::npos ? std::string::npos : first.find(' ', sp1 + 1);
    if (sp1 == std::string::npos || sp2 == std::string::npos) {
        SendHttpResponse(cfd, 400, "Bad Request", "application/json; charset=utf-8",
                         "{\"ok\":false,\"error\":\"Malformed request line\"}");
        return;
    }
    std::string method = first.substr(0, sp1);
    std::string target = first.substr(sp1 + 1, sp2 - sp1 - 1);
    size_t pathEnd = target.find('?');
    std::string path = pathEnd == std::string::npos ? target : target.substr(0, pathEnd);

    size_t contentLength = 0;
    bool hasLength = false;
    bool expectContinue = false;
    size_t pos = lineEnd == std::string::npos ? hdrEnd : lineEnd + 2;
    while (pos < hdrEnd) {
        size_t eol = req.find("\r\n", pos);
        if (eol == std::string::npos || eol > hdrEnd) eol = hdrEnd;
        std::string line = req.substr(pos, eol - pos);
        size_t colon = line.find(':');
        if (colon != std::string::npos) {
            std::string k = LowerString(line.substr(0, colon));
            std::string v = line.substr(colon + 1);
            while (!v.empty() && (v.front() == ' ' || v.front() == '\t')) v.erase(v.begin());
            while (!v.empty() && (v.back() == ' ' || v.back() == '\t' || v.back() == '\r')) v.pop_back();
            if (k == "content-length") {
                char* endp = nullptr;
                unsigned long long vv = strtoull(v.c_str(), &endp, 10);
                if (endp && endp != v.c_str()) {
                    contentLength = (size_t) vv;
                    hasLength = true;
                }
            } else if (k == "expect" && LowerString(v).find("100-continue") != std::string::npos) {
                expectContinue = true;
            }
        }
        pos = eol + 2;
    }

    if (method == "POST") {
        if (!hasLength) {
            SendHttpResponse(cfd, 411, "Length Required", "application/json; charset=utf-8",
                             "{\"ok\":false,\"error\":\"Content-Length required\"}");
            return;
        }
        if (contentLength > kMaxUploadBytes) {
            SendHttpResponse(cfd, 413, "Payload Too Large", "application/json; charset=utf-8",
                             "{\"ok\":false,\"error\":\"File too large (max 24 MB)\"}");
            return;
        }
        if (expectContinue) {
            const char* cont = "HTTP/1.1 100 Continue\r\n\r\n";
            SendAll(cfd, cont, strlen(cont));
        }
        size_t bodyStart = hdrEnd + 4;
        size_t need = bodyStart + contentLength;
        while (req.size() < need) {
            ssize_t n = recv(cfd, buf, sizeof(buf), 0);
            if (n <= 0) break;
            req.append(buf, (size_t) n);
            if (req.size() > need + 1024 * 1024) break;
        }
        if (req.size() < need) {
            SendHttpResponse(cfd, 400, "Bad Request", "application/json; charset=utf-8",
                             "{\"ok\":false,\"error\":\"Incomplete upload body\"}");
            return;
        }
        const char* body = req.data() + bodyStart;
        if (path == "/tts" || path == "/tts/stop" || path == "/stop") {
            if (path == "/tts/stop" || path == "/stop") {
                gTtsStopRequested.store(true);
                SendHttpResponse(cfd, 200, "OK", "application/json; charset=utf-8",
                                 "{\"ok\":true,\"stopped\":true}");
                return;
            }
            std::string bodyStr(body, contentLength);
            std::string text = QueryParam("?" + bodyStr, "text");
            if (text.empty()) text = QueryParam(target, "text");
            std::string modeStr = QueryParam("?" + bodyStr, "mode");
            if (modeStr.empty()) modeStr = QueryParam(target, "mode");
            std::string voiceStr = QueryParam("?" + bodyStr, "voice");
            if (voiceStr.empty()) voiceStr = QueryParam(target, "voice");
            std::string clean = CleanTtsDisplay(text);
            if (clean.empty()) {
                SendHttpResponse(cfd, 400, "Bad Request", "application/json; charset=utf-8",
                                 "{\"ok\":false,\"error\":\"Missing text\"}");
                return;
            }
            int mode = (LowerString(modeStr) == "preview" || modeStr == "2") ? 2 : 1;
            int voiceIdx = TtsVoiceFromName(voiceStr);
            if (!QueueTts(clean, voiceIdx, mode)) {
                SendHttpResponse(cfd, 400, "Bad Request", "application/json; charset=utf-8",
                                 "{\"ok\":false,\"error\":\"Could not queue text\"}");
                return;
            }
            SendHttpResponse(cfd, 200, "OK", "application/json; charset=utf-8",
                             std::string("{\"ok\":true,\"queued\":true,\"mode\":\"") +
                                 (mode == 2 ? "preview" : "mic") + "\",\"voice\":\"" +
                                 kTtsVoices[voiceIdx].id + "\",\"chars\":" +
                                 std::to_string(clean.size()) + "}");
            return;
        }
        if (path == "/select") {
            std::string rawName = ParamFromRequest(target, body, contentLength, "name");
            std::string name = SanitizeFilename(rawName);
            if (name.empty() || FindUploadPath(name).empty()) {
                SendHttpResponse(cfd, 404, "Not Found", "application/json; charset=utf-8",
                                 "{\"ok\":false,\"error\":\"File not found\"}");
                return;
            }
            {
                std::lock_guard<std::mutex> lk(gWebMutex);
                gWebSelectName = name;
                gWebSelectPending = true;
            }
            SendHttpResponse(cfd, 200, "OK", "application/json; charset=utf-8",
                             std::string("{\"ok\":true,\"queued\":true,\"name\":\"") + JsonEscape(name) + "\"}");
            return;
        }
        if (path == "/play") {
            std::string rawName = ParamFromRequest(target, body, contentLength, "name");
            std::string name = SanitizeFilename(rawName);
            if (name.empty() || FindUploadPath(name).empty()) {
                SendHttpResponse(cfd, 404, "Not Found", "application/json; charset=utf-8",
                                 "{\"ok\":false,\"error\":\"File not found\"}");
                return;
            }
            std::string modeStr = LowerString(ParamFromRequest(target, body, contentLength, "mode"));
            int mode = 1;
            if (modeStr == "preview" || modeStr == "local" || modeStr == "hear" || modeStr == "2") mode = 2;
            else if (modeStr == "both" || modeStr == "hear_mic" || modeStr == "3") mode = 3;
            std::string loopStr = LowerString(ParamFromRequest(target, body, contentLength, "loop"));
            bool loop = loopStr == "1" || loopStr == "true" || loopStr == "on";
            {
                std::lock_guard<std::mutex> lk(gWebMutex);
                gWebPlayName = name;
                gWebPlayMode = mode;
                gWebPlayLoop = loop;
                gWebPlayPending = true;
            }
            SendHttpResponse(cfd, 200, "OK", "application/json; charset=utf-8",
                             std::string("{\"ok\":true,\"queued\":true,\"name\":\"") + JsonEscape(name) +
                                 "\",\"mode\":\"" + (mode == 3 ? "both" : (mode == 2 ? "preview" : "mic")) +
                                 "\",\"loop\":" + (loop ? "true" : "false") + "}");
            return;
        }
        if (path == "/delete") {
            std::string rawName = ParamFromRequest(target, body, contentLength, "name");
            std::string name = SanitizeFilename(rawName);
            if (name.empty()) {
                SendHttpResponse(cfd, 400, "Bad Request", "application/json; charset=utf-8",
                                 "{\"ok\":false,\"error\":\"Missing name\"}");
                return;
            }
            bool removed = false;
            for (const auto& d : gDirs) {
                std::string p = d + "/" + name;
                struct stat st{};
                if (stat(p.c_str(), &st) == 0 && S_ISREG(st.st_mode) && unlink(p.c_str()) == 0) removed = true;
            }
            if (!removed) {
                SendHttpResponse(cfd, 404, "Not Found", "application/json; charset=utf-8",
                                 "{\"ok\":false,\"error\":\"File not found\"}");
                return;
            }
            gDirty.store(true);
            Log("soundboard: web delete '%s'", name.c_str());
            SendHttpResponse(cfd, 200, "OK", "application/json; charset=utf-8",
                             std::string("{\"ok\":true,\"deleted\":\"") + JsonEscape(name) + "\"}");
            return;
        }
        if (path == "/upload") {
            std::string rawName = QueryParam(target, "name");
            std::string name = SanitizeFilename(rawName);
            auto fail = [&](int status, const char* reason, const std::string& why) {
                SendHttpResponse(cfd, status, reason, "application/json; charset=utf-8",
                                 std::string("{\"ok\":false,\"error\":\"") + JsonEscape(why) + "\"}");
            };
            if (name.empty()) {
                fail(400, "Bad Request", "Missing or unsupported filename (use .wav .mp3 .ogg .flac)");
                return;
            }
            if (contentLength == 0) {
                fail(400, "Bad Request", "Empty upload");
                return;
            }
            MkdirP(gUploadDir);
            std::string finalPath = gUploadDir + "/" + name;
            std::string tmpPath = finalPath + ".uploading";
            FILE* f = fopen(tmpPath.c_str(), "wb");
            if (!f) {
                fail(500, "Internal Server Error", "Could not create file in soundboard folder");
                return;
            }
            size_t written = fwrite(body, 1, contentLength, f);
            int closeErr = fclose(f);
            if (written != contentLength || closeErr != 0) {
                unlink(tmpPath.c_str());
                fail(500, "Internal Server Error", "Could not write uploaded file");
                return;
            }
            if (rename(tmpPath.c_str(), finalPath.c_str()) != 0) {
                unlink(tmpPath.c_str());
                fail(500, "Internal Server Error", "Could not finalize uploaded file");
                return;
            }
            gDirty.store(true);
            Log("soundboard: upload saved '%s' (%zu bytes)", name.c_str(), contentLength);
            SendHttpResponse(cfd, 200, "OK", "application/json; charset=utf-8",
                             std::string("{\"ok\":true,\"name\":\"") + JsonEscape(name) + "\"}");
            return;
        }
        SendHttpResponse(cfd, 404, "Not Found", "application/json; charset=utf-8",
                         "{\"ok\":false,\"error\":\"Not found\"}");
        return;
    }

    if (method == "GET" || method == "HEAD") {
        if (path == "/" || path == "/index.html") {
            SendHttpResponse(cfd, 200, "OK", "text/html; charset=utf-8", kUploadPage);
            return;
        }
        if (path == "/health") {
            SendHttpResponse(cfd, 200, "OK", "text/plain; charset=utf-8", "ok");
            return;
        }
        if (path == "/list") {
            auto files = ScanAllFiles();
            std::string js = "[";
            for (size_t i = 0; i < files.size(); i++) {
                if (i) js += ",";
                js += "\"";
                js += JsonEscape(files[i].first);
                js += "\"";
            }
            js += "]";
            SendHttpResponse(cfd, 200, "OK", "application/json; charset=utf-8", js);
            return;
        }
        if (path == "/api/state") {
            auto files = ScanAllFiles();
            std::string js = "{\"ok\":true,\"files\":[";
            for (size_t i = 0; i < files.size(); i++) {
                struct stat st{};
                long long sz = 0;
                if (stat(files[i].second.c_str(), &st) == 0) sz = (long long) st.st_size;
                if (i) js += ",";
                js += "{\"name\":\"" + JsonEscape(files[i].first) + "\",\"size\":" + std::to_string(sz) + "}";
            }
            std::string sel;
            bool mic = false, prev = false, load = false, loop = false;
            {
                std::lock_guard<std::mutex> lk(gWebMutex);
                sel = gWebStatusSelected;
                mic = gWebStatusMic;
                prev = gWebStatusPreview;
                load = gWebStatusLoading;
                loop = gWebStatusLoop;
            }
            js += "],\"selected\":\"" + JsonEscape(sel) + "\",\"mic\":" + (mic ? "true" : "false") +
                  ",\"preview\":" + (prev ? "true" : "false") +
                  ",\"loading\":" + (load ? "true" : "false") +
                  ",\"loop\":" + (loop ? "true" : "false") +
                  ",\"uploadUrl\":\"" + JsonEscape(UploadUrl()) + "\",\"maxUploadBytes\":" +
                  std::to_string(kMaxUploadBytes) + ",\"maxTtsChars\":" + std::to_string(kMaxTtsChars) +
                  ",\"voices\":[";
            for (int i = 0; i < kTtsVoiceCount; i++) {
                if (i) js += ",";
                js += "{\"id\":\"" + std::string(kTtsVoices[i].id) + "\",\"name\":\"" +
                      std::string(kTtsVoices[i].name) + "\"}";
            }
            js += "]}";
            SendHttpResponse(cfd, 200, "OK", "application/json; charset=utf-8", js);
            return;
        }
        if (path == "/file" || path == "/download") {
            std::string rawName = QueryParam(target, "name");
            std::string name = SanitizeFilename(rawName);
            std::string full = FindUploadPath(name);
            if (name.empty() || full.empty()) {
                SendHttpResponse(cfd, 404, "Not Found", "application/json; charset=utf-8",
                                 "{\"ok\":false,\"error\":\"File not found\"}");
                return;
            }
            SendHttpAudioFile(cfd, full, name, method == "HEAD");
            return;
        }
        if (path == "/tts" || path == "/tts/stop" || path == "/stop") {
            if (path == "/tts/stop" || path == "/stop") {
                gTtsStopRequested.store(true);
                SendHttpResponse(cfd, 200, "OK", "application/json; charset=utf-8",
                                 "{\"ok\":true,\"stopped\":true}");
                return;
            }
            std::string clean = CleanTtsDisplay(QueryParam(target, "text"));
            if (clean.empty()) {
                SendHttpResponse(cfd, 400, "Bad Request", "application/json; charset=utf-8",
                                 "{\"ok\":false,\"error\":\"Missing text\"}");
                return;
            }
            std::string modeStr = LowerString(QueryParam(target, "mode"));
            int mode = (modeStr == "preview" || modeStr == "2") ? 2 : 1;
            int voiceIdx = TtsVoiceFromName(QueryParam(target, "voice"));
            QueueTts(clean, voiceIdx, mode);
            SendHttpResponse(cfd, 200, "OK", "application/json; charset=utf-8",
                             std::string("{\"ok\":true,\"queued\":true,\"mode\":\"") +
                                 (mode == 2 ? "preview" : "mic") + "\",\"voice\":\"" +
                                 kTtsVoices[voiceIdx].id + "\",\"chars\":" +
                                 std::to_string(clean.size()) + "}");
            return;
        }
        SendHttpResponse(cfd, 404, "Not Found", "text/plain; charset=utf-8", "Not found");
        return;
    }

    SendHttpResponse(cfd, 405, "Method Not Allowed", "application/json; charset=utf-8",
                     "{\"ok\":false,\"error\":\"Method not allowed\"}");
}

bool StartServerLocked() {
    if (gServerRunning.load() && gListenFd >= 0) return true;
    if (!gInited.load()) Init();
    if (gUploadDir.empty()) {
        Log("soundboard: upload server failed (no upload dir)");
        return false;
    }
    MkdirP(gUploadDir);

    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        Log("soundboard: upload server socket() failed errno=%d", errno);
        return false;
    }
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    struct sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons((uint16_t) kUploadPort);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(fd, reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr)) != 0) {
        Log("soundboard: upload server bind failed on port %d errno=%d", kUploadPort, errno);
        close(fd);
        return false;
    }
    if (listen(fd, 8) != 0) {
        Log("soundboard: upload server listen failed errno=%d", errno);
        close(fd);
        return false;
    }
    gListenFd = fd;
    gServerRunning.store(true);
    gServerThread = std::thread([]() {
        int one = 1;
        while (gServerRunning.load()) {
            fd_set rfds;
            FD_ZERO(&rfds);
            int lfd = gListenFd;
            if (lfd < 0) break;
            FD_SET(lfd, &rfds);
            struct timeval tv{};
            tv.tv_sec = 0;
            tv.tv_usec = 200000;
            int r = select(lfd + 1, &rfds, nullptr, nullptr, &tv);
            if (r < 0) {
                if (errno == EINTR) continue;
                break;
            }
            if (r == 0) continue;
            if (!FD_ISSET(lfd, &rfds)) continue;
            struct sockaddr_in caddr{};
            socklen_t clen = sizeof(caddr);
            int cfd = accept(lfd, reinterpret_cast<struct sockaddr*>(&caddr), &clen);
            if (cfd < 0) {
                if (errno == EINTR) continue;
                if (!gServerRunning.load()) break;
                continue;
            }
            setsockopt(cfd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
            HandleUploadClient(cfd);
            close(cfd);
        }
        int lfd = gListenFd;
        gListenFd = -1;
        if (lfd >= 0) close(lfd);
        gServerRunning.store(false);
    });
    Log("soundboard: upload server listening %s (%s)", UploadUrl().c_str(), gUploadDir.c_str());
    return true;
}

void StopServerLocked() {
    gServerRunning.store(false);
    if (gServerThread.joinable()) {
        if (gServerThread.get_id() == std::this_thread::get_id()) {
            gServerThread.detach();
        } else {
            gServerThread.join();
        }
    }
    if (gListenFd >= 0) {
        shutdown(gListenFd, SHUT_RDWR);
        close(gListenFd);
        gListenFd = -1;
    }
    gServerRunning.store(false);
}

// ---------------------------------------------------------------------------
// Managed AudioClip helpers
// ---------------------------------------------------------------------------
void EnsureAudioExtra() {
    static bool tried = false;
    if (tried) return;
    tried = true;
    if (U::cAudioSource) gAS_get_clip = UR::FindMethod(U::cAudioSource, "get_clip", {}, false);
}

bool EnsurePartArrays() {
    if (gPartArraysOk) return true;
    bool ok = true;
    for (int i = 0; i < kMicPartCount; i++) {
        int sz = (i + 1) * 160;
        if (!gPartArrs[i]) {
            std::vector<float> zeros((size_t) sz, 0.f);
            void* arr = NewFloatArray(zeros);
            if (!arr) {
                ok = false;
                continue;
            }
            GcHandle h = api.gchandle_new ? api.gchandle_new(arr, true) : 0;
            gPartArrs[i] = arr;
            gPartHandles[i] = h;
            gPartData[i] = reinterpret_cast<float*>(reinterpret_cast<char*>(arr) + 0x20);
        }
    }
    gPartArraysOk = ok;
    if (!ok) Log("soundboard: failed to allocate pinned float[] block arrays");
    return ok;
}

bool EnsureMicClip() {
    if (gMicClip && IsAlive(gMicClip)) return true;
    if (gMicClipHandle) {
        SafeGcHandleFree(gMicClipHandle);
        gMicClipHandle = 0;
    }
    gMicClip = nullptr;
    if (!U::cAudioClip || !U::AC_Create.valid() || !U::AC_SetData.valid()) {
        Log("soundboard: AudioClip.Create/SetData unavailable");
        return false;
    }
    void* clip = CallS<void*>(U::AC_Create, NewStringRaw("IIUni_SbMicClip"), kMicClipSamples, 1, kMicRate, false);
    if (!clip) {
        Log("soundboard: AudioClip.Create for mic stream failed");
        return false;
    }
    if (api.gchandle_new) gMicClipHandle = api.gchandle_new(clip, true);
    gMicClip = clip;
    Log("soundboard: mic stream clip created %p handle=%u", clip, gMicClipHandle);
    return true;
}

bool EnsureMicResources() {
    return EnsurePartArrays() && EnsureMicClip();
}

void EnsureEncApi() {
    if (gEncApi.tried) return;
    gEncApi.tried = true;
    void* cls = FindClass("Concentus.Structs", "OpusEncoder");
    if (!cls) cls = FindClassAnywhere("OpusEncoder");
    if (!cls) {
        Log("soundboard: OpusEncoder class not found; using game default 16 kbps");
        return;
    }
    gEncApi.setBitrate = UR::FindMethod(cls, "set_Bitrate", {TS::Int()}, false);
    gEncApi.getBitrate = UR::FindMethod(cls, "get_Bitrate", {}, false);
    gEncApi.setComplexity = UR::FindMethod(cls, "set_Complexity", {TS::Int()}, false);
    gEncApi.getComplexity = UR::FindMethod(cls, "get_Complexity", {}, false);
    gEncApi.logged = true;
    Log("soundboard: OpusEncoder cls=%p setBitrate=%d getBitrate=%d setComplexity=%d getComplexity=%d",
        cls, gEncApi.setBitrate.valid() ? 1 : 0, gEncApi.getBitrate.valid() ? 1 : 0,
        gEncApi.setComplexity.valid() ? 1 : 0, gEncApi.getComplexity.valid() ? 1 : 0);
}

void ApplyHighQualityEncoder(void* voice) {
    if (!voice) return;
    EnsureEncApi();
    gEncObj = *reinterpret_cast<void**>(reinterpret_cast<char*>(voice) + 0x98);
    gEncTouched = false;
    gOrigEncBitrate = -1;
    gOrigEncComplexity = -1;
    if (!gEncObj) return;
    if (gEncApi.getBitrate.valid()) gOrigEncBitrate = CallI<int>(gEncApi.getBitrate, gEncObj);
    if (gEncApi.getComplexity.valid()) gOrigEncComplexity = CallI<int>(gEncApi.getComplexity, gEncObj);
    if (gEncApi.setBitrate.valid()) {
        CallI<void>(gEncApi.setBitrate, gEncObj, 64000);
        gEncTouched = true;
    }
    if (gEncApi.setComplexity.valid()) {
        CallI<void>(gEncApi.setComplexity, gEncObj, 10);
        gEncTouched = true;
    }
    Log("soundboard: Opus quality applied bitrate=%d->64000 complexity=%d->10 (touched=%d)",
        gOrigEncBitrate, gOrigEncComplexity, gEncTouched ? 1 : 0);
}

void RestoreEncoder(void* voice) {
    if (!gEncTouched || !gEncObj) {
        gEncTouched = false;
        gEncObj = nullptr;
        return;
    }
    int bitrate = gOrigEncBitrate > 0 ? gOrigEncBitrate : gOrigBitrateField;
    int complexity = gOrigEncComplexity > 0 ? gOrigEncComplexity : 9;
    if (gEncApi.setBitrate.valid()) CallI<void>(gEncApi.setBitrate, gEncObj, bitrate);
    if (gEncApi.setComplexity.valid()) CallI<void>(gEncApi.setComplexity, gEncObj, complexity);
    Log("soundboard: Opus quality restored bitrate=%d complexity=%d", bitrate, complexity);
    gEncTouched = false;
    gEncObj = nullptr;
}

bool WriteClipPart(int offset, int len, const float* src) {
    if (!gMicClip || !src || len <= 0 || (len % 160) != 0) return false;
    int idx = len / 160 - 1;
    if (idx < 0 || idx >= kMicPartCount || !gPartArrs[idx] || !gPartData[idx]) return false;
    memcpy(gPartData[idx], src, (size_t) len * sizeof(float));
    if (!U::AC_SetData.valid()) return false;
    bool ok = CallI<bool>(U::AC_SetData, gMicClip, gPartArrs[idx], offset);
    if (!ok) Log("soundboard: AC_SetData failed off=%d len=%d clipLen=%d", offset, len, kMicClipSamples);
    return ok;
}

// ---------------------------------------------------------------------------
// Mic playback implementation
// ---------------------------------------------------------------------------
void* FindLocalVoice() {
    if (!g_menu || !g_menu->isKord) return nullptr;
    void* avatar = g_menu->KordLocalAvatar();
    if (!avatar || !IsAlive(avatar)) return nullptr;
    void* go = CompGameObject(avatar);
    if (!go || !IsAlive(go)) return nullptr;
    if (!gVoiceCls) gVoiceCls = FindClass("Svyaz", "RealtimeAvatarVoice");
    if (!gVoiceCls) gVoiceCls = FindClassAnywhere("RealtimeAvatarVoice");
    if (!gVoiceCls) return nullptr;
    auto comps = GetComponentsInChildren(go, gVoiceCls);
    for (void* c : comps) {
        if (c && IsAlive(c)) return c;
    }
    return nullptr;
}

bool MicrophoneActive() {
    static void* micCls = nullptr;
    static MethodRef getPos;
    static bool tried = false;
    if (!tried) {
        tried = true;
        micCls = FindClass("UnityEngine", "Microphone");
        if (micCls) getPos = UR::FindMethod(micCls, "GetPosition", {TS::String()}, false);
    }
    if (!getPos.valid()) return true; // cannot verify; allow attempt
    int p = CallS<int>(getPos, (void*) nullptr);
    return p >= 0;
}

bool WriteMicBlock() {
    if (!gMicClip || !gMicPcm || gMicPcm->empty()) return false;
    const auto& pcm = *gMicPcm;
    const int len = (int) pcm.size();
    alignas(16) float block[kMicBlockSamples];
    for (int i = 0; i < kMicBlockSamples; i++) {
        float s = 0.f;
        if (gMicPos < len) {
            s = pcm[(size_t) gMicPos++];
        } else if (gMicLoop && len > 0) {
            gMicPos = 0;
            s = pcm[(size_t) gMicPos++];
        } else {
            s = 0.f;
            gMicExhausted = true;
        }
        if (gMicLoop && gMicPos >= len) gMicPos = 0;
        if (!gMicLoop && gMicPos >= len) gMicExhausted = true;
        s *= gGain;
        if (s > 1.f) s = 1.f;
        else if (s < -1.f) s = -1.f;
        block[i] = s;
    }
    int off = gWriteIdx;
    if (off < 0 || off >= kMicClipSamples) off = 0;
    if (off + kMicBlockSamples <= kMicClipSamples) {
        if (!WriteClipPart(off, kMicBlockSamples, block)) return false;
    } else {
        int tail = kMicClipSamples - off;
        if (!WriteClipPart(off, tail, block)) return false;
        if (!WriteClipPart(0, kMicBlockSamples - tail, block + tail)) return false;
    }
    gWriteIdx = (gWriteIdx + kMicBlockSamples) % kMicClipSamples;
    gUnread += kMicBlockSamples;
    return true;
}

void DisableLoopToggle() {
    if (!g_menu) return;
    if (Mod* m = g_menu->FindMod("sb_custom_loop")) m->enabled = false;
}

bool StartMicWithPcm(std::shared_ptr<std::vector<float>> pcm, const std::string& name, bool loop) {
    if (!pcm || pcm->empty()) return false;
    if (gMicPlaying || gMicSwapped) StopMic(false);
    void* voice = FindLocalVoice();
    if (!voice) {
        Log("soundboard: local Svyaz.RealtimeAvatarVoice not found (join a lobby)");
        if (g_menu) g_menu->Notify("Soundboard mic: join a lobby / local voice not found", 2.6f);
        return false;
    }
    if (!MicrophoneActive()) {
        Log("soundboard: Microphone.GetPosition() < 0; refusing mic swap");
        if (g_menu) g_menu->Notify("Soundboard mic: microphone is not active in this lobby", 2.6f);
        return false;
    }
    if (!EnsureMicResources()) {
        if (g_menu) g_menu->Notify("Soundboard mic: AudioClip allocation failed", 2.4f);
        return false;
    }

    char* v = reinterpret_cast<char*>(voice);
    gMicVoice = voice;
    gMicOrigClip = *reinterpret_cast<void**>(v + 0x58);
    gOrigGateDb = *reinterpret_cast<float*>(v + 0x34);
    gOrigBitrateField = *reinterpret_cast<int*>(v + 0x38);
    if (gOrigBitrateField <= 0) gOrigBitrateField = 16000;

    gMicPcm = std::move(pcm);
    gMicPos = 0;
    gMicLoop = loop;
    gMicWasLoopToggle = loop;
    gMicExhausted = false;
    gUnread = 0;

    int R = *reinterpret_cast<int*>(v + 0x60);
    if (R < 0 || R >= kMicClipSamples) R = 0;
    R = (R / 160) * 160;
    gLastR = R;
    gWriteIdx = R;

    // Prefill the ring before swapping the clip pointer.
    for (int i = 0; i < 10 && gUnread <= kMicClipSamples - kMicBlockSamples && !gMicExhausted; i++) {
        if (!WriteMicBlock()) break;
    }
    if (gUnread <= 0) {
        Log("soundboard: mic prefill failed");
        gMicPcm.reset();
        gMicVoice = nullptr;
        return false;
    }

    // Swap the clip and lower the gate so quiet passages are not dropped.
    *reinterpret_cast<void**>(v + 0x58) = gMicClip;
    *reinterpret_cast<float*>(v + 0x34) = -100.f;
    *reinterpret_cast<int*>(v + 0x38) = 64000;
    ApplyHighQualityEncoder(voice);

    // Flush any partial microphone frame so a mic blip does not precede the sound.
    *reinterpret_cast<int*>(v + 0x88) = 0;   // bxs frame index
    *reinterpret_cast<float*>(v + 0x8c) = 0.f; // bxt resampler accumulator
    *reinterpret_cast<float*>(v + 0x90) = 0.f; // bxu sample accumulator
    *reinterpret_cast<int*>(v + 0x68) = 0;   // bxn sample count
    *reinterpret_cast<int*>(v + 0x6c) = 0;   // bxo queued packet count

    gMicSwapped = true;
    gMicPlaying = true;
    Log("soundboard: mic playback start voice=%p clip=%p origClip=%p R=%d unread=%d samples=%zu loop=%d gate=%.1f->-100 bitrate=%d->64000",
        voice, gMicClip, gMicOrigClip, R, gUnread, gMicPcm->size(), loop ? 1 : 0, gOrigGateDb, gOrigBitrateField);
    if (g_menu) {
        g_menu->Notify(std::string(loop ? "Soundboard mic loop: " : "Soundboard mic: ") + name, 2.2f);
    }
    return true;
}

void StartPreviewClip(const std::shared_ptr<std::vector<float>>& pcm, const std::string& name, bool loop) {
    if (!pcm || pcm->empty() || !g_menu) return;
    g_menu->InitSoundboard();
    if (!g_menu->sbSource || !IsAlive(g_menu->sbSource)) {
        Log("soundboard: preview AudioSource unavailable");
        g_menu->Notify("Soundboard preview unavailable", 2.f);
        return;
    }
    EnsureAudioExtra();
    StopPreview();
    if (!EnsurePartArrays() || !U::AC_Create.valid() || !U::AC_SetData.valid()) {
        Log("soundboard: preview AudioClip APIs unavailable");
        return;
    }
    int n = (int) pcm->size();
    int nPad = ((n + 159) / 160) * 160;
    void* clip = CallS<void*>(U::AC_Create, NewStringRaw("IIUni_SbPreview"), nPad, 1, kMicRate, false);
    if (!clip) {
        Log("soundboard: preview AudioClip.Create failed len=%d", nPad);
        return;
    }
    const auto& src = *pcm;
    int off = 0;
    bool ok = true;
    while (off < nPad) {
        int chunk = std::min(kMicBlockSamples, nPad - off);
        int idx = chunk / 160 - 1;
        if (idx < 0 || idx >= kMicPartCount || !gPartData[idx]) { ok = false; break; }
        for (int i = 0; i < chunk; i++) {
            int si = off + i;
            gPartData[idx][i] = si < n ? src[(size_t) si] : 0.f;
        }
        if (!CallI<bool>(U::AC_SetData, clip, gPartArrs[idx], off)) { ok = false; break; }
        off += chunk;
    }
    if (!ok) {
        Log("soundboard: preview SetData failed at offset %d", off);
        if (g_menu->sbSource && IsAlive(g_menu->sbSource) && gAS_get_clip.valid())
            CallI<void>(U::AS_set_clip, g_menu->sbSource, nullptr);
        return;
    }
    if (api.gchandle_new) gPreviewHandle = api.gchandle_new(clip, true);
    gPreviewClip = clip;
    gPreviewPlaying = true;
    gPreviewLoop = loop;
    gPreviewName = name;
    if (U::AS_Stop.valid()) CallI<void>(U::AS_Stop, g_menu->sbSource);
    if (U::AS_set_clip.valid()) CallI<void>(U::AS_set_clip, g_menu->sbSource, clip);
    if (U::AS_set_loop.valid()) CallI<void>(U::AS_set_loop, g_menu->sbSource, loop);
    if (U::AS_set_pitch.valid()) CallI<void>(U::AS_set_pitch, g_menu->sbSource, 1.f);
    if (U::AS_set_volume.valid()) {
        float v = gGain < 0.f ? 0.f : (gGain > 1.f ? 1.f : gGain);
        CallI<void>(U::AS_set_volume, g_menu->sbSource, v);
    }
    if (U::AS_Play.valid()) CallI<void>(U::AS_Play, g_menu->sbSource);
    Log("soundboard: local preview start '%s' samples=%d loop=%d clip=%p", name.c_str(), n, loop ? 1 : 0, clip);
    g_menu->Notify(std::string("Soundboard preview: ") + name, 2.f);
}

void StartDecode(int idx, bool loop, int mode) {
    if (idx < 0 || idx >= (int) gFilePaths.size()) {
        if (g_menu) g_menu->Notify("Soundboard: no custom sound selected", 2.f);
        return;
    }
    int gen = ++gDecodeGen;
    {
        std::lock_guard<std::mutex> lk(gDecodeMutex);
        gDecodeResult.reset();
    }
    gDecodeDone.store(false);
    gLoading = true;
    gPendingMode = mode;
    gPendingLoop = loop;
    gPendingIndex = idx;
    std::string path = gFilePaths[idx];
    std::string name = gFiles[idx];
    Log("soundboard: decode request '%s' mode=%d loop=%d", name.c_str(), mode, loop ? 1 : 0);
    std::thread([gen, path, name]() {
        auto res = std::make_shared<DecodeResult>();
        res->name = name;
        auto pcm = std::make_shared<std::vector<float>>();
        std::string err;
        if (DecodeFileTo16k(path, *pcm, err)) {
            res->pcm = std::move(pcm);
        } else {
            res->error = err;
        }
        std::lock_guard<std::mutex> lk(gDecodeMutex);
        if (gDecodeGen.load() == gen) {
            gDecodeResult = res;
            gDecodeDone.store(true);
        }
    }).detach();
}

bool SynthesizeTts(const std::string& displayText, int voice, std::vector<float>& out, std::string& err) {
    std::string text = TtsUpperAscii(displayText, true);
    if (text.empty()) {
        err = "Type some words first";
        return false;
    }
    int vi = voice;
    if (vi < 0 || vi >= kTtsVoiceCount) vi = 0;
    const TtsVoicePreset& v = kTtsVoices[vi];
    std::vector<float> src;
    {
        std::lock_guard<std::mutex> lk(gTtsSynthMutex);
        const unsigned char* raw = nullptr;
        int n = 0;
        int ok = SamSynthText(text.c_str(), v.speed, v.pitch, v.throat, v.mouth, &raw, &n, kSamMaxSamples);
        if (!ok || n <= 0) {
            // Some punctuation can confuse the reciter; retry with letters/digits only.
            std::string bare = TtsUpperAscii(displayText, false);
            if (!bare.empty() && bare != text) {
                raw = nullptr;
                n = 0;
                ok = SamSynthText(bare.c_str(), v.speed, v.pitch, v.throat, v.mouth, &raw, &n, kSamMaxSamples);
            }
        }
        if (!ok || !raw || n <= 0) {
            err = "Robot voice could not speak that text";
            return false;
        }
        src.resize((size_t) n);
        for (int i = 0; i < n; i++) {
            src[(size_t) i] = (((float) raw[i] - 128.f) / 128.f) * 0.88f;
        }
    }
    ResampleMono16k(src, kTtsRate, kMicRate, out);
    if (out.empty()) {
        err = "Robot voice produced no audio";
        return false;
    }
    // Short edge fades avoid clicks when the voice starts/stops.
    int fade = std::min((int) out.size() / 2, kMicRate * 5 / 1000);
    for (int i = 0; i < fade; i++) {
        float f = (float) (i + 1) / (float) fade;
        out[(size_t) i] *= f;
        out[out.size() - 1 - (size_t) i] *= f;
    }
    return true;
}

void StartTtsSynth(const std::string& text, int voice, int mode) {
    std::string shortName = text;
    if (shortName.size() > 42) shortName = shortName.substr(0, 40) + "..";
    std::string name = "Robot: " + shortName;
    int gen = ++gDecodeGen;
    {
        std::lock_guard<std::mutex> lk(gDecodeMutex);
        gDecodeResult.reset();
    }
    gDecodeDone.store(false);
    gLoading = true;
    gPendingMode = mode;
    gPendingLoop = false;
    gPendingIndex = -1;
    Log("soundboard: tts request voice=%d mode=%d chars=%zu text='%s'",
        voice, mode, text.size(), text.c_str());
    std::thread([gen, text, voice, name, mode]() {
        auto res = std::make_shared<DecodeResult>();
        res->name = name;
        auto pcm = std::make_shared<std::vector<float>>();
        std::string err;
        if (SynthesizeTts(text, voice, *pcm, err)) {
            res->pcm = std::move(pcm);
            Log("soundboard: tts synthesized %zu samples / %.2fs voice=%d mode=%d",
                res->pcm->size(), (double) res->pcm->size() / (double) kMicRate, voice, mode);
        } else {
            res->error = err;
        }
        std::lock_guard<std::mutex> lk(gDecodeMutex);
        if (gDecodeGen.load() == gen) {
            gDecodeResult = res;
            gDecodeDone.store(true);
        }
    }).detach();
}

void TickPreview() {
    if (!gPreviewPlaying) return;
    if (!g_menu || !g_menu->sbSource || !IsAlive(g_menu->sbSource)) {
        if (gPreviewHandle) SafeGcHandleFree(gPreviewHandle);
        gPreviewHandle = 0;
        gPreviewClip = nullptr;
        gPreviewPlaying = false;
        gPreviewLoop = false;
        return;
    }
    if (gPreviewLoop) return;
    bool playing = true;
    if (U::AS_get_isPlaying.valid()) playing = CallI<bool>(U::AS_get_isPlaying, g_menu->sbSource);
    if (!playing) {
        if (gPreviewHandle) SafeGcHandleFree(gPreviewHandle);
        gPreviewHandle = 0;
        gPreviewClip = nullptr;
        gPreviewPlaying = false;
    }
}

void TickMic() {
    if (!gMicPlaying) return;
    if (gMicVoice && !IsAlive(gMicVoice)) {
        Log("soundboard: mic voice destroyed; clearing playback state");
        gMicPlaying = false;
        gMicSwapped = false;
        gMicVoice = nullptr;
        gMicPcm.reset();
        gEncObj = nullptr;
        gEncTouched = false;
        DisableLoopToggle();
        return;
    }
    if (!gMicVoice || !gMicClip || !IsAlive(gMicClip)) {
        StopMic(false);
        DisableLoopToggle();
        return;
    }
    char* v = reinterpret_cast<char*>(gMicVoice);
    if (*reinterpret_cast<void**>(v + 0x58) != gMicClip) {
        Log("soundboard: mic clip was replaced by the game; restoring voice settings");
        *reinterpret_cast<float*>(v + 0x34) = gOrigGateDb;
        *reinterpret_cast<int*>(v + 0x38) = gOrigBitrateField;
        RestoreEncoder(gMicVoice);
        *reinterpret_cast<int*>(v + 0x88) = 0;
        *reinterpret_cast<float*>(v + 0x8c) = 0.f;
        *reinterpret_cast<float*>(v + 0x90) = 0.f;
        *reinterpret_cast<int*>(v + 0x68) = 0;
        *reinterpret_cast<int*>(v + 0x6c) = 0;
        gMicPlaying = false;
        gMicSwapped = false;
        gMicVoice = nullptr;
        gMicOrigClip = nullptr;
        gMicPcm.reset();
        gMicExhausted = false;
        gMicLoop = false;
        gUnread = 0;
        gEncObj = nullptr;
        gEncTouched = false;
        DisableLoopToggle();
        return;
    }
    int R = *reinterpret_cast<int*>(v + 0x60);
    if (R < 0 || R >= kMicClipSamples) R = 0;
    R = (R / 160) * 160;

    int delta = (R - gLastR + kMicClipSamples) % kMicClipSamples;
    if (delta > kMicClipSamples / 4) delta = 0; // ignore pause/reconnect jumps
    if (delta > gUnread) {
        gUnread = 0;
        gWriteIdx = R;
    } else {
        gUnread -= delta;
        gWriteIdx = (R + gUnread) % kMicClipSamples;
    }
    gLastR = R;

    int guard = 0;
    while (gUnread <= kMicClipSamples - kMicBlockSamples && !gMicExhausted && guard++ < 16) {
        if (!WriteMicBlock()) break;
    }

    if (gMicExhausted && gUnread == 0) {
        StopMic(false);
        DisableLoopToggle();
        if (g_menu) g_menu->Notify("Soundboard mic playback finished", 2.f);
    }
}

void ProcessWebCommands() {
    bool doSel = false, doPlay = false;
    std::string selName, playName;
    int playMode = 1;
    bool playLoop = false;
    {
        std::lock_guard<std::mutex> lk(gWebMutex);
        if (gWebSelectPending) {
            gWebSelectPending = false;
            doSel = true;
            selName = gWebSelectName;
        }
        if (gWebPlayPending) {
            gWebPlayPending = false;
            doPlay = true;
            playName = gWebPlayName;
            playMode = gWebPlayMode;
            playLoop = gWebPlayLoop;
        }
    }
    if (doSel) {
        int idx = -1;
        for (int i = 0; i < (int) gFiles.size(); i++) {
            if (gFiles[(size_t) i] == selName) { idx = i; break; }
        }
        if (idx >= 0) {
            Log("soundboard: web select '%s' idx=%d", selName.c_str(), idx);
            if (idx != gSelected) SelectIndex(idx);
            else if (g_menu) g_menu->Notify("Soundboard selected: " + selName, 1.6f);
        } else {
            Log("soundboard: web select '%s' not found", selName.c_str());
        }
    }
    if (doPlay) {
        int idx = -1;
        for (int i = 0; i < (int) gFiles.size(); i++) {
            if (gFiles[(size_t) i] == playName) { idx = i; break; }
        }
        if (idx >= 0) {
            Log("soundboard: web play '%s' idx=%d mode=%d loop=%d", playName.c_str(), idx, playMode, playLoop ? 1 : 0);
            if (playMode == 3) PlayBoth(idx, playLoop);
            else if (playMode == 2) PlayPreview(idx, playLoop);
            else PlayMic(idx, playLoop);
        } else {
            Log("soundboard: web play '%s' not found", playName.c_str());
            if (g_menu) g_menu->Notify("Soundboard: file not found on headset", 2.2f);
        }
    }
    std::string sel = SelectedName();
    bool mic = IsMicPlaying();
    bool prev = IsPreviewPlaying();
    bool load = IsLoading();
    bool loop = LoopEnabled();
    std::lock_guard<std::mutex> lk(gWebMutex);
    gWebStatusSelected = sel;
    gWebStatusMic = mic;
    gWebStatusPreview = prev;
    gWebStatusLoading = load;
    gWebStatusLoop = loop;
}

} // namespace

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------
void Init() {
    if (gInited.exchange(true)) return;
    gPackage = GetPackageName();
    int user = (int) (getuid() / 100000);
    if (user < 0) user = 0;
    std::string internal = "/data/user/" + std::to_string(user) + "/" + gPackage + "/files/Soundboard";
    std::string legacy = "/data/data/" + gPackage + "/files/Soundboard";
    if (!MkdirP(internal)) {
        if (MkdirP(legacy)) internal = legacy;
    }
    gUploadDir = internal;
    gDirs.clear();
    gDirs.push_back(gUploadDir);
    std::string ext = "/storage/emulated/" + std::to_string(user) + "/Android/data/" + gPackage +
                      "/files/Soundboard";
    if (MkdirP(ext) && ext != gUploadDir) gDirs.push_back(ext);
    gIp = GetLocalIp();
    Log("soundboard: init pkg=%s uid=%d user=%d dir=%s ip=%s port=%d",
        gPackage.c_str(), (int) getuid(), user, gUploadDir.c_str(), gIp.c_str(), kUploadPort);
    RefreshFiles(false);
}

void Tick(float realDt) {
    if (!gInited.load()) Init();
    if (gTtsTyping && g_menu && !g_menu->open) CloseTtsKeyboard(true);

    if (gTtsStopRequested.exchange(false)) {
        StopAll();
        if (g_menu) g_menu->Notify("Soundboard stopped", 1.4f);
    }

    if (gDirty.exchange(false)) {
        RefreshFiles(false);
    }

    if (gLoading && gDecodeDone.exchange(false)) {
        std::shared_ptr<DecodeResult> res;
        {
            std::lock_guard<std::mutex> lk(gDecodeMutex);
            res = gDecodeResult;
            gDecodeResult.reset();
        }
        int mode = gPendingMode;
        bool loop = gPendingLoop;
        gLoading = false;
        gPendingMode = 0;
        gPendingLoop = false;
        gPendingIndex = -1;
        if (res) {
            if (!res->error.empty()) {
                Log("soundboard: decode failed '%s': %s", res->name.c_str(), res->error.c_str());
                if (g_menu) g_menu->Notify("Soundboard: " + res->error, 2.8f);
            } else if (mode == 1 && res->pcm) {
                if (!StartMicWithPcm(res->pcm, res->name, loop)) {
                    DisableLoopToggle();
                }
            } else if (mode == 2 && res->pcm) {
                StartPreviewClip(res->pcm, res->name, loop);
            } else if (mode == 3 && res->pcm) {
                // Play & Hear: local headset preview plus microphone routing.
                StartPreviewClip(res->pcm, res->name, loop);
                if (StartMicWithPcm(res->pcm, res->name, loop)) {
                    if (g_menu) g_menu->Notify("Soundboard: playing & hearing '" + res->name + "'", 2.4f);
                }
            }
        }
    }

    // Robot-voice requests queued by the upload page or Repeat Robot Voice.
    if (gInited.load()) {
        std::string ttsText;
        int ttsVoice = 0;
        int ttsMode = 1;
        bool hasTts = false;
        {
            std::lock_guard<std::mutex> lk(gTtsMutex);
            if (gTtsHasPending) {
                ttsText = gTtsPendingText;
                ttsVoice = gTtsPendingVoice;
                ttsMode = gTtsPendingMode;
                gTtsHasPending = false;
                hasTts = true;
            }
        }
        if (hasTts) {
            if (gLoading) {
                // A decoder/synth is still running; keep the latest request queued.
                std::lock_guard<std::mutex> lk(gTtsMutex);
                if (!gTtsHasPending) {
                    gTtsPendingText = ttsText;
                    gTtsPendingVoice = ttsVoice;
                    gTtsPendingMode = ttsMode;
                    gTtsHasPending = true;
                }
            } else {
                StartTtsSynth(ttsText, ttsVoice, ttsMode);
            }
        }
    }

    TickMic();
    TickPreview();
    ProcessWebCommands();
}

void StopMic(bool notify) {
    bool wasPlaying = gMicPlaying || gMicSwapped;
    if (gMicVoice && IsAlive(gMicVoice)) {
        char* v = reinterpret_cast<char*>(gMicVoice);
        if (*reinterpret_cast<void**>(v + 0x58) == gMicClip) {
            *reinterpret_cast<void**>(v + 0x58) = gMicOrigClip;
        }
        *reinterpret_cast<float*>(v + 0x34) = gOrigGateDb;
        *reinterpret_cast<int*>(v + 0x38) = gOrigBitrateField;
        RestoreEncoder(gMicVoice);
        *reinterpret_cast<int*>(v + 0x88) = 0;
        *reinterpret_cast<float*>(v + 0x8c) = 0.f;
        *reinterpret_cast<float*>(v + 0x90) = 0.f;
        *reinterpret_cast<int*>(v + 0x68) = 0;
        *reinterpret_cast<int*>(v + 0x6c) = 0;
    } else {
        gEncObj = nullptr;
        gEncTouched = false;
    }
    if (wasPlaying) {
        Log("soundboard: mic playback stop voice=%p restoredClip=%p gate=%.1f bitrate=%d",
            gMicVoice, gMicOrigClip, gOrigGateDb, gOrigBitrateField);
    }
    gMicPlaying = false;
    gMicSwapped = false;
    gMicVoice = nullptr;
    gMicOrigClip = nullptr;
    gMicPcm.reset();
    gMicExhausted = false;
    gMicLoop = false;
    gMicWasLoopToggle = false;
    gUnread = 0;
    if (notify && wasPlaying && g_menu) g_menu->Notify("Soundboard mic stopped", 1.6f);
}

void StopPreview() {
    if (g_menu && g_menu->sbSource && IsAlive(g_menu->sbSource)) {
        EnsureAudioExtra();
        bool ours = true;
        if (gAS_get_clip.valid() && gPreviewClip) {
            void* cur = CallI<void*>(gAS_get_clip, g_menu->sbSource);
            ours = (cur == gPreviewClip);
        }
        if (ours) {
            if (U::AS_Stop.valid()) CallI<void>(U::AS_Stop, g_menu->sbSource);
            if (U::AS_set_loop.valid()) CallI<void>(U::AS_set_loop, g_menu->sbSource, false);
        }
    }
    if (gPreviewHandle) SafeGcHandleFree(gPreviewHandle);
    gPreviewHandle = 0;
    gPreviewClip = nullptr;
    gPreviewPlaying = false;
    gPreviewLoop = false;
}

void StopAll() {
    {
        std::lock_guard<std::mutex> lk(gTtsMutex);
        gTtsHasPending = false;
    }
    gTtsStopRequested.store(false);
    ++gDecodeGen;
    gDecodeDone.store(false);
    {
        std::lock_guard<std::mutex> lk(gDecodeMutex);
        gDecodeResult.reset();
    }
    gLoading = false;
    gPendingMode = 0;
    gPendingLoop = false;
    gPendingIndex = -1;
    StopMic(false);
    StopPreview();
}

void Reset() {
    CloseTtsKeyboard(true);
    StopAll();
    StopServer();
}

void Shutdown() {
    CloseTtsKeyboard(false);
    StopAll();
    StopServer();
    if (gMicClipHandle) SafeGcHandleFree(gMicClipHandle);
    gMicClipHandle = 0;
    gMicClip = nullptr;
    for (int i = 0; i < kMicPartCount; i++) {
        if (gPartHandles[i]) SafeGcHandleFree(gPartHandles[i]);
        gPartHandles[i] = 0;
        gPartArrs[i] = nullptr;
        gPartData[i] = nullptr;
    }
    gPartArraysOk = false;
}

bool StartServer() {
    std::lock_guard<std::mutex> lk(gServerMutex);
    bool ok = StartServerLocked();
    if (ok && g_menu) {
        std::string url = UploadUrl();
        g_menu->Notify("Soundboard upload: " + url, 3.2f);
    }
    return ok;
}

void StopServer() {
    std::lock_guard<std::mutex> lk(gServerMutex);
    StopServerLocked();
}

bool ServerRunning() {
    return gServerRunning.load();
}

std::string UploadUrl() {
    if (gIp.empty()) gIp = GetLocalIp();
    return "http://" + gIp + ":" + std::to_string(kUploadPort);
}

std::string UploadDir() {
    return gUploadDir;
}

void RefreshFiles(bool notify) {
    std::string prev;
    if (gSelected >= 0 && gSelected < (int) gFiles.size()) prev = gFiles[(size_t) gSelected];
    auto found = ScanAllFiles();
    gFiles.clear();
    gFilePaths.clear();
    gFiles.reserve(found.size());
    gFilePaths.reserve(found.size());
    for (auto& e : found) {
        gFiles.push_back(e.first);
        gFilePaths.push_back(e.second);
    }
    int sel = 0;
    if (!prev.empty()) {
        for (int i = 0; i < (int) gFiles.size(); i++) {
            if (gFiles[(size_t) i] == prev) { sel = i; break; }
        }
    }
    if (sel >= (int) gFiles.size()) sel = 0;
    gSelected = sel;
    SyncMods();
    Log("soundboard: library scan found %zu file(s), selected=%d", gFiles.size(), gSelected);
    if (!gFiles.empty()) Log("soundboard: selected file '%s' -> %s", gFiles[(size_t) gSelected].c_str(),
                             gFilePaths[(size_t) gSelected].c_str());
    if (notify && g_menu) {
        g_menu->Notify("Soundboard: " + std::to_string(gFiles.size()) + " file(s) loaded", 2.2f);
    }
}

int FileCount() {
    return (int) gFiles.size();
}

std::string FileName(int idx) {
    if (idx < 0 || idx >= (int) gFiles.size()) return "";
    return gFiles[(size_t) idx];
}

int SelectedIndex() {
    if (gFiles.empty()) return 0;
    if (gSelected < 0 || gSelected >= (int) gFiles.size()) return 0;
    return gSelected;
}

void SelectIndex(int idx) {
    if (gFiles.empty() || idx < 0 || idx >= (int) gFiles.size()) {
        SyncMods();
        return;
    }
    if (idx == gSelected) return;
    gSelected = idx;
    SyncMods();
    if (g_menu) g_menu->Notify("Soundboard selected: " + gFiles[(size_t) gSelected], 1.8f);
    if (gMicPlaying && gMicLoop) {
        // Switch a running loop to the newly selected file.
        StopMic(false);
        if (!PlayMic(idx, true)) DisableLoopToggle();
    } else if (gPreviewPlaying && gPreviewLoop) {
        StopPreview();
        PlayPreview(idx, true);
    }
}

std::string SelectedName() {
    if (gFiles.empty() || gSelected < 0 || gSelected >= (int) gFiles.size()) return "";
    return gFiles[(size_t) gSelected];
}

bool MicAvailable() {
    if (!g_menu || !g_menu->isKord) return false;
    return FindLocalVoice() != nullptr;
}

bool PlayMic(int idx, bool loop) {
    if (gFiles.empty()) {
        if (g_menu) g_menu->Notify("Soundboard: no uploaded sounds - turn on Upload Server", 2.8f);
        return false;
    }
    if (idx < 0 || idx >= (int) gFiles.size()) idx = SelectedIndex();
    if (!g_menu || !g_menu->isKord) {
        if (g_menu) g_menu->Notify("Soundboard mic routing is only available on Kord", 2.6f);
        return false;
    }
    if (!FindLocalVoice()) {
        if (g_menu) g_menu->Notify("Soundboard mic: join a lobby / local voice not found", 2.6f);
        return false;
    }
    if (!MicrophoneActive()) {
        if (g_menu) g_menu->Notify("Soundboard mic: microphone is not active in this lobby", 2.6f);
        return false;
    }
    StopPreview();
    if (gMicPlaying && !loop) StopMic(false);
    StartDecode(idx, loop, 1);
    if (g_menu) g_menu->Notify("Soundboard: loading '" + gFiles[(size_t) idx] + "' for mic...", 2.f);
    return true;
}

bool PlayPreview(int idx, bool loop) {
    if (gFiles.empty()) {
        if (g_menu) g_menu->Notify("Soundboard: no uploaded sounds - turn on Upload Server", 2.8f);
        return false;
    }
    if (idx < 0 || idx >= (int) gFiles.size()) idx = SelectedIndex();
    if (gPreviewPlaying) StopPreview();
    StartDecode(idx, loop, 2);
    if (g_menu) g_menu->Notify("Soundboard: loading '" + gFiles[(size_t) idx] + "'...", 1.8f);
    return true;
}

bool PlayBoth(int idx, bool loop) {
    if (gFiles.empty()) {
        if (g_menu) g_menu->Notify("Soundboard: no uploaded sounds - turn on Upload Server", 2.8f);
        return false;
    }
    if (idx < 0 || idx >= (int) gFiles.size()) idx = SelectedIndex();
    if (!g_menu || !g_menu->isKord || !FindLocalVoice() || !MicrophoneActive()) {
        // No usable voice pipeline: still let the user hear the sound locally.
        if (g_menu) g_menu->Notify("Soundboard mic unavailable - playing locally", 2.2f);
        return PlayPreview(idx, loop);
    }
    StopPreview();
    if (gMicPlaying && !loop) StopMic(false);
    StartDecode(idx, loop, 3);
    if (g_menu) g_menu->Notify("Soundboard: loading '" + gFiles[(size_t) idx] + "' for mic + local...", 2.f);
    return true;
}

void SetGain(float percent) {
    if (percent < 0.f) percent = 0.f;
    if (percent > 200.f) percent = 200.f;
    gGainPct = percent;
    gGain = percent / 100.f;
    if (g_menu && g_menu->sbSource && IsAlive(g_menu->sbSource) && U::AS_set_volume.valid()) {
        float v = gGain > 1.f ? 1.f : gGain;
        // Only touch the preview source volume while a custom preview is active;
        // the synthesized soundboard keeps its own Soundboard Volume slider.
        if (gPreviewPlaying) CallI<void>(U::AS_set_volume, g_menu->sbSource, v);
    }
}

float GainPercent() {
    return gGainPct;
}

void SetLoop(bool loop) {
    if (loop) {
        PlayMic(SelectedIndex(), true);
    } else {
        StopMic(true);
    }
}

bool LoopEnabled() {
    return gMicLoop;
}

bool IsMicPlaying() { return gMicPlaying || (gLoading && gPendingMode == 1); }
bool IsPreviewPlaying() { return gPreviewPlaying || (gLoading && gPendingMode == 2); }
bool IsLoading() { return gLoading; }

std::string StatusLine() {
    std::string s = "files=" + std::to_string(gFiles.size());
    s += " server=";
    s += gServerRunning.load() ? UploadUrl() : "OFF";
    s += " mic=";
    s += gMicPlaying ? (gMicLoop ? "LOOP" : "ON") : "OFF";
    s += " preview=";
    s += gPreviewPlaying ? "ON" : "OFF";
    if (gLoading) s += " loading";
    return s;
}

bool QueueTts(const std::string& text, int voice, int mode) {
    std::string clean = CleanTtsDisplay(text);
    if (clean.empty()) return false;
    if (voice < 0 || voice >= kTtsVoiceCount) voice = 0;
    if (mode != 2) mode = 1;
    std::lock_guard<std::mutex> lk(gTtsMutex);
    gTtsPendingText = clean;
    gTtsPendingVoice = voice;
    gTtsPendingMode = mode;
    gTtsHasPending = true;
    gTtsLastText = clean;
    gTtsLastVoice = voice;
    return true;
}

bool RepeatLastTts() {
    std::string text;
    int voice = 0;
    {
        std::lock_guard<std::mutex> lk(gTtsMutex);
        text = gTtsLastText;
        voice = gTtsLastVoice;
    }
    if (text.empty()) {
        if (g_menu) g_menu->Notify("Robot voice: type words with Soundboard: Type Robot Voice first", 2.8f);
        Log("soundboard: repeat tts ignored (no last phrase)");
        return false;
    }
    bool ok = QueueTts(text, voice, 1);
    if (ok && g_menu) g_menu->Notify("Robot voice: repeating last phrase", 1.6f);
    return ok;
}

bool TtsAvailable() {
    return true;
}

int TtsVoiceCount() {
    return kTtsVoiceCount;
}

std::string TtsVoiceId(int idx) {
    if (idx < 0 || idx >= kTtsVoiceCount) idx = 0;
    return kTtsVoices[idx].id;
}

std::string TtsVoiceName(int idx) {
    if (idx < 0 || idx >= kTtsVoiceCount) idx = 0;
    return kTtsVoices[idx].name;
}

bool TtsKeyboardOpen() {
    return gTtsTyping;
}

bool OpenTtsKeyboard() {
    if (gTtsTyping) {
        if (g_menu) g_menu->Notify("Robot keyboard is already open", 1.6f);
        return true;
    }
    std::string seed = gTtsTypedText;
    if (seed.empty()) {
        std::lock_guard<std::mutex> lk(gTtsMutex);
        seed = gTtsLastText;
    }
    seed = CleanTtsDisplay(seed);
    gTtsTypingBackup = gTtsTypedText;
    gTtsTypedText = seed;
    gTtsTyping = true;
    Log("soundboard: robot keyboard opened chars=%zu", gTtsTypedText.size());
    if (g_menu) {
        g_menu->Notify("Robot keyboard: point at keys and pull Trigger, then Done", 3.2f);
        g_menu->uiDirtyText = true;
    }
    return true;
}

void CloseTtsKeyboard(bool commit) {
    if (!gTtsTyping) return;
    if (!commit) gTtsTypedText = gTtsTypingBackup;
    gTtsTypingBackup.clear();
    gTtsTyping = false;
    Log("soundboard: robot keyboard closed commit=%d chars=%zu", commit ? 1 : 0, gTtsTypedText.size());
    if (g_menu) {
        g_menu->uiDirtyText = true;
        if (!commit) g_menu->Notify("Robot typing canceled", 1.6f);
        else if (gTtsTypedText.empty()) g_menu->Notify("Robot voice text cleared", 1.8f);
        else g_menu->Notify("Robot words saved - use Play in Mic or Play & Hear", 2.8f);
    }
}

std::string TypedTtsText() {
    return gTtsTypedText;
}

void SetTypedTtsText(const std::string& text) {
    gTtsTypedText = CleanTtsDisplay(text);
    if (g_menu) g_menu->uiDirtyText = true;
}

void TtsTypingAppend(const std::string& text) {
    if (!gTtsTyping) return;
    bool changed = false;
    for (unsigned char ch : text) {
        if (ch < 32 || ch > 126) continue;
        if (gTtsTypedText.size() >= kMaxTtsChars) {
            if (g_menu) g_menu->Notify("Robot voice text is full (200 max)", 1.5f);
            break;
        }
        if (ch == ' ' && (gTtsTypedText.empty() || gTtsTypedText.back() == ' ')) continue;
        gTtsTypedText.push_back((char) ch);
        changed = true;
    }
    if (changed && g_menu) g_menu->uiDirtyText = true;
}

void TtsTypingBackspace() {
    if (!gTtsTyping || gTtsTypedText.empty()) return;
    gTtsTypedText.pop_back();
    if (g_menu) g_menu->uiDirtyText = true;
}

void TtsTypingClear() {
    if (!gTtsTyping || gTtsTypedText.empty()) return;
    gTtsTypedText.clear();
    if (g_menu) {
        g_menu->uiDirtyText = true;
        g_menu->Notify("Robot voice text cleared", 1.4f);
    }
}

int TtsMaxChars() {
    return (int) kMaxTtsChars;
}

void SetTypedTtsVoice(int idx) {
    if (idx < 0 || idx >= kTtsVoiceCount) idx = 0;
    gTtsTypedVoice = idx;
}

int TypedTtsVoice() {
    return gTtsTypedVoice;
}

bool SpeakTypedTts(int mode) {
    if (mode != 2) mode = 1;
    std::string text = gTtsTypedText;
    int voice = gTtsTypedVoice;
    if (text.empty()) {
        std::lock_guard<std::mutex> lk(gTtsMutex);
        if (!gTtsLastText.empty()) {
            text = gTtsLastText;
            voice = gTtsLastVoice;
        }
    }
    if (voice < 0 || voice >= kTtsVoiceCount) voice = 0;
    if (text.empty()) {
        Log("soundboard: menu tts ignored (no typed text)");
        if (g_menu) g_menu->Notify("Robot voice: tap Soundboard: Type Robot Voice and type words first", 2.8f);
        return false;
    }
    if (mode == 2) {
        StopMic(false);
        StopPreview();
    } else {
        StopPreview();
    }
    bool ok = QueueTts(text, voice, mode);
    if (ok) {
        Log("soundboard: menu tts voice=%d mode=%d chars=%zu", voice, mode, text.size());
        if (g_menu) g_menu->Notify(mode == 2 ? "Robot voice: hearing locally" : "Robot voice: playing in mic", 2.2f);
    }
    return ok;
}

void StopTts() {
    StopAll();
    if (g_menu) {
        if (Mod* lm = g_menu->FindMod("sb_custom_loop")) lm->enabled = false;
        g_menu->Notify("Robot voice stopped", 1.6f);
    }
}

} // namespace SB
} // namespace UM
