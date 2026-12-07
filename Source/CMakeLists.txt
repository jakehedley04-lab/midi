# =============================================================================
#  The SampleScribe plugin target.
# =============================================================================

# -----------------------------------------------------------------------------
#  The AI model files, compiled into the plugin as binary data so the .vst3
#  is completely self-contained (no model files to install next to it).
#  Accessed in code as ModelData::cnn_note_model_json etc.
# -----------------------------------------------------------------------------
juce_add_binary_data(SampleScribeModelData
    HEADER_NAME "ModelData.h"
    NAMESPACE   ModelData
    SOURCES
        ${PROJECT_SOURCE_DIR}/Resources/Model/basic_pitch_frontend.bin
        ${PROJECT_SOURCE_DIR}/Resources/Model/cnn_contour_model.json
        ${PROJECT_SOURCE_DIR}/Resources/Model/cnn_note_model.json
        ${PROJECT_SOURCE_DIR}/Resources/Model/cnn_onset_1_model.json
        ${PROJECT_SOURCE_DIR}/Resources/Model/cnn_onset_2_model.json
)
set_target_properties(SampleScribeModelData PROPERTIES POSITION_INDEPENDENT_CODE ON)

# The analysis engine: shared by the plugin and the command-line tool.
set(SAMPLESCRIBE_ENGINE_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/Engine/SampleLoader.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Engine/Resampler.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Engine/Transcriber.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Engine/ModelAssets.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Engine/MidiExport.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Engine/BasicPitch/FrontEnd.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Engine/BasicPitch/BasicPitchCNN.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Engine/BasicPitch/BasicPitchModel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Engine/BasicPitch/NoteCreation.cpp
)

juce_add_plugin(SampleScribe
    PRODUCT_NAME                "SampleScribe"
    COMPANY_NAME                "SampleScribe"
    BUNDLE_ID                   "com.samplescribe.samplescribe"
    VERSION                     "${PROJECT_VERSION}"

    # Unique IDs that DAWs use to recognise the plugin.
    # NEVER change these once people have saved projects using the plugin,
    # or their DAW will no longer find it.
    PLUGIN_MANUFACTURER_CODE    Smsc
    PLUGIN_CODE                 SScr

    # VST3 only: the whole plugin (code, and from Phase 3 the AI model) is
    # contained in the single SampleScribe.vst3 bundle.
    FORMATS                     VST3

    # An *instrument*: it makes its own sound (sample + preview synth) and can
    # send MIDI out. It has no audio input.
    IS_SYNTH                    TRUE
    NEEDS_MIDI_INPUT            TRUE     # DAWs expect instruments to accept MIDI
    NEEDS_MIDI_OUTPUT           TRUE     # for sending transcribed notes to the host
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES             Instrument Tools

    # We install the plugin ourselves (see README) because copying into
    # C:\Program Files needs administrator rights.
    COPY_PLUGIN_AFTER_BUILD     FALSE
)

target_sources(SampleScribe
    PRIVATE
        PluginProcessor.cpp
        PluginEditor.cpp
        ${SAMPLESCRIBE_ENGINE_SOURCES}
        Core/AnalysisJob.cpp
        Playback/SamplePlayer.cpp
        Playback/PreviewSynth.cpp
        UI/SampleScribeLookAndFeel.cpp
        UI/WaveformView.cpp
        UI/PianoRollView.cpp
)

target_include_directories(SampleScribe PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")

target_compile_definitions(SampleScribe
    PUBLIC
        # We don't use these JUCE features; turning them off keeps the plugin
        # smaller and avoids extra system dependencies.
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        # Audio file formats the plugin will read (used from Phase 2 on).
        # WAV and AIFF are always available.
        JUCE_USE_FLAC=1
        JUCE_USE_OGGVORBIS=1
        JUCE_USE_MP3AUDIOFORMAT=1
)

target_link_libraries(SampleScribe
    PRIVATE
        SampleScribeModelData
        RTNeural
        juce::juce_audio_utils
        juce::juce_audio_formats
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

# -----------------------------------------------------------------------------
#  Optional command-line tool (configure with -DSAMPLESCRIBE_BUILD_TOOLS=ON).
# -----------------------------------------------------------------------------
if(SAMPLESCRIBE_BUILD_TOOLS)
    juce_add_console_app(SampleScribeCLI)
    target_sources(SampleScribeCLI PRIVATE ${PROJECT_SOURCE_DIR}/tools/cli/Main.cpp ${SAMPLESCRIBE_ENGINE_SOURCES})
    target_include_directories(SampleScribeCLI PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_definitions(SampleScribeCLI PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
        JUCE_USE_FLAC=1 JUCE_USE_OGGVORBIS=1 JUCE_USE_MP3AUDIOFORMAT=1)
    target_link_libraries(SampleScribeCLI
        PRIVATE
            SampleScribeModelData
            RTNeural
            juce::juce_audio_formats
            juce::juce_audio_basics
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
endif()
