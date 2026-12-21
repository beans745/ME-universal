#include <jni.h>

#include <android/log.h>
#include <dlfcn.h>
#include <elf.h>
#include <link.h>
#include <cstring>
#include <exception>
#include <string>
#include <unordered_map>

#include <XRInput.hpp>
#include <BNMIncludes.hpp>
#include <BNMResolve.hpp>

#include "IIMenu.hpp"

using namespace BNM;

#define IIMENU_LOG_TAG "IIMenuPort"
#define IIMENU_LOGI(...) __android_log_print(ANDROID_LOG_INFO, IIMENU_LOG_TAG, __VA_ARGS__)
#define IIMENU_LOGE(...) __android_log_print(ANDROID_LOG_ERROR, IIMENU_LOG_TAG, __VA_ARGS__)

static void (*g_original)(void*) = nullptr;

static void NewPlayerUpdate(void* instance)
{
    if (g_original)
        g_original(instance);

    static int calls = 0;
    ++calls;
    if (calls == 1)
        IIMENU_LOGI("player hook fired");
    else if (calls % 3600 == 0)
        IIMENU_LOGI("player hook calls=%d", calls);

    try
    {
        IIMenu::OnUpdate();
    }
    catch (const std::exception& e)
    {
        static int errs = 0;
        if (++errs <= 5)
            IIMENU_LOGE("OnUpdate std::exception: %s", e.what());
    }
    catch (...)
    {
        static int errs = 0;
        if (++errs <= 5)
            IIMENU_LOGE("OnUpdate unknown exception");
    }
}

static void OnLoaded()
{
    IIMENU_LOGI("BNM loaded, setting up hooks");
    Class fgPlayer(
            BNM_OBFUSCATE("FearingGorilla.Locomotion"),
            BNM_OBFUSCATE("Player"),
            Image(BNM_OBFUSCATE("Assembly-CSharp.dll"))
    );
    IIMENU_LOGI("FearingGorilla Player valid=%d ptr=%p", fgPlayer.IsValid() ? 1 : 0, fgPlayer._data);

    if (!fgPlayer.IsValid())
    {
        IIMENU_LOGE("player class not found");
        return;
    }

    auto method = fgPlayer.GetMethod(BNM_OBFUSCATE("LateUpdate"));
    const char* hookedName = "LateUpdate";
    if (!method.IsValid())
    {
        method = fgPlayer.GetMethod(BNM_OBFUSCATE("Update"));
        hookedName = "Update";
    }

    if (method.IsValid())
    {
        bool ok = InvokeHook(method, NewPlayerUpdate, g_original);
        IIMENU_LOGI("hook %s ok=%d orig=%p", hookedName, ok ? 1 : 0, (void*) g_original);
    }
    else
        IIMENU_LOGE("player update method not found");
}

/*
 * The game protects libil2cpp.so by renaming many exported il2cpp_* API functions
 * to "<6 random chars>_<canonical suffix without il2cpp_>" (e.g. il2cpp_domain_get
 * becomes "ThlSnt_domain_get"). BNM's default finder uses dlsym() with the canonical
 * names, so it cannot resolve those exports. We parse the loaded libil2cpp.so dynamic
 * symbol table once and translate the canonical names back.
 */
static std::unordered_map<std::string, void*>& Il2CppApiMap()
{
    static std::unordered_map<std::string, void*> map;
    return map;
}

static uintptr_t g_il2cppBase = 0;

static uintptr_t FixDynamicPtr(uintptr_t base, uintptr_t value)
{
    if (value == 0)
        return 0;
    // Pointer tags in the dynamic section are relocated by the linker on Android,
    // but handle unrelocated values too just in case.
    if (value < base)
        return base + value;
    return value;
}

static int CollectIl2CppSymbols(struct dl_phdr_info* info, size_t, void*)
{
    const char* name = info->dlpi_name ? info->dlpi_name : "";
    if (!strstr(name, "libil2cpp.so"))
        return 0;

    g_il2cppBase = info->dlpi_addr;

    for (int i = 0; i < info->dlpi_phnum; i++)
    {
        const ElfW(Phdr)& phdr = info->dlpi_phdr[i];
        if (phdr.p_type != PT_DYNAMIC)
            continue;

        auto* dyn = reinterpret_cast<const ElfW(Dyn)*>(info->dlpi_addr + phdr.p_vaddr);
        uintptr_t symtab = 0, strtab = 0, hash = 0;
        for (; dyn->d_tag != DT_NULL; dyn++)
        {
            switch (dyn->d_tag)
            {
                case DT_SYMTAB: symtab = dyn->d_un.d_ptr; break;
                case DT_STRTAB: strtab = dyn->d_un.d_ptr; break;
                case DT_HASH:   hash = dyn->d_un.d_ptr; break;
                default: break;
            }
        }

        symtab = FixDynamicPtr(g_il2cppBase, symtab);
        strtab = FixDynamicPtr(g_il2cppBase, strtab);
        hash = FixDynamicPtr(g_il2cppBase, hash);
        if (!symtab || !strtab || !hash)
            break;

        const auto* syms = reinterpret_cast<const ElfW(Sym)*>(symtab);
        const uint32_t symbolCount = *reinterpret_cast<const uint32_t*>(hash + 4);

        auto& map = Il2CppApiMap();
        for (uint32_t idx = 0; idx < symbolCount; idx++)
        {
            const ElfW(Sym)& sym = syms[idx];
            if (sym.st_shndx == SHN_UNDEF || sym.st_value == 0 || sym.st_name == 0)
                continue;

            const char* symName = reinterpret_cast<const char*>(strtab + sym.st_name);
            std::string fullName(symName);
            void* addr = reinterpret_cast<void*>(g_il2cppBase + sym.st_value);

            if (fullName.rfind("il2cpp_", 0) == 0)
            {
                map[fullName] = addr;
            }
            else if (fullName.size() > 7 && fullName[6] == '_')
            {
                // "<XXXXXX>_<suffix>" -> "il2cpp_<suffix>"
                map["il2cpp_" + fullName.substr(7)] = addr;
            }
        }
        break;
    }
    return 1;
}

static void* Il2CppMethodFinder(const char* name, void* userData)
{
    auto* fallbackHandle = static_cast<void**>(userData);
    auto& map = Il2CppApiMap();
    auto it = map.find(name);
    if (it != map.end())
        return it->second;
    if (fallbackHandle && *fallbackHandle)
        return dlsym(*fallbackHandle, name);
    return nullptr;
}

static void* g_il2cppHandle = nullptr;

extern "C" JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, [[maybe_unused]] void* reserved)
{
    JNIEnv* env = nullptr;

    if (!vm)
        return JNI_ERR;

    if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK)
    {
        // Can happen when JNI_OnLoad is invoked manually from a non-Java thread;
        // env is not required by this library.
        IIMENU_LOGI("vm->GetEnv failed, continuing");
    }

    g_il2cppHandle = dlopen("libil2cpp.so", RTLD_LAZY | RTLD_NOLOAD);
    if (!g_il2cppHandle)
        g_il2cppHandle = dlopen("libil2cpp.so", RTLD_LAZY);

    IIMENU_LOGI("libil2cpp handle: %p", g_il2cppHandle);

    dl_iterate_phdr(CollectIl2CppSymbols, nullptr);
    IIMENU_LOGI("resolved il2cpp API symbols: %zu (base %p)", Il2CppApiMap().size(), (void*) g_il2cppBase);

    if (Il2CppApiMap().empty())
    {
        IIMENU_LOGE("failed to resolve il2cpp exports");
        return JNI_ERR;
    }

    BNM::Loading::AddOnLoadedEvent(OnLoaded);
    BNM::Loading::SetMethodFinder(Il2CppMethodFinder, nullptr);

    auto domainGet = reinterpret_cast<void* (*)()>(Il2CppMethodFinder("il2cpp_domain_get", nullptr));
    auto threadAttach = reinterpret_cast<void* (*)(void*)>(Il2CppMethodFinder("il2cpp_thread_attach", nullptr));
    if (!domainGet || !threadAttach)
    {
        IIMENU_LOGE("failed to resolve il2cpp_domain_get / il2cpp_thread_attach");
        return JNI_ERR;
    }

    void* domain = domainGet();
    void* thread = threadAttach(domain);
    IIMENU_LOGI("attached to il2cpp domain=%p thread=%p", domain, thread);

    BNM::Loading::TrySetupByUsersFinder();
    IIMENU_LOGI("TrySetupByUsersFinder returned");

    return JNI_VERSION_1_6;
}
