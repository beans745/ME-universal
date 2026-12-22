#include <jni.h>

#include <android/log.h>
#include <dlfcn.h>
#include <elf.h>
#include <link.h>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

#include "UnityRuntime.hpp"
#include "UnityAPI.hpp"
#include "UniversalMenu.hpp"

namespace {

using namespace UR;

std::unordered_map<std::string, void*>& SymMap() {
    static std::unordered_map<std::string, void*> map;
    return map;
}

uintptr_t g_il2cppBase = 0;

// Kord (com.pangames.kord) removes the standard il2cpp_* exports and ships them
// under per-build obfuscated names.  These are the IL2CPP runtime functions used
// by UnityRuntime (resolved against the installed Kord build).
struct ObfuscatedExport {
    const char* symbol;
    const char* exportName;
};

const ObfuscatedExport kKordExports[] = {
    {"il2cpp_domain_get", "nXYXozfhAeX"},
    {"il2cpp_domain_get_assemblies", "eOceJvJwjZV"},
    {"il2cpp_assembly_get_image", "ADuRWkukRTY"},
    {"il2cpp_thread_attach", "JVZEujXXrxA"},
    {"il2cpp_thread_detach", "eshTGdyYOoN"},
    {"il2cpp_thread_current", "ckwxpfEpyXL"},
    {"il2cpp_image_get_name", "ADuRWkukRTY"},
    {"il2cpp_image_get_class_count", "_rTtERXVfXd"},
    {"il2cpp_image_get_class", "EtlRREQBdKc"},
    {"il2cpp_class_from_name", "BWdMbTjNCtx"},
    {"il2cpp_class_get_name", "JjylUYTXvFZ"},
    {"il2cpp_class_get_namespace", "YJwFsXwAhAL"},
    {"il2cpp_class_get_parent", "xSxQbTVOFUR"},
    {"il2cpp_class_get_type", "QMIWXQgoprr"},
    {"il2cpp_class_get_methods", "NBTprLFvlAe"},
    {"il2cpp_class_get_fields", "oSMmbiFxSXA"},
    {"il2cpp_class_get_flags", "beRnewqZZaQ"},
    {"il2cpp_class_is_assignable_from", "bAFzcIkAJKm"},
    {"il2cpp_method_get_name", "YJwFsXwAhAL"},
    {"il2cpp_method_get_param_count", "Rcfuq_omRjE"},
    {"il2cpp_method_get_param", "zfMqRcPQPFv"},
    {"il2cpp_method_get_param_name", "MxYnQ_pbCGd"},
    {"il2cpp_method_get_return_type", "WXkdLyZKfTC"},
    {"il2cpp_method_get_flags", "WRMBOQIDvPM"},
    {"il2cpp_field_get_name", "ADuRWkukRTY"},
    {"il2cpp_field_get_offset", "TbnwZQhsbmR"},
    {"il2cpp_field_get_type", "LwHvHMVYiKg"},
    {"il2cpp_field_static_get_value", "PfcttBDdw_h"},
    {"il2cpp_field_static_set_value", "kGgWHIYsQkj"},
    {"il2cpp_field_get_value", "mDukYWIhNcA"},
    {"il2cpp_field_set_value", "PUfhFIzWDkF"},
    {"il2cpp_class_from_il2cpp_type", "VvdnJKNXSam"},
    {"il2cpp_type_get_object", "YrIKmHiJACI"},
    {"il2cpp_type_get_class_or_element_class", "lysxdcfJMyl"},
    {"il2cpp_object_new", "EQkBataiSSX"},
    {"il2cpp_object_unbox", "BrMeJWhSVti"},
    {"il2cpp_value_box", "oonLW_HmiXn"},
    {"il2cpp_runtime_invoke", "xZhGqZlKAQb"},
    {"il2cpp_runtime_class_init", "VNTxfLKEpIH"},
    {"il2cpp_string_new", "KNczPNzXYTw"},
    {"il2cpp_string_new_utf16", "FRxADQtZpdy"},
    {"il2cpp_string_length", "dVgNPiCcNFB"},
    {"il2cpp_string_chars", "NfeNMarPfZd"},
    {"il2cpp_array_new", "orxultZXech"},
    {"il2cpp_array_length", "qcqppixQbpa"},
    {"il2cpp_gchandle_new", "uYfmHvCiqTo"},
    {"il2cpp_gchandle_get_target", "GlxFgGbZAdw"},
    {"il2cpp_gchandle_free", "Ace_vSZvLwk"},
    {"il2cpp_resolve_icall", "xVpfYtYjgci"},
};

// Animal Company (woosterGames.animalCompany) uses the same IL2CPP runtime as
// Kord but with its own per-build random obfuscated export names (build with
// libil2cpp.so 162237544 bytes).  Mapping recovered by matching each function
// body against Kord's known il2cpp-api table and the build's export order.
const ObfuscatedExport kAnimalCompanyExports[] = {
    {"il2cpp_domain_get", "OfJNjboPhuv"},
    {"il2cpp_domain_get_assemblies", "BhIGRMRPDDb"},
    {"il2cpp_assembly_get_image", "HYTwDiKauBh"},
    {"il2cpp_thread_attach", "cTQttmkZQZe"},
    {"il2cpp_thread_detach", "BL_oMMWeGdD"},
    {"il2cpp_thread_current", "ZbVcCr_Ji_Y"},
    {"il2cpp_image_get_name", "HYTwDiKauBh"},
    {"il2cpp_image_get_class_count", "vtGgHSUUtIr"},
    {"il2cpp_image_get_class", "ZroWEIwUQcQ"},
    {"il2cpp_class_from_name", "PdKAIWbIUAk"},
    {"il2cpp_class_get_name", "RWhQoIqoMWO"},
    {"il2cpp_class_get_namespace", "lsvqWvOZFeH"},
    {"il2cpp_class_get_parent", "drNLzzAmgNZ"},
    {"il2cpp_class_get_type", "cUHwNIHiBpO"},
    {"il2cpp_class_get_methods", "ABUelTDXtQS"},
    {"il2cpp_class_get_fields", "dqvcapSNezk"},
    {"il2cpp_class_get_flags", "PJSoTnG_jkW"},
    {"il2cpp_class_is_assignable_from", "ZgkQsnOaKMG"},
    {"il2cpp_method_get_name", "lsvqWvOZFeH"},
    {"il2cpp_method_get_param_count", "AiJaqILrtCL"},
    {"il2cpp_method_get_param", "yOqgMMOXcTq"},
    {"il2cpp_method_get_param_name", "wHJQMIJmMgu"},
    {"il2cpp_method_get_return_type", "ypTPOtxhfcm"},
    {"il2cpp_method_get_flags", "PlEvIeHqBWP"},
    {"il2cpp_field_get_name", "HYTwDiKauBh"},
    {"il2cpp_field_get_offset", "JQOH_oqcIst"},
    {"il2cpp_field_get_type", "ZzdkuXtYqDy"},
    {"il2cpp_field_static_get_value", "iTbRmKJPHhB"},
    {"il2cpp_field_static_set_value", "_zQIkb_NvfB"},
    {"il2cpp_field_get_value", "FCKARfRjOCq"},
    {"il2cpp_field_set_value", "ljCXcdhPSPm"},
    {"il2cpp_class_from_il2cpp_type", "wYFywGJzGMX"},
    {"il2cpp_type_get_object", "hhMPpADPbdk"},
    {"il2cpp_type_get_class_or_element_class", "pvwIAjwgDdG"},
    {"il2cpp_object_new", "InKvvTMVvXw"},
    {"il2cpp_object_unbox", "jqgKFBLcqpc"},
    {"il2cpp_value_box", "lNWAnGqhxDP"},
    {"il2cpp_runtime_invoke", "mwZuUgTZXSn"},
    {"il2cpp_string_new", "pbzWbWXHduL"},
    {"il2cpp_string_new_utf16", "rwAWwjrOnfh"},
    {"il2cpp_string_length", "XcuVgJXAZwR"},
    {"il2cpp_string_chars", "BpvVBQNaAhS"},
    {"il2cpp_array_new", "MAgvIZKsPbI"},
    {"il2cpp_array_length", "aqNGgNrbomg"},
    {"il2cpp_gchandle_new", "ATvklhYzpfu"},
    {"il2cpp_gchandle_get_target", "XgegUysGtVP"},
    {"il2cpp_gchandle_free", "tlkUnxGKVJO"},
    {"il2cpp_resolve_icall", "CSVVkowLktm"},
};

// Lethal Ape (com.Karma.LethalApe, Unity 6000.2.6f2) renames its whole
// 241-entry IL2CPP API export block in place with per-build random names while
// keeping the exact same export order as standard Unity 6 libil2cpp builds
// (verified against Gorilla Tag 6000.2.9f1, Dumb Fun 6000.1.0f1 and TDiB
// 6000.2.12f1).  Map the API symbols used by UnityRuntime to those exports.
const ObfuscatedExport kLethalApeExports[] = {
    {"il2cpp_domain_get", "KNriIila_Lx"},
    {"il2cpp_domain_get_assemblies", "hvMopbxYmtN"},
    {"il2cpp_assembly_get_image", "TSdqmfjqHyL"},
    {"il2cpp_thread_attach", "NgdkpeVIhRv"},
    {"il2cpp_thread_detach", "MYOMVwAwLOm"},
    {"il2cpp_thread_current", "edLAXHJIZMJ"},
    {"il2cpp_image_get_name", "vzTKqNgMwDe"},
    {"il2cpp_image_get_filename", "KWIqQeMvjIv"},
    {"il2cpp_image_get_class_count", "rhGgJiinUCV"},
    {"il2cpp_image_get_class", "ZIwnhHOfiqV"},
    {"il2cpp_class_from_name", "CMFnVNlciHZ"},
    {"il2cpp_class_get_name", "kuAgWIxBSRm"},
    {"il2cpp_class_get_namespace", "fxgiCDJrSWp"},
    {"il2cpp_class_get_parent", "DtoHUKVfFoI"},
    {"il2cpp_class_get_image", "aBFHqTKqIYP"},
    {"il2cpp_class_get_type", "FjBDU_WrwvC"},
    {"il2cpp_class_get_methods", "uuSzvNZmdac"},
    {"il2cpp_class_get_fields", "ABTK_JtCuiq"},
    {"il2cpp_class_get_flags", "UKHuzViAvCv"},
    {"il2cpp_class_value_size", "rABgGFv_YFc"},
    {"il2cpp_class_is_assignable_from", "Wmz_nNkEMUB"},
    {"il2cpp_method_get_name", "NjrpQCMLXNH"},
    {"il2cpp_method_get_param_count", "hLDPpnjkEIe"},
    {"il2cpp_method_get_param", "VvHfddyjOUY"},
    {"il2cpp_method_get_param_name", "NUM__OuJOpK"},
    {"il2cpp_method_get_return_type", "ZOMUtinwcNL"},
    {"il2cpp_method_get_flags", "pkWpkxNOKQd"},
    {"il2cpp_field_get_name", "MTwNnjHMEwO"},
    {"il2cpp_field_get_offset", "mfYXKGjpAmn"},
    {"il2cpp_field_get_type", "wYmTHGfuEEM"},
    {"il2cpp_field_static_get_value", "NPZa_ifkkca"},
    {"il2cpp_field_static_set_value", "oJwfSPIAxvQ"},
    {"il2cpp_field_get_value", "fwURqyhIpUa"},
    {"il2cpp_field_set_value", "UwxWmjaqxPl"},
    {"il2cpp_class_from_il2cpp_type", "EjKYAMxXWKf"},
    {"il2cpp_type_get_object", "yeJWVBMyYzL"},
    {"il2cpp_type_get_class_or_element_class", "MmGAynBLKw_"},
    {"il2cpp_object_new", "wAoDqwlIJmc"},
    {"il2cpp_object_unbox", "UgUcSiJcAZB"},
    {"il2cpp_value_box", "Jya_mCmSWXF"},
    {"il2cpp_runtime_invoke", "KYNcAirUDUf"},
    {"il2cpp_runtime_class_init", "Gn_TwAWsMqR"},
    {"il2cpp_string_new", "oEtffAHcpCZ"},
    {"il2cpp_string_new_utf16", "ogmFSCgdpVN"},
    {"il2cpp_string_length", "pkXtdVggOuS"},
    {"il2cpp_string_chars", "dvFhqWDYWIQ"},
    {"il2cpp_array_new", "VlMFluWvWlJ"},
    {"il2cpp_array_length", "UzMNtbvMHVw"},
    {"il2cpp_gchandle_new", "XtflZtXyNku"},
    {"il2cpp_gchandle_get_target", "oSfqlLxpUbl"},
    {"il2cpp_gchandle_free", "WNcQqZQAqGo"},
    {"il2cpp_resolve_icall", "myaPiwsyFQc"},
    {"il2cpp_custom_attrs_from_method", "kDNyhkMJdNz"},
    {"il2cpp_custom_attrs_has_attr", "MSyxGVfxZrc"},
    {"il2cpp_custom_attrs_get_attr", "kBQhwZiAZfj"},
    {"il2cpp_custom_attrs_free", "jIT_eeOuCSN"},
};

bool IsKnownIl2CppSuffix(const std::string& suffix) {
    static const char* const known[] = {
        "domain_get", "domain_get_assemblies", "assembly_get_image",
        "thread_attach", "thread_detach", "thread_current",
        "image_get_name", "image_get_filename", "image_get_class_count", "image_get_class",
        "class_from_name", "class_get_name", "class_get_namespace", "class_get_parent",
        "class_get_image", "class_get_type", "class_get_methods", "class_get_fields",
        "class_get_flags", "class_is_assignable_from",
        "method_get_name", "method_get_param_count", "method_get_param",
        "method_get_param_name", "method_get_return_type", "method_get_flags",
        "field_get_name", "field_get_offset", "field_get_type",
        "field_static_get_value", "field_static_set_value",
        "field_get_value", "field_set_value",
        "class_from_il2cpp_type", "type_get_object", "type_get_class_or_element_class",
        "object_new", "object_unbox", "value_box", "runtime_invoke", "runtime_class_init",
        "string_new", "string_new_utf16", "string_length", "string_chars",
        "array_new", "array_length",
        "gchandle_new", "gchandle_get_target", "gchandle_free",
        "resolve_icall",
        "custom_attrs_from_method", "custom_attrs_has_attr",
        "custom_attrs_get_attr", "custom_attrs_free",
    };
    for (const char* k : known) {
        if (suffix == k) return true;
    }
    return false;
}

size_t ApplyTable(std::unordered_map<std::string, void*>& out,
                  const ObfuscatedExport* table, size_t count,
                  const char* const* required, size_t requiredCount) {
    for (size_t i = 0; i < requiredCount; i++) {
        if (out.find(required[i]) == out.end()) return 0;
    }
    size_t applied = 0;
    for (size_t i = 0; i < count; i++) {
        const auto& entry = table[i];
        auto it = out.find(entry.exportName);
        if (it == out.end() || !it->second) continue;
        out[entry.symbol] = it->second;
        out[entry.symbol + 7] = it->second;  // without "il2cpp_"
        applied++;
    }
    return applied;
}

size_t ApplyObfuscatedExports(std::unordered_map<std::string, void*>& out) {
    size_t applied = 0;
    // Guard so the table is only applied to Kord's obfuscated IL2CPP library.
    static const char* const kKordRequired[] = {"nXYXozfhAeX", "eOceJvJwjZV"};
    applied += ApplyTable(out, kKordExports, sizeof(kKordExports) / sizeof(kKordExports[0]),
                          kKordRequired, sizeof(kKordRequired) / sizeof(kKordRequired[0]));
    // Animal Company build signature exports.
    static const char* const kAcRequired[] = {"OfJNjboPhuv", "BhIGRMRPDDb", "PdKAIWbIUAk", "CSVVkowLktm"};
    applied += ApplyTable(out, kAnimalCompanyExports,
                          sizeof(kAnimalCompanyExports) / sizeof(kAnimalCompanyExports[0]),
                          kAcRequired, sizeof(kAcRequired) / sizeof(kAcRequired[0]));
    // Lethal Ape build signature exports.
    static const char* const kLethalApeRequired[] = {
        "KNriIila_Lx", "hvMopbxYmtN", "CMFnVNlciHZ", "oEtffAHcpCZ"
    };
    applied += ApplyTable(out, kLethalApeExports,
                          sizeof(kLethalApeExports) / sizeof(kLethalApeExports[0]),
                          kLethalApeRequired, sizeof(kLethalApeRequired) / sizeof(kLethalApeRequired[0]));
    return applied;
}

uintptr_t FixPtr(uintptr_t base, uintptr_t value) {
    if (value == 0) return 0;
    if (value < base) return base + value;
    return value;
}

void CollectSymbolsFromDyn(const ElfW(Dyn)* dyn, uintptr_t base, std::unordered_map<std::string, void*>& out) {
    uintptr_t symtab = 0, strtab = 0, hash = 0, gnuHash = 0;
    for (; dyn->d_tag != DT_NULL; dyn++) {
        switch (dyn->d_tag) {
            case DT_SYMTAB: symtab = dyn->d_un.d_ptr; break;
            case DT_STRTAB: strtab = dyn->d_un.d_ptr; break;
            case DT_HASH: hash = dyn->d_un.d_ptr; break;
            case DT_GNU_HASH: gnuHash = dyn->d_un.d_ptr; break;
            default: break;
        }
    }
    symtab = FixPtr(base, symtab);
    strtab = FixPtr(base, strtab);
    hash = FixPtr(base, hash);
    gnuHash = FixPtr(base, gnuHash);
    if (!symtab || !strtab) return;

    uint32_t symbolCount = 0;
    if (hash) {
        symbolCount = *reinterpret_cast<const uint32_t*>(hash + 4);
    } else if (gnuHash) {
        const uint32_t* hdr = reinterpret_cast<const uint32_t*>(gnuHash);
        uint32_t nbuckets = hdr[0];
        uint32_t symoffset = hdr[1];
        uint32_t bloomSize = hdr[2];
        const uint32_t* buckets = reinterpret_cast<const uint32_t*>(gnuHash + 16 + (size_t) bloomSize * sizeof(uintptr_t));
        const uint32_t* chains = buckets + nbuckets;
        uint32_t maxSym = 0;
        for (uint32_t i = 0; i < nbuckets; i++) {
            if (buckets[i] > maxSym) maxSym = buckets[i];
        }
        if (maxSym >= symoffset) {
            uint32_t idx = maxSym - symoffset;
            while ((chains[idx] & 1) == 0) idx++;
            symbolCount = symoffset + idx + 1;
        } else {
            symbolCount = symoffset;
        }
    }
    if (symbolCount == 0) return;

    const auto* syms = reinterpret_cast<const ElfW(Sym)*>(symtab);
    for (uint32_t i = 0; i < symbolCount; i++) {
        const ElfW(Sym)& sym = syms[i];
        if (sym.st_shndx == SHN_UNDEF || sym.st_value == 0 || sym.st_name == 0) continue;
        const char* raw = reinterpret_cast<const char*>(strtab + sym.st_name);
        if (!raw || !*raw) continue;
        std::string full(raw);
        void* addr = reinterpret_cast<void*>(base + sym.st_value);
        out[full] = addr;
        if (full.rfind("il2cpp_", 0) == 0) {
            out[full] = addr;
            out[full.substr(7)] = addr;
        } else if (full.size() > 7 && full[6] == '_') {
            std::string suffix = full.substr(7);
            if (IsKnownIl2CppSuffix(suffix)) {
                out["il2cpp_" + suffix] = addr;
                out[suffix] = addr;
            }
        } else if (full.rfind("_il2cpp_", 0) == 0) {
            std::string suffix = full.substr(8);
            out["il2cpp_" + suffix] = addr;
            out[suffix] = addr;
        }
    }
    // The Day It Began (Unity 6.2 IL2CPP) obfuscates il2cpp_domain_get_assemblies as
    // a9248b_wasting_your_life(const Il2CppDomain*, size_t*); Dumb Fun Sandbox uses
    // a04719_wasting_your_life. Alias any such export so image enumeration (and
    // therefore every class lookup) works in both games.
    void* wasting = nullptr;
    for (auto& kv : out) {
        const std::string& nm = kv.first;
        if (nm.size() >= 18 && nm.compare(nm.size() - 18, 18, "_wasting_your_life") == 0) {
            wasting = kv.second;
            break;
        }
    }
    if (wasting) {
        out["il2cpp_domain_get_assemblies"] = wasting;
        out["domain_get_assemblies"] = wasting;
    }
}

int PhdrCallback(struct dl_phdr_info* info, size_t, void*) {
    const char* name = info->dlpi_name ? info->dlpi_name : "";
    if (!strstr(name, "libil2cpp.so")) return 0;
    g_il2cppBase = info->dlpi_addr;
    for (int i = 0; i < info->dlpi_phnum; i++) {
        const ElfW(Phdr)& ph = info->dlpi_phdr[i];
        if (ph.p_type != PT_DYNAMIC) continue;
        const auto* dyn = reinterpret_cast<const ElfW(Dyn)*>(info->dlpi_addr + ph.p_vaddr);
        CollectSymbolsFromDyn(dyn, info->dlpi_addr, SymMap());
        break;
    }
    return 1;
}

void* g_il2cppHandle = nullptr;
void* LookupIl2CppSymbol(const char* name, void*) {
    if (!name) return nullptr;
    auto& map = SymMap();
    auto it = map.find(name);
    if (it != map.end()) return it->second;
    std::string key(name);
    if (key.rfind("il2cpp_", 0) == 0) {
        auto it2 = map.find(key.substr(7));
        if (it2 != map.end()) return it2->second;
    }
    if (g_il2cppHandle) {
        void* p = dlsym(g_il2cppHandle, name);
        if (p) return p;
    }
    return nullptr;
}

bool ResolveIl2Cpp() {
    SymMap().clear();
    g_il2cppBase = 0;
    dl_iterate_phdr(PhdrCallback, nullptr);
    if (!g_il2cppHandle) {
        g_il2cppHandle = dlopen("libil2cpp.so", RTLD_LAZY | RTLD_NOLOAD);
        if (!g_il2cppHandle) g_il2cppHandle = dlopen("libil2cpp.so", RTLD_LAZY);
    }
    size_t obfuscated = ApplyObfuscatedExports(SymMap());
    Log("il2cpp symbols collected: %zu base=%p handle=%p obfuscated=%zu",
        SymMap().size(), (void*) g_il2cppBase, g_il2cppHandle, obfuscated);
    return !SymMap().empty();
}

} // namespace

extern "C" __attribute__((visibility("default"))) bool IIUniversalStart() {    if (!ResolveIl2Cpp()) {
        Log("failed to locate libil2cpp exports");
        return false;
    }
    if (!UR::InitApi(LookupIl2CppSymbol, nullptr)) return false;
    if (!UR::AttachThread()) {
        Log("failed to attach thread to il2cpp");
        return false;
    }
    if (!UR::InitImages()) {
        Log("no IL2CPP images found yet");
    }
    Log("images=%zu", UR::Images().size());
    if (!U::Init()) {
        Log("U::Init failed");
        return false;
    }
    std::string ver = U::AppString(U::App_get_unityVersion);
    std::string prod = U::AppString(U::App_get_productName);
    Log("Unity version=%s product=%s", ver.c_str(), prod.c_str());
    UM::Start();
    return true;
}

extern "C" __attribute__((visibility("default"))) int IIUniversalIsInitialized() {
    return (UM::g_menu && UM::g_menu->started && UM::g_menu->initialized) ? 1 : 0;
}

extern "C" JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM*, void*) {
    Log("JNI_OnLoad");
    if (!IIUniversalStart()) {
        Log("JNI_OnLoad: initialization failed");
        return JNI_ERR;
    }
    Log("JNI_OnLoad: initialized ok");
    return JNI_VERSION_1_6;
}
