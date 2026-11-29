cmake_minimum_required(VERSION 3.22)

project(AnonymousVoice VERSION 0.2.0)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# --- JUCE -------------------------------------------------------------------
# Prefer a local JUCE checkout (classic Windows workflow: C:\Dev\JUCE),
# otherwise download a pinned JUCE release automatically via FetchContent so
# the project builds out of the box on any machine.
set(ANONYMOUSVOICE_JUCE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../JUCE" CACHE PATH "Local JUCE checkout (optional)")

if(EXISTS "${ANONYMOUSVOICE_JUCE_PATH}/CMakeLists.txt")
    message(STATUS "AnonymousVoice: using local JUCE at ${ANONYMOUSVOICE_JUCE_PATH}")
    add_subdirectory("${ANONYMOUSVOICE_JUCE_PATH}" JUCE)
else()
    message(STATUS "AnonymousVoice: local JUCE not found - fetching JUCE 8.0.9 via FetchContent")
    include(FetchContent)
    FetchContent_Declare(JUCE
        URL https://github.com/juce-framework/JUCE/archive/refs/tags/8.0.9.tar.gz
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

# --- Options ----------------------------------------------------------------
option(ANONYMOUSVOICE_BUILD_GUI "Build the desktop GUI application" ON)
option(ANONYMOUSVOICE_BUILD_TESTS "Build the headless test binaries" ON)

# --- GUI application --------------------------------------------------------
set(_av_gui_ok OFF)
if(ANONYMOUSVOICE_BUILD_GUI)
    if(WIN32 OR APPLE)
        set(_av_gui_ok ON)
    else()
        find_package(X11)
        find_package(Freetype)
        find_package(Fontconfig)
        find_package(ALSA)
        if(X11_FOUND AND FREETYPE_FOUND AND Fontconfig_FOUND)
            set(_av_gui_ok ON)
            if(NOT ALSA_FOUND)
                message(STATUS "AnonymousVoice: ALSA not found - building with JUCE_ALSA=0 (no native audio devices on this machine).")
            endif()
        else()
            message(STATUS "AnonymousVoice: GUI target skipped - missing Linux desktop dev files (X11/freetype/fontconfig). The headless tests still build.")
        endif()
    endif()
endif()

if(_av_gui_ok)
    juce_add_gui_app(AnonymousVoice
        PRODUCT_NAME "Anonymous Voice"
        COMPANY_NAME "Anonymous Voice"
        BUNDLE_ID "com.anonymousvoice.app"
    )

    juce_generate_juce_header(AnonymousVoice)

    target_sources(AnonymousVoice
        PRIVATE
            Source/Main.cpp
            Source/MainComponent.cpp
            Source/MainComponent.h
            Source/Audio/LightweightAudioAppComponent.cpp
            Source/Audio/LightweightAudioAppComponent.h
            Source/Audio/DspEngine.cpp
            Source/Audio/DspEngine.h
            Source/Audio/VirtualMicOutput.cpp
            Source/Audio/VirtualMicOutput.h
    )

    target_include_directories(AnonymousVoice
        PRIVATE
            Source
            Source/Audio
    )

    target_compile_definitions(AnonymousVoice
        PRIVATE
            JUCE_WEB_BROWSER=0
            JUCE_USE_CURL=0
    )

    if(UNIX AND NOT APPLE AND NOT ALSA_FOUND)
        target_compile_definitions(AnonymousVoice PRIVATE JUCE_ALSA=0)
    endif()

    if(MSVC)
        target_compile_options(AnonymousVoice PRIVATE /MP1)
    endif()

    target_link_libraries(AnonymousVoice
        PRIVATE
            juce::juce_audio_devices
            juce::juce_audio_basics
            juce::juce_gui_basics
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags
    )
endif()

# --- Headless tests ---------------------------------------------------------
if(ANONYMOUSVOICE_BUILD_TESTS)
    enable_testing()

    juce_add_console_app(AnonymousVoiceDspTests PRODUCT_NAME "AnonymousVoiceDspTests")
    juce_generate_juce_header(AnonymousVoiceDspTests)

    target_sources(AnonymousVoiceDspTests
        PRIVATE
            Tests/DspTests.cpp
            Source/Audio/DspEngine.cpp
            Source/Audio/DspEngine.h
            Source/Audio/VirtualMicOutput.cpp
            Source/Audio/VirtualMicOutput.h
    )

    target_include_directories(AnonymousVoiceDspTests
        PRIVATE
            Source
            Source/Audio
    )

    target_compile_definitions(AnonymousVoiceDspTests
        PRIVATE
            JUCE_WEB_BROWSER=0
            JUCE_USE_CURL=0
            JUCE_STANDALONE_APPLICATION=1
    )

    target_link_libraries(AnonymousVoiceDspTests
        PRIVATE
            juce::juce_core
            juce::juce_audio_basics
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags
    )

    add_test(NAME DspTests COMMAND AnonymousVoiceDspTests)

    if(_av_gui_ok)
        juce_add_console_app(AnonymousVoiceUiRenderTest PRODUCT_NAME "AnonymousVoiceUiRenderTest")
        juce_generate_juce_header(AnonymousVoiceUiRenderTest)

        target_sources(AnonymousVoiceUiRenderTest
            PRIVATE
                Tests/UiRenderTest.cpp
                Source/MainComponent.cpp
                Source/MainComponent.h
                Source/Audio/LightweightAudioAppComponent.cpp
                Source/Audio/LightweightAudioAppComponent.h
                Source/Audio/DspEngine.cpp
                Source/Audio/DspEngine.h
                Source/Audio/VirtualMicOutput.cpp
                Source/Audio/VirtualMicOutput.h
        )

        target_include_directories(AnonymousVoiceUiRenderTest
            PRIVATE
                Source
                Source/Audio
        )

        target_compile_definitions(AnonymousVoiceUiRenderTest
            PRIVATE
                JUCE_WEB_BROWSER=0
                JUCE_USE_CURL=0
                JUCE_STANDALONE_APPLICATION=1
        )

        if(UNIX AND NOT APPLE AND NOT ALSA_FOUND)
            target_compile_definitions(AnonymousVoiceUiRenderTest PRIVATE JUCE_ALSA=0)
        endif()

        if(MSVC)
            target_compile_options(AnonymousVoiceUiRenderTest PRIVATE /MP1)
        endif()

        target_link_libraries(AnonymousVoiceUiRenderTest
            PRIVATE
                juce::juce_audio_devices
                juce::juce_audio_basics
                juce::juce_gui_basics
            PUBLIC
                juce::juce_recommended_config_flags
                juce::juce_recommended_warning_flags
        )

        add_test(NAME UiRenderTest COMMAND AnonymousVoiceUiRenderTest "${CMAKE_CURRENT_BINARY_DIR}/ui-render.png")
    endif()
endif()
