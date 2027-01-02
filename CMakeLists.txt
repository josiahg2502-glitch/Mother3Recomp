cmake_minimum_required(VERSION 3.20)
project(Mother3Recomp C CXX)

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/version.txt" MOTHER3_VERSION LIMIT_COUNT 1)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(GBARECOMP_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/gbarecomp"
    CACHE PATH "Path to this game's gbarecomp worktree")
set(RECOMP_UI_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/recomp-ui"
    CACHE PATH "Path to the shared recomp-ui checkout")
set(GBARECOMP_RUNTIME_UI_ROOT "${RECOMP_UI_ROOT}"
    CACHE PATH "recomp-ui root used by the live GBA runtime adapter")
if(NOT EXISTS "${GBARECOMP_ROOT}/CMakeLists.txt")
    message(FATAL_ERROR
        "GBARECOMP_ROOT is not a gbarecomp checkout:\n"
        "  ${GBARECOMP_ROOT}\n"
        "Configure with -DGBARECOMP_ROOT=<path> if the local worktree link is absent.")
endif()

if(WIN32)
    # Launcher, runtime UI and bezel must share one SDL instance.
    set(GBARECOMP_STATIC_RELEASE OFF CACHE BOOL "Use the bundled shared SDL2 backend" FORCE)
endif()
if(ANDROID)
    set(FETCHCONTENT_UPDATES_DISCONNECTED ON CACHE BOOL "" FORCE)
endif()
if(APPLE)
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST OFF CACHE BOOL "" FORCE)
    add_subdirectory("${GBARECOMP_ROOT}/platform/android/third_party/SDL" sdl2_build EXCLUDE_FROM_ALL)
endif()
add_subdirectory("${GBARECOMP_ROOT}" gbarecomp_build EXCLUDE_FROM_ALL)
# The engine bakes the folder of its source into the program as a fallback for developers. It holds the name of
# whoever built it and leads nowhere on another computer, so a neutral one takes its place.
get_target_property(engine_defines gbarecomp_runtime COMPILE_DEFINITIONS)
if(engine_defines)
    list(TRANSFORM engine_defines REPLACE "^GBARECOMP_SRC_DIR=.*" "GBARECOMP_SRC_DIR=\"gbarecomp\"")
    set_target_properties(gbarecomp_runtime PROPERTIES COMPILE_DEFINITIONS "${engine_defines}")
endif()
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/generated/recompiled.cpp")
    message(FATAL_ERROR
        "Stale monolithic generated/recompiled.cpp found. "
        "Run tools/regen.ps1 with the current gbarecomp worktree.")
endif()
set(MOTHER3_GENERATED_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/generated" CACHE PATH "Private regenerated cart sources")
file(GLOB GAME_GENERATED_SOURCES CONFIGURE_DEPENDS
    "${MOTHER3_GENERATED_ROOT}/*.c"
    "${MOTHER3_GENERATED_ROOT}/*.cpp")

if(NOT EXISTS "${MOTHER3_GENERATED_ROOT}/dispatch_table.cpp")
    list(APPEND GAME_GENERATED_SOURCES src/empty_dispatch_table.cpp)
endif()

set(MOTHER3_SOURCES
    src/main.cpp
    src/mother3_runtime_hooks.cpp
    src/m3_assets.cpp
    src/m3_launcher.cpp
    src/m3_settings.cpp
    src/m3_setup.cpp
    src/m3_smooth.cpp
    src/m3_prompts.cpp
    src/m3_letters.cpp
    src/m3_languages.cpp
    src/m3_bezel.cpp
    src/m3_combo.cpp
    src/m3_comfort.cpp
    src/m3_mods.cpp
    src/m3_widescreen.cpp
    src/m3_mouse.cpp
    src/m3_devwarp.cpp
    src/m3_effects.cpp
    src/m3_paths.cpp
    src/m3_presence.cpp
    src/m3_discord_auth.cpp
    src/m3_updater.cpp
    src/m3_update_install.cpp
    src/m3_update_panel.cpp
    src/m3_quick.cpp
    src/m3_native.cpp
    src/m3_page.cpp
    src/m3_page_trace.cpp
    src/m3_bonus.cpp
    src/m3_music.cpp
    src/m3_gallery.cpp
    src/m3_rush.cpp
    src/m3_theater.cpp
    src/m3_log.cpp
    src/m3_ease.cpp
    src/m3_handy.cpp
    src/m3_recap.cpp
    src/m3_rumble.cpp
    src/m3_hdr.cpp
    ${GAME_GENERATED_SOURCES})
if(ANDROID)
    # android/ builds this through gbarecomp's Android shell, which loads libmain.so.
    set(MOTHER3_TARGET main)
    add_library(main SHARED ${MOTHER3_SOURCES})
else()
    set(MOTHER3_TARGET Mother3Recomp)
    add_executable(Mother3Recomp ${MOTHER3_SOURCES})
    if(WIN32)
        target_sources(Mother3Recomp PRIVATE src/m3_hd2d.cpp src/m3_switch.cpp src/m3_ambience.cpp src/m3_photo.cpp src/m3_making.cpp)
        target_link_libraries(Mother3Recomp PRIVATE opengl32)  # 3D field view
        # The engine's last step on the game's sound goes through main.cpp, for m3_ambience.
        target_link_options(Mother3Recomp PRIVATE "-Wl,--wrap=gba_mod_audio_mix_stereo_at_rate")
    endif()
endif()
if(IOS)
    target_link_libraries(${MOTHER3_TARGET} PRIVATE SDL2::SDL2main)
    set_target_properties(${MOTHER3_TARGET} PROPERTIES
        MACOSX_BUNDLE_BUNDLE_NAME "Mother3Recomp"
        MACOSX_BUNDLE_GUI_IDENTIFIER "com.ylports.mother3recomp"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${MOTHER3_VERSION}"
        MACOSX_BUNDLE_BUNDLE_VERSION "1"
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/cmake/Mother3iOSInfo.plist"
        XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED "YES"
        XCODE_ATTRIBUTE_CODE_SIGN_STYLE "Automatic"
        XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY "Apple Development"
    )
    add_custom_command(TARGET ${MOTHER3_TARGET} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_BUNDLE_CONTENT_DIR:${MOTHER3_TARGET}>/payload/fonts"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/android/app/src/main/res/font/pixelify_sans.ttf"
            "${CMAKE_CURRENT_SOURCE_DIR}/android/app/src/main/res/raw/pixelify_sans_ofl.txt"
            "$<TARGET_BUNDLE_CONTENT_DIR:${MOTHER3_TARGET}>/payload/fonts/"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/ios_payload" "$<TARGET_BUNDLE_CONTENT_DIR:${MOTHER3_TARGET}>"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/assets" "$<TARGET_BUNDLE_CONTENT_DIR:${MOTHER3_TARGET}>/assets"
    )
endif()

if(EXISTS "${MOTHER3_GENERATED_ROOT}/native_spans.cpp")
    set_source_files_properties(src/m3_native.cpp PROPERTIES COMPILE_DEFINITIONS MOTHER3_NATIVE_SPANS)
endif()

# A native game corpus without the recompiled BIOS runs the IRQ/SWI handlers on
# the interpreter bridge, which breaks audio pacing on every platform. Fail the
# game target only, so gba_recompile can still be built to generate the BIOS.
if(EXISTS "${MOTHER3_GENERATED_ROOT}/dispatch_table.cpp" AND
   NOT EXISTS "${GBARECOMP_ROOT}/src/runtime/generated_bios/bios_recompiled.cpp")
    add_custom_target(mother3_require_native_bios
        COMMAND "${CMAKE_COMMAND}" -E echo
            "Recompiled BIOS missing. Run: gba_recompile --bios <gba_bios.bin> --config gbarecomp/bios/gba_bios.toml --out gbarecomp/src/runtime/generated_bios, then re-run cmake."
        COMMAND "${CMAKE_COMMAND}" -E false)
    add_dependencies(${MOTHER3_TARGET} mother3_require_native_bios)
endif()

# Embed only the HQ mixer code; the ROM itself is patched in memory after the
# user's selected language patch has been applied.
set(HQ_MIXER_BIN "${CMAKE_CURRENT_SOURCE_DIR}/mods/High-Quality Sound Mixing/source/m4a_hq_mixer_no_fix.bin")
if(NOT EXISTS "${HQ_MIXER_BIN}")
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    execute_process(
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/extract_hq_mixer.py"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        RESULT_VARIABLE _hq_res
    )
    if(NOT _hq_res EQUAL 0)
        message(FATAL_ERROR "Failed to extract ${HQ_MIXER_BIN}")
    endif()
endif()
file(READ "${HQ_MIXER_BIN}" HQ_AUDIO_MIXER_HEX HEX)
string(REGEX REPLACE "(..)" "0x\\1," HQ_AUDIO_MIXER_BYTES "${HQ_AUDIO_MIXER_HEX}")
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/generated/hq_audio_mixer_data.h"
    "#pragma once\n#include <cstdint>\nstatic constexpr std::uint8_t kHqAudioMixer[] = {${HQ_AUDIO_MIXER_BYTES}};\n")
target_include_directories(${MOTHER3_TARGET} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")

set(GAME_RECOMPILED_SOURCES ${GAME_GENERATED_SOURCES})
list(FILTER GAME_RECOMPILED_SOURCES INCLUDE REGEX
    "/recompiled_[0-9]+\\.cpp$")
option(MOTHER3_OPTIMIZE_GUEST "Build generated guest code with the playtester branch's O2 optimizations" OFF)
if(GAME_RECOMPILED_SOURCES)
    set(guest_opt O1)
    if(MOTHER3_OPTIMIZE_GUEST)
        set(guest_opt O2)
    endif()
    if(MSVC)
        set_source_files_properties(${GAME_RECOMPILED_SOURCES} PROPERTIES
            COMPILE_OPTIONS "/${guest_opt};/EHs-c-;/GR-")
    else()
        set_source_files_properties(${GAME_RECOMPILED_SOURCES} PROPERTIES
            COMPILE_OPTIONS "-${guest_opt};-g0;-fno-exceptions;-fno-rtti;-fno-strict-aliasing;-fno-math-errno")
    endif()
endif()

target_include_directories(${MOTHER3_TARGET} PRIVATE
    "${GBARECOMP_ROOT}/src/armv4t"
    "${GBARECOMP_ROOT}/src/gba"
    "${GBARECOMP_ROOT}/src/runtime"
    "${GBARECOMP_ROOT}/src/debug")

# Apple's linker resolves cyclic archive references on its own and rejects
# the GNU group flags.
if(APPLE)
    target_link_libraries(${MOTHER3_TARGET} PRIVATE
        gbarecomp_runtime
        gbarecomp_debug
        gbarecomp_gba
        gbarecomp_armv4t)
else()
    if(WIN32)
    target_link_libraries(${MOTHER3_TARGET} PRIVATE winhttp ws2_32 bcrypt crypt32 shell32)
endif()
target_link_libraries(${MOTHER3_TARGET} PRIVATE
        "-Wl,--start-group"
        gbarecomp_runtime
        gbarecomp_debug
        gbarecomp_gba
        gbarecomp_armv4t
        "-Wl,--end-group")
endif()

# RetroAchievements (softcore) for Android: rcheevos checked out at
# third_party/rcheevos by tools/setup_deps.py (pinned in dependencies.lock.json).
set(RCHEEVOS_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/third_party/rcheevos"
    CACHE PATH "Path to the rcheevos checkout")
option(MOTHER3_RETROACHIEVEMENTS "Android: RetroAchievements support" ON)
if(ANDROID AND MOTHER3_RETROACHIEVEMENTS)
    if(EXISTS "${RCHEEVOS_ROOT}/include/rc_client.h")
        file(GLOB RCHEEVOS_SOURCES CONFIGURE_DEPENDS
            "${RCHEEVOS_ROOT}/src/rcheevos/*.c"
            "${RCHEEVOS_ROOT}/src/rapi/*.c")
        list(APPEND RCHEEVOS_SOURCES
            "${RCHEEVOS_ROOT}/src/rc_client.c"
            "${RCHEEVOS_ROOT}/src/rc_compat.c"
            "${RCHEEVOS_ROOT}/src/rc_util.c"
            "${RCHEEVOS_ROOT}/src/rc_version.c"
            "${RCHEEVOS_ROOT}/src/rhash/md5.c")
        add_library(rcheevos STATIC ${RCHEEVOS_SOURCES})
        target_include_directories(rcheevos
            PUBLIC "${RCHEEVOS_ROOT}/include" "${RCHEEVOS_ROOT}/src/rhash"
            PRIVATE "${RCHEEVOS_ROOT}/src")
        set_target_properties(rcheevos PROPERTIES
            C_STANDARD 99 POSITION_INDEPENDENT_CODE ON)
        target_sources(${MOTHER3_TARGET} PRIVATE src/retroachievements.cpp)
        target_link_libraries(${MOTHER3_TARGET} PRIVATE rcheevos)
        target_compile_definitions(${MOTHER3_TARGET} PRIVATE
            MOTHER3_VERSION="${MOTHER3_VERSION}"
            MOTHER3_RETROACHIEVEMENTS=1
            MOTHER3_ROM_FILE="roms/mother3_en_v13.gba")
    else()
        message(WARNING "rcheevos not found at ${RCHEEVOS_ROOT}; "
            "building without RetroAchievements (run tools/setup_deps.py).")
    endif()
endif()

option(MOTHER3_TUNE_RG556 "Anbernic RG556 preset: OpenSL ES, smaller audio cushion, big cores" OFF)
if(MOTHER3_TUNE_RG556)
    target_compile_definitions(${MOTHER3_TARGET} PRIVATE MOTHER3_TUNE_RG556)
endif()

target_compile_definitions(${MOTHER3_TARGET} PRIVATE
    GBARECOMP_DEFAULT_DEBUG_PORT=19893
    GBARECOMP_WINDOW_TITLE="Mother3Recomp"
    GBARECOMP_DEFAULT_GAME_CONFIG="game.toml")

option(GBAGAME_RECOMP_UI "Build the recomp-ui launcher and in-game menu" ON)
if(GBAGAME_RECOMP_UI)
    if(NOT EXISTS "${RECOMP_UI_ROOT}/recomp_ui.cmake")
        message(FATAL_ERROR
            "recomp-ui is not available at ${RECOMP_UI_ROOT}. "
            "Run git submodule update --init --recursive or configure with "
            "-DRECOMP_UI_ROOT=<path>.")
    endif()
    include("${RECOMP_UI_ROOT}/recomp_ui.cmake")
    add_library(game_launcher_ui STATIC src/game_launcher_boot.cpp)
    target_include_directories(game_launcher_ui PRIVATE
        "${GBARECOMP_ROOT}/src/runtime"
        "${GBARECOMP_ROOT}/src/gba"
        src)
    recomp_target_launcher_ui(game_launcher_ui CONSOLE gba)
    if(ANDROID)
        # Linked into libmain.so; the Android shell already defines SDL2::SDL2.
        set_target_properties(game_launcher_ui PROPERTIES POSITION_INDEPENDENT_CODE ON)
    elseif(TARGET SDL2::SDL2)
        # Linked against bundled SDL2 source target (macOS / iOS)
    else()
        find_package(SDL2 REQUIRED)
    endif()
    target_link_libraries(game_launcher_ui PUBLIC SDL2::SDL2)
    target_link_libraries(${MOTHER3_TARGET} PRIVATE game_launcher_ui)
    set_property(SOURCE src/main.cpp APPEND PROPERTY
        COMPILE_DEFINITIONS GBAGAME_RECOMP_UI)
    # The game-owned launcher writes gamepad binds through recomp-ui's input.ini store.
    set_property(SOURCE src/m3_launcher.cpp src/m3_prompts.cpp src/m3_mods.cpp src/m3_setup.cpp APPEND PROPERTY
        COMPILE_DEFINITIONS GBAGAME_RECOMP_UI)
    target_include_directories(${MOTHER3_TARGET} PRIVATE
        "${RECOMP_UI_ROOT}/src/common" "${RECOMP_UI_ROOT}/src/consoles/gba")
endif()

if(MSVC)
    target_link_options(${MOTHER3_TARGET} PRIVATE /STACK:268435456)
elseif(MINGW OR WIN32)
    target_link_options(${MOTHER3_TARGET} PRIVATE -Wl,--stack,268435456)
endif()

if(WIN32)
    enable_language(RC)
    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/mother3_icon.rc"
        "1 ICON \"${CMAKE_CURRENT_SOURCE_DIR}/Mother 3.ico\"\n"
        "1 24 \"${CMAKE_CURRENT_SOURCE_DIR}/src/mother3.manifest\"\n")
    target_sources(${MOTHER3_TARGET} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/mother3_icon.rc")
    add_library(mother3_bezel SHARED interposer/mother3_bezel.c)
    set_target_properties(mother3_bezel PROPERTIES PREFIX "")
    target_include_directories(mother3_bezel PRIVATE
        "${GBARECOMP_ROOT}/platform/android/third_party/SDL/include"
        "${GBARECOMP_ROOT}/platform/android/third_party/SDL/src/dynapi")
    add_dependencies(${MOTHER3_TARGET} mother3_bezel)
endif()

# The shaders of the HD view are compiled to SPIR-V here, not while playing.
if(WIN32)
    find_program(GLSLANG_VALIDATOR NAMES glslangValidator glslang)
    if(GLSLANG_VALIDATOR AND NOT CMAKE_CROSSCOMPILING AND TARGET SDL2::SDL2)
        add_executable(hd_shader_pack tools/shaders/pack.cpp)
        target_include_directories(hd_shader_pack PRIVATE src/hd2d
            $<TARGET_PROPERTY:SDL2::SDL2,INTERFACE_INCLUDE_DIRECTORIES>)
        if(MINGW)
            target_link_options(hd_shader_pack PRIVATE -static)
        endif()
        set(HD_SHADERS "${CMAKE_CURRENT_BINARY_DIR}/hd_shaders.inc")
        add_custom_command(OUTPUT "${HD_SHADERS}"
            COMMAND hd_shader_pack "${GLSLANG_VALIDATOR}" "${CMAKE_CURRENT_BINARY_DIR}/hd_shaders" "${HD_SHADERS}"
            DEPENDS hd_shader_pack VERBATIM)
        target_sources(${MOTHER3_TARGET} PRIVATE "${HD_SHADERS}")
        set_property(SOURCE src/m3_hd2d.cpp APPEND PROPERTY
            COMPILE_DEFINITIONS "M3_HD_SHADERS=\"${HD_SHADERS}\"")
        set_property(SOURCE src/m3_hd2d.cpp APPEND PROPERTY OBJECT_DEPENDS "${HD_SHADERS}")
    else()
        message(WARNING "glslangValidator not found or cross-compiling: the HD shaders will be compiled when the game starts")
    endif()
endif()

# So is the one that hands the finished picture to an HDR display.
if(WIN32 AND NOT CMAKE_CROSSCOMPILING AND TARGET SDL2::SDL2)
    add_executable(hdr_shader_pack tools/shaders/hdr.cpp)
    target_link_libraries(hdr_shader_pack PRIVATE d3dcompiler_47)
    if(MINGW)
        target_link_options(hdr_shader_pack PRIVATE -static)
    endif()
    set(HDR_SHADERS "${CMAKE_CURRENT_BINARY_DIR}/hdr_shaders.inc")
    add_custom_command(OUTPUT "${HDR_SHADERS}"
        COMMAND hdr_shader_pack "${CMAKE_CURRENT_SOURCE_DIR}/src/m3_hdr.hlsl" "${HDR_SHADERS}"
        DEPENDS hdr_shader_pack src/m3_hdr.hlsl VERBATIM)
    target_sources(${MOTHER3_TARGET} PRIVATE "${HDR_SHADERS}")
    target_link_libraries(${MOTHER3_TARGET} PRIVATE d3d11 dxgi dcomp)
    set_property(SOURCE src/m3_hdr.cpp APPEND PROPERTY COMPILE_DEFINITIONS "M3_HDR_SHADERS=\"${HDR_SHADERS}\"")
    set_property(SOURCE src/m3_hdr.cpp APPEND PROPERTY OBJECT_DEPENDS "${HDR_SHADERS}")
endif()

set_property(SOURCE src/m3_updater.cpp APPEND PROPERTY COMPILE_DEFINITIONS "MOTHER3_VERSION=\"${MOTHER3_VERSION}\"")

include(CTest)
if(BUILD_TESTING AND GBAGAME_RECOMP_UI AND NOT ANDROID)
    add_executable(m3_paths_test tests/m3_paths_test.cpp src/m3_paths.cpp)
    target_include_directories(m3_paths_test PRIVATE src)
    target_compile_options(m3_paths_test PRIVATE -UNDEBUG)
    add_test(NAME m3_paths_test COMMAND m3_paths_test)
    if(WIN32)
        add_executable(m3_update_test tests/m3_update_test.cpp src/m3_updater.cpp src/m3_update_install.cpp)
        target_include_directories(m3_update_test PRIVATE src "${GBARECOMP_ROOT}/src/runtime")
        target_compile_options(m3_update_test PRIVATE -UNDEBUG)
        target_link_libraries(m3_update_test PRIVATE winhttp bcrypt)
        add_test(NAME m3_update_test COMMAND m3_update_test)
    endif()
    add_executable(host_menu_test tests/host_menu_test.cpp
        "${GBARECOMP_ROOT}/tools/bios_smoke/dispatch_stub.cpp")
    target_link_gbarecomp_runtime_stack(host_menu_test)
    target_link_libraries(host_menu_test PRIVATE game_launcher_ui)
    target_compile_options(host_menu_test PRIVATE -UNDEBUG)
    add_test(NAME host_menu_test COMMAND host_menu_test)
    set_tests_properties(host_menu_test PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy")
endif()

if(BUILD_TESTING AND NOT ANDROID)
    add_executable(m3_combo_test tests/m3_combo_test.cpp src/m3_combo.cpp
        "${GBARECOMP_ROOT}/src/runtime/mod_function_hooks.cpp")
    target_include_directories(m3_combo_test PRIVATE src
        "${GBARECOMP_ROOT}/src/armv4t" "${GBARECOMP_ROOT}/src/runtime" "${GBARECOMP_ROOT}/src/gba")
    add_test(NAME m3_combo_test COMMAND m3_combo_test)
    add_executable(m3_page_test tests/m3_page_test.cpp src/m3_page.cpp src/m3_theater.cpp src/m3_gallery.cpp src/m3_bonus.cpp)
    if(WIN32)
        target_sources(m3_page_test PRIVATE src/m3_making.cpp src/m3_photo.cpp)
    endif()
    target_include_directories(m3_page_test PRIVATE src "${GBARECOMP_ROOT}/src/debug"
        "${GBARECOMP_ROOT}/src/armv4t" "${GBARECOMP_ROOT}/src/runtime" "${GBARECOMP_ROOT}/src/gba")
    add_test(NAME m3_page_test COMMAND m3_page_test)
    add_executable(m3_combo_score_test tests/m3_combo_score_test.cpp)
    add_test(NAME m3_combo_score_test COMMAND m3_combo_score_test)
    add_executable(m3_rush_test tests/m3_rush_test.cpp)
    add_test(NAME m3_rush_test COMMAND m3_rush_test)
    add_executable(m3_languages_test tests/m3_languages_test.cpp src/m3_languages.cpp)
    target_include_directories(m3_languages_test PRIVATE src)
    add_test(NAME m3_languages_test COMMAND m3_languages_test)
    add_executable(m3_words_test tests/m3_words_test.cpp)
    add_test(NAME m3_words_test COMMAND m3_words_test)
    if(TARGET SDL2::SDL2)
        add_executable(m3_ease_test tests/m3_ease_test.cpp src/m3_ease.cpp)
        target_include_directories(m3_ease_test PRIVATE src "${GBARECOMP_ROOT}/src/runtime")
        target_link_libraries(m3_ease_test PRIVATE SDL2::SDL2)
        add_test(NAME m3_ease_test COMMAND m3_ease_test)
        add_executable(m3_objpos_test tests/m3_objpos_test.cpp)
        add_test(NAME m3_objpos_test COMMAND m3_objpos_test)
    endif()
    add_executable(m3_handy_test tests/m3_handy_test.cpp src/m3_handy.cpp)
    target_include_directories(m3_handy_test PRIVATE src "${GBARECOMP_ROOT}/src/armv4t" "${GBARECOMP_ROOT}/src/runtime")
    add_test(NAME m3_handy_test COMMAND m3_handy_test)
    add_executable(m3_pack_test tests/m3_pack_test.cpp)
    target_include_directories(m3_pack_test PRIVATE src)
    add_test(NAME m3_pack_test COMMAND m3_pack_test)
    add_executable(m3_quick_test tests/m3_quick_test.cpp src/m3_quick.cpp)
    target_include_directories(m3_quick_test PRIVATE src "${GBARECOMP_ROOT}/src/armv4t")
    add_test(NAME m3_quick_test COMMAND m3_quick_test)
endif()

if(WIN32 AND BUILD_TESTING)
    add_executable(hd_battle_test tests/hd2d/battle_check.cpp)
    target_include_directories(hd_battle_test PRIVATE src/hd2d)
    add_test(NAME hd_battle_test COMMAND hd_battle_test)
    add_executable(hd_frame_test tests/hd2d/frame_check.cpp)
    target_include_directories(hd_frame_test PRIVATE src/hd2d)
    add_test(NAME hd_frame_test COMMAND hd_frame_test)
    set_tests_properties(hd_frame_test PROPERTIES TIMEOUT 15)
    # This longer check takes the player's ROM path as its first argument.
    add_executable(hd_dialogue_check EXCLUDE_FROM_ALL tests/hd2d/dialogue_check.cpp)
    target_include_directories(hd_dialogue_check PRIVATE src/hd2d)
endif()

if(WIN32 AND BUILD_TESTING AND TARGET SDL2::SDL2)
    add_executable(m3_mouse_test tests/m3_mouse_test.cpp src/m3_mouse.cpp)
    target_include_directories(m3_mouse_test PRIVATE src
        "${GBARECOMP_ROOT}/src/armv4t" "${GBARECOMP_ROOT}/src/runtime" "${GBARECOMP_ROOT}/src/gba")
    target_compile_definitions(m3_mouse_test PRIVATE SDL_GetMouseState=FakeMouseState)
    target_link_libraries(m3_mouse_test PRIVATE SDL2::SDL2)
    add_test(NAME m3_mouse_test COMMAND m3_mouse_test)

    add_executable(m3_switch_test tests/m3_switch_test.cpp src/m3_switch.cpp)
    target_include_directories(m3_switch_test PRIVATE src)
    target_compile_definitions(m3_switch_test PRIVATE SDL_MAIN_HANDLED)
    target_link_libraries(m3_switch_test PRIVATE SDL2::SDL2)
    add_test(NAME m3_switch_test COMMAND m3_switch_test)

    add_executable(m3_chapter_test tests/m3_chapter_test.cpp)
    target_include_directories(m3_chapter_test PRIVATE src src/hd2d)
    add_test(NAME m3_chapter_test COMMAND m3_chapter_test)

    add_executable(m3_ambience_test tests/m3_ambience_test.cpp src/m3_ambience.cpp)
    target_include_directories(m3_ambience_test PRIVATE src)
    add_test(NAME m3_ambience_test COMMAND m3_ambience_test)

    add_executable(m3_rumble_test tests/m3_rumble_test.cpp src/m3_rumble.cpp)
    target_include_directories(m3_rumble_test PRIVATE src "${GBARECOMP_ROOT}/src/armv4t")
    target_compile_definitions(m3_rumble_test PRIVATE SDL_MAIN_HANDLED
        SDL_NumJoysticks=FakeNumJoysticks SDL_JoystickGetDeviceInstanceID=FakeInstance
        SDL_GameControllerFromInstanceID=FakeFromInstance SDL_GameControllerRumble=FakeRumble)
    target_link_libraries(m3_rumble_test PRIVATE SDL2::SDL2)
    add_test(NAME m3_rumble_test COMMAND m3_rumble_test)

    add_executable(sdl_hook_test tests/sdl_hook_test.c)
    target_link_libraries(sdl_hook_test PRIVATE SDL2::SDL2)
    target_compile_options(sdl_hook_test PRIVATE -UNDEBUG)
    add_dependencies(sdl_hook_test mother3_bezel)
    add_test(NAME sdl_hook_test COMMAND sdl_hook_test)
    set_tests_properties(sdl_hook_test PROPERTIES ENVIRONMENT
        "SDL_DYNAMIC_API=$<TARGET_FILE:mother3_bezel>;SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy")
endif()
