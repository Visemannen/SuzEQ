cmake_minimum_required(VERSION 3.22)
project(SuzEQ VERSION 2.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ── JUCE 8 ────────────────────────────────────────────────────────────────────
# One local dependency tree for both the plug-in and its VST3 integration.
set(SUZEQ_JUCE "${CMAKE_CURRENT_SOURCE_DIR}/third_party/JUCE" CACHE PATH "JUCE 8.0.12 source folder")
add_subdirectory("${SUZEQ_JUCE}" JUCE EXCLUDE_FROM_ALL)

if(WIN32)
    include(cmake/SuzEQView.cmake)
endif()

# ── Plugin target ─────────────────────────────────────────────────────────────
juce_add_plugin(SuzEQ
    COMPANY_NAME                "Wiseman"
    COMPANY_COPYRIGHT           "© 2026 Shaun Wiseman"
    COMPANY_WEBSITE             "https://discord.com/invite/PeJfSu767P"
    PLUGIN_MANUFACTURER_CODE    Wise    # 4 chars, first uppercase
    PLUGIN_CODE                 SzEQ
    FORMATS                     VST3 Standalone
    PRODUCT_NAME                "SuzEQ"
    DESCRIPTION                 "SuzEQ 24-Band Parametric EQ"
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES             "Fx" "EQ" "Filter"
    COPY_PLUGIN_AFTER_BUILD     FALSE
)

# JUCE 8.0.12 generates the Windows resource from Info.txt but does not track it
# as an input. Refresh the FileVersion on incremental builds after a version bump.
if(WIN32 AND TARGET SuzEQ_rc_lib)
    get_target_property(suzeq_generated SuzEQ JUCE_GENERATED_SOURCES_DIRECTORY)
    get_target_property(suzeq_info SuzEQ JUCE_INFO_FILE)
    add_custom_command(OUTPUT "${suzeq_generated}/SuzEQ_resources.rc"
                       APPEND DEPENDS "${suzeq_info}")
endif()

# ── Source files ──────────────────────────────────────────────────────────────
target_sources(SuzEQ PRIVATE
    source/PluginProcessor.cpp
    source/ExportAlert.cpp
    source/PluginEditor.cpp
    source/PresetManager.h
    source/PresetManager.cpp

    source/params/ParameterLayout.cpp

    source/dsp/FilterCoefficients.cpp
    source/dsp/BandProcessor.cpp
    source/dsp/EQProcessor.cpp
    source/dsp/SpectrumAnalyzer.cpp
    source/dsp/SaturationProcessor.h
    source/dsp/SaturationProcessor.cpp

    source/ui/LookAndFeel.cpp
    source/ui/HelpOverlay.cpp
    source/ui/HelpOverlay.h
    source/ui/HelpContent.h
    source/ui/SpectrumDisplay.cpp
    source/ui/BandNode.cpp
    source/ui/EQGraphComponent.cpp
    source/ui/BandControlPanel.cpp
    source/ui/SaturationPanel.h
    source/ui/SaturationPanel.cpp
)

# ── Include paths ─────────────────────────────────────────────────────────────
target_include_directories(SuzEQ PRIVATE
    source
    source/dsp
    source/ui
    source/params
)

# Bundle the legal documents for offline reading in About SuzEQ.
configure_file("LICENSE" "${CMAKE_CURRENT_BINARY_DIR}/AGPL.txt" COPYONLY)
configure_file("release/Third-party notices.txt" "${CMAKE_CURRENT_BINARY_DIR}/Notices.txt" COPYONLY)
juce_add_binary_data(SuzEQLegal NAMESPACE SuzEQLegal HEADER_NAME SuzEQLegal.h
    SOURCES "${CMAKE_CURRENT_BINARY_DIR}/AGPL.txt"
            "${CMAKE_CURRENT_BINARY_DIR}/Notices.txt"
            assets/VST.png)

# ── JUCE module links ─────────────────────────────────────────────────────────
target_link_libraries(SuzEQ
    PRIVATE
        SuzEQLegal
        juce::juce_audio_basics
        juce::juce_audio_devices
        juce::juce_audio_formats
        juce::juce_audio_plugin_client
        juce::juce_audio_processors
        juce::juce_audio_utils
        juce::juce_core
        juce::juce_data_structures
        juce::juce_dsp
        juce::juce_events
        juce::juce_graphics
        juce::juce_gui_basics
        juce::juce_gui_extra
        juce::juce_opengl
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

# ── Compile definitions ───────────────────────────────────────────────────────
target_compile_definitions(SuzEQ
    PRIVATE
        SUZEQ_DISPLAY_VERSION="${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}"
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_STRICT_REFCOUNTEDPOINTER=1
        # Enable SIMD-friendly denormal handling
        JUCE_USE_SSE_INTRINSICS=1
)

# ── Platform-specific flags ───────────────────────────────────────────────────
if(MSVC)
    target_compile_options(SuzEQ PRIVATE
        /W3          # Warning level 3
        /arch:AVX2   # Enable AVX2 for SIMD (optional, comment out if needed)
        /fp:fast     # Fast floating point (enables FTZ/DAZ on MSVC)
    )
endif()

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(SuzEQ PRIVATE
        -Wall -Wextra
        -mfma -mavx2
        -ffast-math
    )
endif()

# Direct processor checks use the same shared code as the VST3. No installation.
add_executable(SuzEQChecks EXCLUDE_FROM_ALL tests/processor.cpp)
target_link_libraries(SuzEQChecks PRIVATE SuzEQ)
target_include_directories(SuzEQChecks PRIVATE $<TARGET_PROPERTY:SuzEQ,INCLUDE_DIRECTORIES>)
target_compile_definitions(SuzEQChecks PRIVATE $<TARGET_PROPERTY:SuzEQ,COMPILE_DEFINITIONS>)
