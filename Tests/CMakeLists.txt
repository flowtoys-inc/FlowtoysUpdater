include(FetchContent)

FetchContent_Declare(Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG 317ac1ed4c0bb6e6b91eafc817e05c488feffcb3 # v3.16.0
)
FetchContent_MakeAvailable(Catch2)

juce_add_console_app(FlowtoysUpdaterTests PRODUCT_NAME "FlowtoysUpdaterTests")

target_sources(FlowtoysUpdaterTests PRIVATE
    VersionUtilsTests.cpp
    FirmwareImageTests.cpp
    FirmwareDefaultTests.cpp
    PropConstantsTests.cpp
    ConnectPageTextTests.cpp
    FlashOutcomeTests.cpp
    FlashProgressTests.cpp
    PropSessionTests.cpp
    ${CMAKE_SOURCE_DIR}/Source/PropSession.cpp
    PropManagerTests.cpp
    ${CMAKE_SOURCE_DIR}/Source/PropManager.cpp
    ${CMAKE_SOURCE_DIR}/Source/Prop.cpp
    ${CMAKE_SOURCE_DIR}/Source/FirmwareManager.cpp
    CliTests.cpp
    ${CMAKE_SOURCE_DIR}/Source/Cli.cpp
    CliFirmwareTests.cpp
    UnzippedAppTests.cpp
    ${CMAKE_SOURCE_DIR}/Source/CliFirmware.cpp
    FirmwareCatalogTests.cpp
    UpdateManifestTests.cpp
    FirmwareFileTests.cpp
    RevisionWarningTests.cpp)

target_include_directories(FlowtoysUpdaterTests PRIVATE ${CMAKE_SOURCE_DIR}/Source)

target_link_libraries(FlowtoysUpdaterTests PRIVATE
    Catch2::Catch2WithMain
    juce::juce_core
    juce::juce_cryptography
    juce::juce_events    # PropManagerTests
    juce::juce_graphics  # RevisionWarningTests draws into an Image
    hidapi::hidapi
    juce::juce_recommended_config_flags)

juce_generate_juce_header(FlowtoysUpdaterTests)

flowtoys_enable_warnings(FlowtoysUpdaterTests)

list(APPEND CMAKE_MODULE_PATH ${Catch2_SOURCE_DIR}/extras)
include(CTest)
include(Catch)
catch_discover_tests(FlowtoysUpdaterTests)

# Without libcurl the app must report a failed download (exit 4), not crash.
# Runs the built app; it never reaches the network.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_library(no_libcurl MODULE no_libcurl.c)
    target_link_libraries(no_libcurl PRIVATE ${CMAKE_DL_LIBS})
    add_test(NAME no_libcurl
             COMMAND sh -c "LD_PRELOAD=$<TARGET_FILE:no_libcurl> $<TARGET_FILE:FlowtoysUpdater> --list-firmware; test $? -eq 4")
endif()

# The release scripts' checks (scripts/release-mac.sh, scripts/macos-release.sh)
# and the session setup's (scripts/cloud-setup.sh, scripts/project-setup.sh),
# run against stubbed tools or local repos. Bash only, so not on Windows.
if(NOT WIN32)
    add_test(NAME release_mac_scripts
             COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/scripts/release_mac_tests.sh)
    add_test(NAME cloud_setup_script
             COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/scripts/cloud_setup_tests.sh)
    add_test(NAME project_setup_script
             COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/scripts/project_setup_tests.sh)
endif()
