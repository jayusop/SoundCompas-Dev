cmake_minimum_required(VERSION 3.22)

# ==================================================================================================
#  SoundCompas - 64-part GS / GM2 sound module (SC-8850 compatible MIDI implementation)
#
#  macOS (Xcode generator) configurations:
#     Debug         -> this Mac's CPU only (development)
#     AppleSilicon  -> arm64           release
#     Intel         -> x86_64          release
#     Universal     -> arm64 + x86_64  release (one binary for both)
#  Windows (Visual Studio generator): Release / Debug, x64 or ARM64 (-A x64 | -A ARM64)
#  Other generators (Ninja/Make on macOS): SOUNDCOMPAS_ARCH = arm64 | x86_64 | universal | native
# ==================================================================================================
set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Minimum macOS version")
set(SC_RELEASE_CONFIGS AppleSilicon Intel Universal)

if(APPLE OR CMAKE_HOST_APPLE)
    execute_process(COMMAND uname -m OUTPUT_VARIABLE SC_HOST_ARCH OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(SC_HOST_ARCH STREQUAL "x86_64")
        execute_process(COMMAND sysctl -n hw.optional.arm64 OUTPUT_VARIABLE _arm OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
        if(_arm STREQUAL "1")
            set(SC_HOST_ARCH "arm64") # Terminal running under Rosetta on Apple Silicon
        endif()
    endif()
endif()

if(CMAKE_GENERATOR STREQUAL "Xcode")
    # Xcode's "Clean Build Folder" refuses to delete folders it did not create ("Could not delete ... because
    # it was not created by the build system"). Mark CMake's intermediate and output folders as deletable.
    foreach(_dir "${CMAKE_BINARY_DIR}/build" "${CMAKE_BINARY_DIR}/SoundCompas_artefacts")
        file(MAKE_DIRECTORY "${_dir}")
        execute_process(COMMAND xattr -w com.apple.xcode.CreatedByBuildSystem true "${_dir}" ERROR_QUIET)
    endforeach()
    set(CMAKE_CONFIGURATION_TYPES "Debug;AppleSilicon;Intel;Universal" CACHE STRING "Build configurations" FORCE)
    set(CMAKE_OSX_ARCHITECTURES "" CACHE STRING "Set per configuration" FORCE)
    set("CMAKE_XCODE_ATTRIBUTE_ARCHS[variant=Debug]" "${SC_HOST_ARCH}")
    set("CMAKE_XCODE_ATTRIBUTE_ARCHS[variant=AppleSilicon]" "arm64")
    set("CMAKE_XCODE_ATTRIBUTE_ARCHS[variant=Intel]" "x86_64")
    set("CMAKE_XCODE_ATTRIBUTE_ARCHS[variant=Universal]" "arm64 x86_64")
    set(CMAKE_XCODE_ATTRIBUTE_ONLY_ACTIVE_ARCH "NO")
elseif(CMAKE_HOST_APPLE)
    set(SOUNDCOMPAS_ARCH "native" CACHE STRING "Target CPU for non-Xcode macOS builds: arm64, x86_64, universal or native")
    set_property(CACHE SOUNDCOMPAS_ARCH PROPERTY STRINGS arm64 x86_64 universal native)
    if(SOUNDCOMPAS_ARCH STREQUAL "native")
        set(CMAKE_OSX_ARCHITECTURES "${SC_HOST_ARCH}" CACHE STRING "Target architecture" FORCE)
    elseif(SOUNDCOMPAS_ARCH STREQUAL "universal")
        set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Target architecture" FORCE)
    elseif(SOUNDCOMPAS_ARCH STREQUAL "arm64" OR SOUNDCOMPAS_ARCH STREQUAL "x86_64")
        set(CMAKE_OSX_ARCHITECTURES "${SOUNDCOMPAS_ARCH}" CACHE STRING "Target architecture" FORCE)
    else()
        message(FATAL_ERROR "SOUNDCOMPAS_ARCH must be arm64, x86_64, universal or native")
    endif()
endif()

option(SOUNDCOMPAS_INSTALL_PLUGINS
       "macOS: copy the VST3/AU into ~/Library/Audio/Plug-Ins after building (only when they can run on this Mac)" ON)
option(SOUNDCOMPAS_BUILD_PLUGIN "Build the plug-in / standalone app" ON)
option(SOUNDCOMPAS_BUILD_TOOLS "Build developer tools (engine test, MIDI renderer, UI snapshot)" OFF)
set(SOUNDCOMPAS_SOURCE_URL "https://github.com/YOUR-ACCOUNT/SoundCompas" CACHE STRING
    "Public URL of the corresponding source code (required by the AGPL when distributing binaries)")

project(SoundCompas VERSION 1.0.0 LANGUAGES C CXX)

# The CPU-specific configurations are full release builds: copy every Release flag set.
foreach(_cfg IN LISTS SC_RELEASE_CONFIGS)
    string(TOUPPER "${_cfg}" _CFG)
    foreach(_lang C CXX OBJC OBJCXX)
        set(CMAKE_${_lang}_FLAGS_${_CFG} "${CMAKE_${_lang}_FLAGS_RELEASE}")
    endforeach()
    foreach(_kind EXE SHARED MODULE STATIC)
        set(CMAKE_${_kind}_LINKER_FLAGS_${_CFG} "${CMAKE_${_kind}_LINKER_FLAGS_RELEASE}")
    endforeach()
endforeach()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC)
    # static runtime: the plug-in / exe run on any Windows 10+ PC without the VC++ redistributable
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/JUCE/CMakeLists.txt")
    message(FATAL_ERROR "JUCE not found. Run ./setup.sh (macOS) or build-windows.bat (Windows) first; "
                        "they clone JUCE 8.0.9 into ThirdParty/JUCE.")
endif()
add_subdirectory(ThirdParty/JUCE)

set(SC_ENGINE_SOURCES
    Source/Engine/SoundBank.cpp
    Source/Engine/BuiltinBank.cpp
    Source/Engine/Resampler.cpp
    Source/Engine/Voice.cpp
    Source/Engine/Effects.cpp
    Source/Engine/InsertionFX.cpp
    Source/Engine/Synth.cpp
    Source/Engine/SysEx.cpp
    Source/Engine/GMNames.cpp)

# Shared compile settings for every target that contains engine code
add_library(sc_settings INTERFACE)
target_compile_definitions(sc_settings INTERFACE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_REPORT_APP_USAGE=0
    SOUNDCOMPAS_SOURCE_URL="${SOUNDCOMPAS_SOURCE_URL}")
if(MSVC)
    target_compile_options(sc_settings INTERFACE /utf-8 /W3 /wd4244 /wd4305 /wd4267 $<$<NOT:$<CONFIG:Debug>>:/O2 /Ob2 /GL /fp:fast>)
    target_link_options(sc_settings INTERFACE $<$<NOT:$<CONFIG:Debug>>:/LTCG>)
else()
    target_compile_options(sc_settings INTERFACE $<$<CONFIG:Release,AppleSilicon,Intel,Universal>:-O3 -flto>)
    if(APPLE)
        target_link_options(sc_settings INTERFACE $<$<CONFIG:Release,AppleSilicon,Intel,Universal>:-flto -Wl,-weak_reference_mismatches,weak -Wl,-x -Wl,-dead_strip>)
    endif()
endif()

# ---- The plug-in -----------------------------------------------------------------------------------
if(SOUNDCOMPAS_BUILD_PLUGIN)
if(APPLE)
    set(SC_FORMATS VST3 AU Standalone)
else()
    set(SC_FORMATS VST3 Standalone)
endif()

juce_add_plugin(SoundCompas
    COMPANY_NAME "SoundCompas Audio"
    COMPANY_WEBSITE "${SOUNDCOMPAS_SOURCE_URL}"
    COMPANY_COPYRIGHT "Copyright (C) 2026 the SoundCompas contributors. Licensed under the AGPLv3."
    BUNDLE_ID com.soundcompas.soundcompas
    PRODUCT_NAME "SoundCompas"
    VERSION 1.0.0
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_AUTO_MANIFEST FALSE
    PLUGIN_MANUFACTURER_CODE Sncp
    PLUGIN_CODE Sc85
    FORMATS ${SC_FORMATS}
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    VST3_CATEGORIES Instrument Synth
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/Icon/icon_1024.png"
    MICROPHONE_PERMISSION_ENABLED FALSE
    # CoreMIDI device scanning includes Bluetooth MIDI: macOS needs a usage string or it terminates the app.
    BLUETOOTH_PERMISSION_ENABLED TRUE
    BLUETOOTH_PERMISSION_TEXT "SoundCompas uses Bluetooth to connect to Bluetooth MIDI keyboards and controllers."
    PLIST_TO_MERGE "<plist><dict><key>LSApplicationCategoryType</key><string>public.app-category.music</string></dict></plist>"
    HARDENED_RUNTIME_ENABLED TRUE)

target_sources(SoundCompas PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/UI/Lcd.cpp
    Source/UI/Panel.cpp
    ${SC_ENGINE_SOURCES})
target_include_directories(SoundCompas PRIVATE Source)

target_link_libraries(SoundCompas
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_formats
        juce::juce_dsp
        sc_settings
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

if(APPLE)
    # JUCE compiles empty ARA/LV2 units when those formats are off -> libtool "has no symbols" warnings.
    set_target_properties(SoundCompas PROPERTIES XCODE_ATTRIBUTE_OTHER_LIBTOOLFLAGS "-no_warning_for_no_symbols")
    # JUCE's GUI module uses Metal APIs deprecated in macOS 27 and switches over NSEventType without the
    # newer cases: silence those two diagnostics for that single JUCE file only (our sources keep every warning).
    set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/JUCE/modules/juce_gui_basics/juce_gui_basics.mm"
        TARGET_DIRECTORY SoundCompas
        PROPERTIES COMPILE_OPTIONS "-Wno-deprecated-declarations;-Wno-switch-enum")
endif()

# Licence files into every bundle; the icon into the VST3 / AU bundles too (Finder + DAW browsers)
foreach(fmt ${SC_FORMATS})
    if(NOT TARGET SoundCompas_${fmt})
        continue()
    endif()
    if(APPLE)
        add_custom_command(TARGET SoundCompas_${fmt} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE"
                "${CMAKE_CURRENT_SOURCE_DIR}/THIRD_PARTY_NOTICES.md"
                "$<TARGET_BUNDLE_CONTENT_DIR:SoundCompas_${fmt}>/Resources/"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${CMAKE_CURRENT_SOURCE_DIR}/Resources/Icon/SoundCompas.icns"
                "$<TARGET_BUNDLE_CONTENT_DIR:SoundCompas_${fmt}>/Resources/SoundCompas.icns"
            COMMAND /usr/libexec/PlistBuddy -c "Delete :CFBundleIconFile" "$<TARGET_BUNDLE_CONTENT_DIR:SoundCompas_${fmt}>/Info.plist" || true
            COMMAND /usr/libexec/PlistBuddy -c "Add :CFBundleIconFile string SoundCompas" "$<TARGET_BUNDLE_CONTENT_DIR:SoundCompas_${fmt}>/Info.plist"
            COMMAND ${CMAKE_COMMAND} -E copy_directory
                "${CMAKE_CURRENT_SOURCE_DIR}/Resources/SoundFonts"
                "$<TARGET_BUNDLE_CONTENT_DIR:SoundCompas_${fmt}>/Resources/SoundFonts"
            VERBATIM)
    endif()
endforeach()

# Windows: the default bank next to the standalone .exe (the VST3 gets it in Contents/Resources below)
if(WIN32 AND TARGET SoundCompas_Standalone)
    add_custom_command(TARGET SoundCompas_Standalone POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/Resources/SoundFonts"
                "$<TARGET_FILE_DIR:SoundCompas_Standalone>/SoundFonts"
        VERBATIM)
endif()

if(WIN32 AND TARGET SoundCompas_VST3)
    # A VST3 bundle folder icon for Explorer (desktop.ini + PlugIn.ico, as the VST3 SDK recommends)
    add_custom_command(TARGET SoundCompas_VST3 POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_BUNDLE_DIR:SoundCompas_VST3>/Contents/Resources"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/Resources/Icon/SoundCompas.ico"
                "$<TARGET_BUNDLE_DIR:SoundCompas_VST3>/PlugIn.ico"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/Resources/Icon/desktop.ini"
                "$<TARGET_BUNDLE_DIR:SoundCompas_VST3>/desktop.ini"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE"
                "${CMAKE_CURRENT_SOURCE_DIR}/THIRD_PARTY_NOTICES.md"
                "$<TARGET_BUNDLE_DIR:SoundCompas_VST3>/Contents/Resources/"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/Resources/SoundFonts"
                "$<TARGET_BUNDLE_DIR:SoundCompas_VST3>/Contents/Resources/SoundFonts"
        VERBATIM)
endif()

# macOS: install the plug-ins for the DAWs on this Mac, but only a build whose CPU matches this Mac.
if(APPLE AND SOUNDCOMPAS_INSTALL_PLUGINS)
    set(_install_script "${CMAKE_CURRENT_SOURCE_DIR}/Tools/install_plugin.sh")
    if(TARGET SoundCompas_VST3)
        add_custom_command(TARGET SoundCompas_VST3 POST_BUILD
            COMMAND /bin/sh "${_install_script}" "$<TARGET_BUNDLE_DIR:SoundCompas_VST3>" "$ENV{HOME}/Library/Audio/Plug-Ins/VST3"
            VERBATIM)
    endif()
    if(TARGET SoundCompas_AU)
        add_custom_command(TARGET SoundCompas_AU POST_BUILD
            COMMAND /bin/sh "${_install_script}" "$<TARGET_BUNDLE_DIR:SoundCompas_AU>" "$ENV{HOME}/Library/Audio/Plug-Ins/Components"
            VERBATIM)
    endif()
endif()

endif() # SOUNDCOMPAS_BUILD_PLUGIN

# ---- Developer tools -------------------------------------------------------------------------------
if(SOUNDCOMPAS_BUILD_TOOLS)
    juce_add_console_app(EngineTest PRODUCT_NAME "EngineTest")
    target_sources(EngineTest PRIVATE Tools/EngineTest.cpp ${SC_ENGINE_SOURCES})
    target_include_directories(EngineTest PRIVATE Source)
    target_link_libraries(EngineTest PRIVATE juce::juce_audio_formats juce::juce_dsp sc_settings PUBLIC juce::juce_recommended_config_flags)

    juce_add_console_app(RenderMidi PRODUCT_NAME "RenderMidi")
    target_sources(RenderMidi PRIVATE Tools/RenderMidi.cpp ${SC_ENGINE_SOURCES})
    target_include_directories(RenderMidi PRIVATE Source)
    target_link_libraries(RenderMidi PRIVATE juce::juce_audio_formats juce::juce_dsp sc_settings PUBLIC juce::juce_recommended_config_flags)

  if(SOUNDCOMPAS_BUILD_PLUGIN)
    juce_add_console_app(UISnapshot PRODUCT_NAME "UISnapshot")
    target_sources(UISnapshot PRIVATE Tools/UISnapshot.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp
                   Source/UI/Lcd.cpp Source/UI/Panel.cpp ${SC_ENGINE_SOURCES})
    target_include_directories(UISnapshot PRIVATE Source)
    target_compile_definitions(UISnapshot PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1
        JucePlugin_Name="SoundCompas" JucePlugin_VersionString="1.0.0" JucePlugin_Build_Standalone=0 JUCE_STANDALONE_APPLICATION=1)
    target_link_libraries(UISnapshot PRIVATE juce::juce_audio_utils juce::juce_audio_formats juce::juce_dsp sc_settings PUBLIC juce::juce_recommended_config_flags)
  endif()
endif()

# Xcode: CMake writes ARCHS into every target, which would override the project-level per-configuration
# values. Pin the CPU per configuration on each buildable target (deferred so JUCE's late targets are seen).
function(sc_apply_xcode_archs)
    if(NOT CMAKE_GENERATOR STREQUAL "Xcode")
        return()
    endif()
    get_property(targets DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" PROPERTY BUILDSYSTEM_TARGETS)
    foreach(t IN LISTS targets)
        get_target_property(type ${t} TYPE)
        if(type STREQUAL "INTERFACE_LIBRARY")
            continue()
        endif()
        # Archive used to strip the installed binary after it had been signed ("changes being made to the
        # file will invalidate the code signature"). Local symbols are stripped by the linker instead (-x,
        # see sc_settings), before signing, so the post-install strip step is turned off.
        set_target_properties(${t} PROPERTIES
            XCODE_ATTRIBUTE_STRIP_INSTALLED_PRODUCT       "NO"
            XCODE_ATTRIBUTE_COPY_PHASE_STRIP              "NO"
            "XCODE_ATTRIBUTE_ARCHS[variant=Debug]"        "${SC_HOST_ARCH}"
            "XCODE_ATTRIBUTE_ARCHS[variant=AppleSilicon]" "arm64"
            "XCODE_ATTRIBUTE_ARCHS[variant=Intel]"        "x86_64"
            "XCODE_ATTRIBUTE_ARCHS[variant=Universal]"    "arm64 x86_64"
            XCODE_ATTRIBUTE_ONLY_ACTIVE_ARCH              "NO")
    endforeach()
endfunction()
cmake_language(DEFER DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} CALL sc_apply_xcode_archs)
