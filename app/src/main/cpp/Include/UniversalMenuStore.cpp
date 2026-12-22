#include "UniversalMenuStore.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <string>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <unordered_map>
#include <vector>

namespace UM {
namespace Store {

namespace {

std::unordered_map<std::string, std::vector<std::string>> g_data;
std::string g_dir;
std::string g_path;
bool g_inited = false;
bool g_dirty = false;
bool g_haveLoad = false;
float g_lastFlush = -1000.f;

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

std::string HostPackage() {
    FILE* f = fopen("/proc/self/cmdline", "rb");
    if (!f) return "com.AnotherAxiom.GorillaTag";
    char buf[512] = {};
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    if (n == 0) return "com.AnotherAxiom.GorillaTag";
    std::string s(buf, strnlen(buf, n));
    size_t colon = s.find(':');
    if (colon != std::string::npos) s.resize(colon);
    size_t slash = s.find('/');
    if (slash != std::string::npos) s.resize(slash);
    return s.empty() ? std::string("com.AnotherAxiom.GorillaTag") : s;
}

void ParseInto(const std::string& text) {
    size_t pos = 0;
    while (pos < text.size()) {
        size_t end = text.find('\n', pos);
        if (end == std::string::npos) end = text.size();
        size_t len = end - pos;
        if (len > 0 && text[pos + len - 1] == '\r') len--;
        if (len > 0) {
            std::string line = text.substr(pos, len);
            size_t eq = line.find('=');
            if (eq != std::string::npos && eq > 0) {
                std::string k = line.substr(0, eq);
                std::string v = line.substr(eq + 1);
                if (k.size() <= 96 && v.size() <= 2048)
                    g_data[k].push_back(std::move(v));
            }
        }
        pos = end + 1;
    }
}

bool ReadFile(const std::string& path, std::string& out) {
    out.clear();
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return false; }
    long sz = ftell(f);
    if (sz < 0 || sz > 4 * 1024 * 1024) { fclose(f); return false; }
    fseek(f, 0, SEEK_SET);
    out.resize((size_t) sz);
    size_t got = sz > 0 ? fread(&out[0], 1, (size_t) sz, f) : 0;
    out.resize(got);
    fclose(f);
    return true;
}

bool WriteFileAtomic(const std::string& path, const std::string& data) {
    std::string tmp = path + ".tmp";
    FILE* f = fopen(tmp.c_str(), "wb");
    if (!f) return false;
    size_t wrote = data.empty() ? 0 : fwrite(data.data(), 1, data.size(), f);
    bool ok = (wrote == data.size()) && fflush(f) == 0;
    if (fclose(f) != 0) ok = false;
    if (!ok) {
        remove(tmp.c_str());
        return false;
    }
    if (rename(tmp.c_str(), path.c_str()) != 0) {
        remove(path.c_str());
        if (rename(tmp.c_str(), path.c_str()) != 0) {
            remove(tmp.c_str());
            return false;
        }
    }
    return true;
}

std::string SanitizeLine(std::string s) {
    for (char& c : s) {
        if (c == '\n' || c == '\r' || c == '\0') c = ' ';
    }
    return s;
}

void EnsureInit() {
    if (!g_inited) Init();
}

} // namespace

void Init() {
    if (g_inited) return;
    g_inited = true;
    g_data.clear();
    g_dirty = false;
    g_haveLoad = false;

    std::string pkg = HostPackage();
    int user = (int) (getuid() / 100000);
    if (user < 0) user = 0;
    std::string baseUser = "/data/user/" + std::to_string(user) + "/" + pkg + "/files";
    std::string baseData = "/data/data/" + pkg + "/files";
    std::string dir = baseUser + "/UniversalMenu";
    if (!MkdirP(dir)) {
        dir = baseData + "/UniversalMenu";
        if (!MkdirP(dir)) {
            // Last resort: public app files directory if accessible.
            std::string ext = "/storage/emulated/" + std::to_string(user) + "/Android/data/" + pkg + "/files/UniversalMenu";
            if (MkdirP(ext)) dir = ext;
        }
    }
    g_dir = dir;
    g_path = dir + "/store.cfg";
    std::string text;
    if (ReadFile(g_path, text)) {
        ParseInto(text);
        g_haveLoad = true;
    }
    std::string logLine = "store: dir=" + g_dir + " keys=" + std::to_string(g_data.size()) +
                          " loaded=" + (g_haveLoad ? "1" : "0");
    // Avoid pulling in the menu logger here; write a compact log line to the app log file.
    FILE* lf = fopen("/data/local/tmp/me_universal_menu.log", "ab");
    if (lf) {
        fprintf(lf, "%s\n", logLine.c_str());
        fclose(lf);
    }
}

void Set(const std::string& key, const std::vector<std::string>& values) {
    EnsureInit();
    if (key.empty()) return;
    if (values.empty()) {
        if (g_data.erase(key)) g_dirty = true;
        return;
    }
    auto it = g_data.find(key);
    if (it != g_data.end() && it->second == values) return;
    g_data[key] = values;
    g_dirty = true;
}

void SetOne(const std::string& key, const std::string& value) {
    Set(key, std::vector<std::string>{value});
}

void Remove(const std::string& key) {
    EnsureInit();
    if (g_data.erase(key)) g_dirty = true;
}

std::vector<std::string> Get(const std::string& key) {
    EnsureInit();
    auto it = g_data.find(key);
    if (it == g_data.end()) return {};
    return it->second;
}

std::string GetOne(const std::string& key, const std::string& def) {
    EnsureInit();
    auto it = g_data.find(key);
    if (it == g_data.end() || it->second.empty()) return def;
    return it->second[0];
}

void MarkDirty() { g_dirty = true; }

void Flush(bool force) {
    if (!g_inited) return;
    if (!g_dirty && !force) return;
    if (g_path.empty()) return;
    std::string out;
    out.reserve(8192);
    int lines = 0;
    const int kMaxLines = 6000;
    // Stable order for easier debugging/diffs.
    std::vector<std::string> keys;
    keys.reserve(g_data.size());
    for (const auto& kv : g_data) keys.push_back(kv.first);
    std::sort(keys.begin(), keys.end());
    for (const std::string& k : keys) {
        auto it = g_data.find(k);
        if (it == g_data.end()) continue;
        std::string sk = SanitizeLine(k);
        for (const std::string& v : it->second) {
            if (lines >= kMaxLines || out.size() > 1500000) break;
            out += sk;
            out += '=';
            out += SanitizeLine(v);
            out += '\n';
            lines++;
        }
    }
    WriteFileAtomic(g_path, out);
    g_dirty = false;
}

void Tick(float now) {
    if (!g_inited) return;
    if (!g_dirty) return;
    if (now < g_lastFlush || now - g_lastFlush >= 0.45f) {
        Flush(true);
        g_lastFlush = now;
    }
}

} // namespace Store
} // namespace UM
