cmake_minimum_required(VERSION 3.22)

project(MirrorPlugin VERSION 1.6.0)

set(MIRROR_BUILD_ID "local" CACHE STRING "Human-readable build identifier (for example ci-44)")
set(MIRROR_SOURCE_REVISION "uncommitted" CACHE STRING "Source commit used for this build")
foreach(mirror_identity IN ITEMS MIRROR_BUILD_ID MIRROR_SOURCE_REVISION)
    if(NOT "${${mirror_identity}}" MATCHES "^[A-Za-z0-9_.+-]+$")
        message(FATAL_ERROR "${mirror_identity} must contain only letters, numbers, dot, underscore, plus or minus")
    endif()
endforeach()
file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/MIRROR_BUILD_INFO.txt" CONTENT
"MIRROR ${PROJECT_VERSION}\nBuild: ${MIRROR_BUILD_ID}\nSource revision: ${MIRROR_SOURCE_REVISION}\nArchitectures built: ${CMAKE_OSX_ARCHITECTURES}\nCompiler: ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}\n")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        9.0.1
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(Mirror
    COMPANY_NAME "Louis Gabriel"
    BUNDLE_ID "com.louisgabriel.mirror"
    PLUGIN_MANUFACTURER_CODE LGRL
    PLUGIN_CODE MIRR
    FORMATS AU VST3 Standalone
    PRODUCT_NAME "MIRROR"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "MIRROR needs microphone access to process vocal input."
    COPY_PLUGIN_AFTER_BUILD FALSE
)

target_sources(Mirror PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
)

target_compile_definitions(Mirror PUBLIC
    MIRROR_VERSION="${PROJECT_VERSION}"
    MIRROR_BUILD_ID="${MIRROR_BUILD_ID}"
    MIRROR_SOURCE_REVISION="${MIRROR_SOURCE_REVISION}"
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(Mirror PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags
)

enable_testing()

# Standalone musical invariants: no JUCE dependency, allocations or GUI.
add_executable(MirrorAutoHarmonyTests Tests/AutoHarmonyTests.cpp)
target_include_directories(MirrorAutoHarmonyTests PRIVATE Source)
add_test(NAME MirrorAutoHarmony COMMAND MirrorAutoHarmonyTests)

add_executable(MirrorProductQualityTests Tests/ProductQualityTests.cpp)
target_include_directories(MirrorProductQualityTests PRIVATE Source)
add_test(NAME MirrorProductQuality COMMAND MirrorProductQualityTests)

add_executable(MirrorEnsembleEffectsTests Tests/EnsembleEffectsTests.cpp)
target_include_directories(MirrorEnsembleEffectsTests PRIVATE Source)
add_test(NAME MirrorEnsembleEffects COMMAND MirrorEnsembleEffectsTests)

juce_add_console_app(MirrorDspSmokeTests
    PRODUCT_NAME "MIRROR DSP Smoke Tests"
)

target_sources(MirrorDspSmokeTests PRIVATE
    Tests/DspSmokeTests.cpp
)

target_include_directories(MirrorDspSmokeTests PRIVATE
    Source
)

target_compile_definitions(MirrorDspSmokeTests PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
)

target_link_libraries(MirrorDspSmokeTests PRIVATE
    juce::juce_core
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
)

add_test(NAME MirrorDspSmoke COMMAND MirrorDspSmokeTests)

juce_add_console_app(MirrorAutoTransitionTests PRODUCT_NAME "MIRROR Auto Transition Tests")
target_sources(MirrorAutoTransitionTests PRIVATE Tests/AutoTransitionTests.cpp)
target_include_directories(MirrorAutoTransitionTests PRIVATE Source)
target_compile_definitions(MirrorAutoTransitionTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(MirrorAutoTransitionTests PRIVATE juce::juce_core
    juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
add_test(NAME MirrorAutoTransitions COMMAND MirrorAutoTransitionTests)

foreach(mirror_quality_test IN ITEMS PitchQuality MidiTransition Humanize RealtimeSafety PitchTiming)
    juce_add_console_app(Mirror${mirror_quality_test}Tests
        PRODUCT_NAME "MIRROR ${mirror_quality_test} Tests")
    target_sources(Mirror${mirror_quality_test}Tests PRIVATE Tests/${mirror_quality_test}Tests.cpp)
    target_include_directories(Mirror${mirror_quality_test}Tests PRIVATE Source)
    target_compile_definitions(Mirror${mirror_quality_test}Tests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(Mirror${mirror_quality_test}Tests PRIVATE juce::juce_core
        juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    add_test(NAME Mirror${mirror_quality_test} COMMAND Mirror${mirror_quality_test}Tests)
endforeach()

# Full-processor and real-editor regression coverage, not just isolated DSP.
juce_add_console_app(MirrorIntegrationTests PRODUCT_NAME "MIRROR Integration Tests")
target_sources(MirrorIntegrationTests PRIVATE Tests/IntegrationTests.cpp)
target_include_directories(MirrorIntegrationTests PRIVATE Source)
target_link_libraries(MirrorIntegrationTests PRIVATE Mirror juce::juce_audio_utils)
add_test(NAME MirrorIntegration COMMAND MirrorIntegrationTests)
set_tests_properties(MirrorIntegration PROPERTIES TIMEOUT 180)

# A separate host loads the actual packaged VST3, rather than linking MIRROR's
# processor into the test. Run after building the bundle, with its exact path.
# This is a host smoke test, not a Steinberg/pluginval certification.
juce_add_console_app(MirrorVst3HostTests PRODUCT_NAME "MIRROR VST3 Host Smoke Test")
target_sources(MirrorVst3HostTests PRIVATE Tests/Vst3HostTests.cpp)
target_compile_definitions(MirrorVst3HostTests PRIVATE JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_AU=0 JUCE_PLUGINHOST_VST=0 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(MirrorVst3HostTests PRIVATE juce::juce_audio_utils
    juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
