# =============================================================================
#  SampleScribe — audio-to-MIDI transcription plugin
#  Top-level CMake build script.
#
#  Builds two targets from the same code:
#    * SampleScribe_VST3        -> SampleScribe.vst3   (load this in your DAW)
#    * SampleScribe_Standalone  -> SampleScribe.exe    (handy for quick testing)
#
#  See README.md for plain-language build instructions.
# =============================================================================
cmake_minimum_required(VERSION 3.22)

project(SampleScribe VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Build the Visual C++ runtime *into* the plugin (/MT instead of /MD).
# This means users never need to install the "VC++ Redistributable", and it
# matches how we will statically link ONNX Runtime in Phase 3.
# Must be set before any targets are created.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Put the finished plugin/app in a predictable place.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

# -----------------------------------------------------------------------------
#  JUCE (downloaded automatically the first time you configure).
#  Pinned to an exact release so every build uses identical code.
#  To use a copy you already have on disk instead, configure with:
#     -DFETCHCONTENT_SOURCE_DIR_JUCE=C:/path/to/JUCE
# -----------------------------------------------------------------------------
include(FetchContent)
set(FETCHCONTENT_QUIET OFF)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.15   # commit 91ad83ae34a81e0833b1a2b0866f54846370ae53
    GIT_SHALLOW    TRUE     # only download this one version, not the whole history
    GIT_PROGRESS   TRUE
)
FetchContent_MakeAvailable(JUCE)

add_subdirectory(Source)
