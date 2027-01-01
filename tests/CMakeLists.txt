FetchContent_Declare(Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG        v3.7.1
    GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(Catch2)

juce_add_console_app(voxalibera_tests PRODUCT_NAME "voxalibera-tests")

file(GLOB VOXALIBERA_TEST_SOURCES CONFIGURE_DEPENDS *_tests.cpp)
file(GLOB_RECURSE VOXALIBERA_EFFECT_SOURCES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/source/engine/dsp/*.cpp ${PROJECT_SOURCE_DIR}/source/engine/plugins/builtin/*.cpp)
target_sources(voxalibera_tests PRIVATE
    ${VOXALIBERA_TEST_SOURCES}
    ${VOXALIBERA_EFFECT_SOURCES}
    ${PROJECT_SOURCE_DIR}/source/core/audio/drum_events.cpp
    ${PROJECT_SOURCE_DIR}/source/core/audio/midi_take.cpp
    ${PROJECT_SOURCE_DIR}/source/core/audio/mix_export.cpp
    ${PROJECT_SOURCE_DIR}/source/core/audio/note_events.cpp
    ${PROJECT_SOURCE_DIR}/source/core/automation/automation_editor.cpp
    ${PROJECT_SOURCE_DIR}/source/core/clipboard.cpp
    ${PROJECT_SOURCE_DIR}/source/core/drum_rack/drum_rack_editor.cpp
    ${PROJECT_SOURCE_DIR}/source/core/drum_rack/kit_panning.cpp
    ${PROJECT_SOURCE_DIR}/source/core/drum_rack/pattern_editor.cpp
    ${PROJECT_SOURCE_DIR}/source/core/drum_rack/step_editor.cpp
    ${PROJECT_SOURCE_DIR}/source/core/editing/chain_editor.cpp
    ${PROJECT_SOURCE_DIR}/source/core/editing/clip_editor.cpp
    ${PROJECT_SOURCE_DIR}/source/core/editing/note_editor.cpp
    ${PROJECT_SOURCE_DIR}/source/core/editing/route_editor.cpp
    ${PROJECT_SOURCE_DIR}/source/core/editing/track_editor.cpp
    ${PROJECT_SOURCE_DIR}/source/core/media/sample_pool.cpp
    ${PROJECT_SOURCE_DIR}/source/core/selection.cpp
    ${PROJECT_SOURCE_DIR}/source/core/automation/parameter_automation.cpp
    ${PROJECT_SOURCE_DIR}/source/core/saving/drum_rack_json.cpp
    ${PROJECT_SOURCE_DIR}/source/core/project/clip_notes.cpp
    ${PROJECT_SOURCE_DIR}/source/core/project/edit_history.cpp
    ${PROJECT_SOURCE_DIR}/source/core/project/note_slides.cpp
    ${PROJECT_SOURCE_DIR}/source/core/project/model.cpp
    ${PROJECT_SOURCE_DIR}/source/core/saving/automation_json.cpp
    ${PROJECT_SOURCE_DIR}/source/core/saving/midi_clip_json.cpp
    ${PROJECT_SOURCE_DIR}/source/core/saving/project_file.cpp
    ${PROJECT_SOURCE_DIR}/source/core/saving/track_json.cpp
    ${PROJECT_SOURCE_DIR}/source/core/project/routing.cpp
    ${PROJECT_SOURCE_DIR}/source/core/project/takes.cpp
    ${PROJECT_SOURCE_DIR}/source/engine/files/audio_file.cpp
    ${PROJECT_SOURCE_DIR}/source/engine/playback/automation_curve.cpp
    ${PROJECT_SOURCE_DIR}/source/engine/playback/delay_line.cpp
    ${PROJECT_SOURCE_DIR}/source/engine/playback/drum_voices.cpp
    ${PROJECT_SOURCE_DIR}/source/engine/playback/held_keys.cpp
    ${PROJECT_SOURCE_DIR}/source/engine/playback/levels.cpp
    ${PROJECT_SOURCE_DIR}/source/engine/playback/midi_queue.cpp
    ${PROJECT_SOURCE_DIR}/source/engine/playback/mix_renderer.cpp
    ${PROJECT_SOURCE_DIR}/source/engine/time/musical_grid.cpp
    ${PROJECT_SOURCE_DIR}/source/engine/time/musical_time.cpp
    ${PROJECT_SOURCE_DIR}/source/engine/playback/passthrough.cpp
    ${PROJECT_SOURCE_DIR}/source/engine/plugins/plugin_chain.cpp
    ${PROJECT_SOURCE_DIR}/source/engine/plugins/plugin_processor.cpp
    ${PROJECT_SOURCE_DIR}/source/engine/playback/note_bends.cpp
    ${PROJECT_SOURCE_DIR}/source/engine/playback/played_notes.cpp
    ${PROJECT_SOURCE_DIR}/source/engine/playback/ramped_gain.cpp
    ${PROJECT_SOURCE_DIR}/source/engine/files/recording_session.cpp
    ${PROJECT_SOURCE_DIR}/source/engine/files/resampler.cpp
    ${PROJECT_SOURCE_DIR}/source/engine/time/transport.cpp
    ${PROJECT_SOURCE_DIR}/source/platform/alsa_cards.cpp
    ${PROJECT_SOURCE_DIR}/source/platform/alsa_midi.cpp
    ${PROJECT_SOURCE_DIR}/source/platform/pipewire.cpp)
target_include_directories(voxalibera_tests PRIVATE ${PROJECT_SOURCE_DIR}/source)
target_compile_definitions(voxalibera_tests PRIVATE ${VOXALIBERA_DEFINITIONS})

target_link_libraries(voxalibera_tests
    PRIVATE
        juce::juce_audio_formats
        juce::juce_dsp
        juce::juce_gui_basics
        PkgConfig::ALSA
        PkgConfig::SYSTEMD
        Catch2::Catch2WithMain
    PUBLIC
        juce::juce_recommended_config_flags)

set_source_files_properties(${VOXALIBERA_TEST_SOURCES} PROPERTIES COMPILE_OPTIONS "${VOXALIBERA_WARNINGS}")

add_test(NAME voxalibera_tests COMMAND voxalibera_tests)
