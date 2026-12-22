cmake_minimum_required(VERSION 3.8...3.26)

project("IISQuestMenu")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

macro(SET_OPTION option value)
    set(${option} ${value} CACHE INTERNAL "" FORCE)
endmacro()
SET_OPTION(DOBBY_DEBUG OFF)
SET_OPTION(DOBBY_GENERATE_SHARED OFF)
add_subdirectory(extern/Dobby dobby)

# === PUBLIC INCLUDE DIRECTORIES ===
set(PUBLIC_INCLUDE_DIRS
        extern/BNM-Android/include
        extern/BNM-Android/external/include
)

# === ALL INCLUDE DIRECTORIES ===
set(INCLUDE_DIRS
        extern/BNM-Android/include
        extern/BNM-Android/external/include
        extern/BNM-Android/external
        extern/BNM-Android/external/utf8
        extern/BNM-Android/src/private
        extern/Dobby/include
)

# === BNM STATIC LIBRARY ===
add_library(
        BNM
        STATIC
        extern/BNM-Android/src/Class.cpp
        extern/BNM-Android/src/ClassesManagement.cpp
        extern/BNM-Android/src/Coroutine.cpp
        extern/BNM-Android/src/Defaults.cpp
        extern/BNM-Android/src/Delegates.cpp
        extern/BNM-Android/src/EventBase.cpp
        extern/BNM-Android/src/Exceptions.cpp
        extern/BNM-Android/src/FieldBase.cpp
        extern/BNM-Android/src/Hooks.cpp
        extern/BNM-Android/src/Image.cpp
        extern/BNM-Android/src/Internals.cpp
        extern/BNM-Android/src/Loading.cpp
        extern/BNM-Android/src/MethodBase.cpp
        extern/BNM-Android/src/MonoStructures.cpp
        extern/BNM-Android/src/PropertyBase.cpp
        extern/BNM-Android/src/UnityStructures.cpp
        extern/BNM-Android/src/Utils.cpp
)

target_include_directories(
        BNM
        PUBLIC
        ${INCLUDE_DIRS}
)

set_property(TARGET BNM PROPERTY BNM_INCLUDE_DIRECTORIES ${PUBLIC_INCLUDE_DIRS})

# === MAIN SHARED LIBRARY ===
add_library(${CMAKE_PROJECT_NAME}
        SHARED
        native-lib.cpp
        Include/XRInput.cpp
)

target_include_directories(
        ${CMAKE_PROJECT_NAME}
        PUBLIC
        ${PUBLIC_INCLUDE_DIRS}
        Include
)

target_link_libraries(
        ${CMAKE_PROJECT_NAME}
        PUBLIC
        android
        log
        BNM
        dobby
)

# === UNIVERSAL SHARED LIBRARY (game-agnostic IL2CPP menu) ===
add_library(IIUniversalMenu
        SHARED
        native-universal.cpp
        Include/UnityRuntime.cpp
        Include/UniversalMenuCore.cpp
        Include/UniversalMenuMods.cpp
        Include/UniversalMenuHuge.cpp
        Include/UniversalMenuGameTabs.cpp
        Include/UniversalMenuCoolPlat.cpp
        Include/UniversalMenuTdib.cpp
        Include/UniversalMenuDumb.cpp
        Include/UniversalMenuKord.cpp
        Include/UniversalMenuGuns.cpp
        Include/UniversalMenuCosmetics.cpp
        Include/UniversalMenuStore.cpp
        Include/UniversalMenuProfiles.cpp
        Include/UniversalMenuNetLag.cpp
        Include/UniversalMenuUI.cpp
        Include/UniversalMenuHooks.cpp
        Include/Soundboard.cpp
        Include/stb_vorbis.c
        Include/sam/sam.c
        Include/sam/reciter.c
        Include/sam/render.c
        Include/sam/debug.c
        Include/sam/sam_tts.c
)

# SAM is legacy C with tentative-definition globals and generic symbol names;
# -fcommon merges them and hidden visibility keeps them local to our .so.
set_source_files_properties(
        Include/sam/sam.c
        Include/sam/reciter.c
        Include/sam/render.c
        Include/sam/debug.c
        Include/sam/sam_tts.c
        PROPERTIES COMPILE_OPTIONS "-fcommon;-fvisibility=hidden;-w"
)

target_include_directories(
        IIUniversalMenu
        PUBLIC
        Include
        extern/Dobby/include
)

target_link_libraries(
        IIUniversalMenu
        PUBLIC
        android
        log
        dobby
)

# NDK r26 defaults to 4 KB ELF segment alignment.  Align to 16 KB so the
# library also loads on Android 15+ devices with 16 KB page-size kernels.
if(ANDROID)
    target_link_options(IIUniversalMenu PRIVATE
            "-Wl,-z,max-page-size=16384"
            "-Wl,-z,common-page-size=16384")
    target_link_options(${CMAKE_PROJECT_NAME} PRIVATE
            "-Wl,-z,max-page-size=16384"
            "-Wl,-z,common-page-size=16384")
endif()
