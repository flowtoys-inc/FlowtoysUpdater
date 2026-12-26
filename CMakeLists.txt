cmake_minimum_required(VERSION 3.22)

# Allow CMake 4.x to configure subprojects that declare an older minimum.
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)

# Single source of truth for the app version. A release tag must match this
# exactly, or the in-app self-updater will never find the published artifact.
# release-please bumps it (the marker below); never edit it by hand.
project(FlowtoysUpdater VERSION 1.4.0 LANGUAGES C CXX) # x-release-please-version

set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")

if(MSVC)
    # Static CRT: no vc_redist / DLL bundling required by the installer.
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

add_subdirectory(ThirdParty/JUCE)

# Everything links statically. hidapi in particular builds a shared library
# by default, which left the app referencing @rpath/libhidapi.0.dylib inside
# the *builder's* build tree - launching fine on the build machine and dying
# in dyld everywhere else (#24). Static linking ships zero runtime deps,
# like the 1.1.9 releases did.
set(BUILD_SHARED_LIBS OFF)

set(HIDAPI_BUILD_HIDTEST OFF CACHE BOOL "" FORCE)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # The libusb backend matches what shipped historically (the vendored
    # signal11 hid.c was its libusb backend). hidraw would need udev rules
    # re-verified on real props before switching.
    set(HIDAPI_WITH_LIBUSB ON CACHE BOOL "" FORCE)
    set(HIDAPI_WITH_HIDRAW OFF CACHE BOOL "" FORCE)
endif()
add_subdirectory(ThirdParty/hidapi)

# PRODUCT_NAME and BUNDLE_ID must not change: they drive the .app name the
# self-updater relaunches, ProjectInfo::projectName, and the identity that
# installed 1.x clients in the field already have.
juce_add_gui_app(FlowtoysUpdater
    PRODUCT_NAME "FlowtoysUpdater"
    VERSION ${PROJECT_VERSION}
    COMPANY_NAME "flowtoys"
    BUNDLE_ID com.benkuper.flowtoysupdater
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/icon.png"
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/Resources/icon.png"
    # JUCE on Linux has no HTTPS without curl, and every endpoint is HTTPS.
    NEEDS_CURL TRUE
    # Every endpoint is HTTPS (issue #12), so App Transport Security stays on.
    PLIST_TO_MERGE [[
        <plist version="1.0">
        <dict>
            <key>NSHighResolutionCapable</key>
            <true/>
        </dict>
        </plist>]])

# Replaces the previously committed Projucer-generated BinaryData.cpp.
# Symbol names (Capsule_png, Club_png, icon_png) match existing usage.
juce_add_binary_data(FlowtoysUpdaterData SOURCES
    Resources/Capsule.png
    Resources/Club.png
    Resources/icon.png)

target_sources(FlowtoysUpdater PRIVATE
    Source/Main.cpp
    Source/MainComponent.cpp
    Source/AppUpdater.cpp
    Source/FirmwareManager.cpp
    Source/Prop.cpp
    Source/PropSession.cpp
    Source/Cli.cpp
    Source/CliFirmware.cpp
    Source/CliHid.cpp
    Source/PropManager.cpp
    Source/Screen.cpp
    Source/ScreenManager.cpp
    Source/PropChooserScreen.cpp
    Source/PropConnectScreen.cpp
    Source/LinkText.cpp
    Source/FirmwareChooserScreen.cpp
    Source/UploadScreen.cpp
    Source/EndScreen.cpp)

# The headless CLI's console hookup; WinConsole.cpp explains why.
if(WIN32)
    target_sources(FlowtoysUpdater PRIVATE Source/WinConsole.cpp)
endif()

# Keeps the existing `#include "hidapi.h"` working unchanged.
target_include_directories(FlowtoysUpdater PRIVATE ThirdParty/hidapi/hidapi)

target_compile_definitions(FlowtoysUpdater PRIVATE
    JUCE_WEB_BROWSER=0
    # Linux: open libcurl when it is first used, so the app still starts (and
    # flashes local files) on a system without it. Source/Network.h checks
    # that it is there first, because JUCE doesn't.
    JUCE_LOAD_CURL_SYMBOLS_LAZILY=1
    # FirmwareChooserScreen uses synchronous FileChooser / AlertWindow.
    JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:FlowtoysUpdater,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:FlowtoysUpdater,JUCE_VERSION>")

target_link_libraries(FlowtoysUpdater PRIVATE
    FlowtoysUpdaterData
    juce::juce_core
    juce::juce_cryptography
    juce::juce_data_structures
    juce::juce_events
    juce::juce_graphics
    juce::juce_gui_basics
    juce::juce_gui_extra
    hidapi::hidapi
    juce::juce_recommended_config_flags)

juce_generate_juce_header(FlowtoysUpdater)

# Warnings stay on everywhere; -Werror is opt-in (CI turns it on) so a newer
# compiler with new warnings never breaks a user's build. The flags also reach
# the JUCE module sources, which JUCE compiles inside each target.
option(FLOWTOYS_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
function(flowtoys_enable_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 $<$<BOOL:${FLOWTOYS_WARNINGS_AS_ERRORS}>:/WX>)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra $<$<BOOL:${FLOWTOYS_WARNINGS_AS_ERRORS}>:-Werror>)
        # Newer SDKs deprecate APIs inside JUCE itself; report those without
        # failing the build until a JUCE bump catches up.
        target_compile_options(${target} PRIVATE -Wno-error=deprecated-declarations)
        # GCC's maybe-uninitialized is flow-sensitive and fires false
        # positives inside JUCE's bundled HarfBuzz and std::unique_ptr
        # (JUCE 9 + GCC 11/15); keep it visible but non-fatal.
        if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
            target_compile_options(${target} PRIVATE -Wno-error=maybe-uninitialized)
        endif()
        # GCC 13 (Ubuntu 24.04, which CI doesn't build on) reports a false
        # dangling reference inside JUCE's LookAndFeel_V2. CI's compilers (GCC 11
        # and 15) build it clean. Non-fatal on 13 only, so the
        # CI compilers keep it fatal for our own code.
        if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION MATCHES "^13\\.")
            target_compile_options(${target} PRIVATE -Wno-error=dangling-reference)
        endif()
    endif()
endfunction()
flowtoys_enable_warnings(FlowtoysUpdater)

option(FLOWTOYS_BUILD_TESTS "Build the unit tests" ON)
if(FLOWTOYS_BUILD_TESTS)
    enable_testing()
    add_subdirectory(Tests)
endif()
