# =============================================================================
#  SampleScribe — audio-to-MIDI transcription plugin
#  Top-level CMake build script.
#
#  Output: a single self-contained SampleScribe.vst3 (nothing else to install).
#
#  See README.md for plain-language build instructions.
# =============================================================================
cmake_minimum_required(VERSION 3.22)

project(SampleScribe VERSION 0.3.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Build the Visual C++ runtime *into* the plugin (/MT instead of /MD).
# This means users never need to install the "VC++ Redistributable".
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

# -----------------------------------------------------------------------------
#  RTNeural (BSD-3-Clause) — small neural-network inference library, used to
#  run the Basic Pitch model. Compiled straight into the plugin.
#  We use its plain C++ ("STL") back end: no Eigen (MPL-2.0) and no xsimd.
#  To use a copy already on disk: -DFETCHCONTENT_SOURCE_DIR_RTNEURAL=C:/path/to/RTNeural
# -----------------------------------------------------------------------------
set(RTNEURAL_XSIMD OFF CACHE BOOL "" FORCE)
set(RTNEURAL_EIGEN OFF CACHE BOOL "" FORCE)
set(RTNEURAL_STL   ON  CACHE BOOL "" FORCE)
set(BUILD_TESTS    OFF CACHE BOOL "" FORCE)
set(BUILD_BENCH    OFF CACHE BOOL "" FORCE)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    RTNeural
    GIT_REPOSITORY https://github.com/jatinchowdhury18/RTNeural.git
    GIT_TAG        c74c295cf3701df121fe940e6d5071248fe2bb92
    GIT_SUBMODULES ""        # no submodules needed for the STL back end
    GIT_PROGRESS   TRUE
)
FetchContent_MakeAvailable(RTNeural)
# Treat RTNeural's headers as "system" headers so its own compiler warnings
# don't drown out ours.
get_target_property(_rtneural_includes RTNeural INTERFACE_INCLUDE_DIRECTORIES)
set_target_properties(RTNeural PROPERTIES INTERFACE_SYSTEM_INCLUDE_DIRECTORIES "${_rtneural_includes}")

# Optional command-line tool (transcribe a file from a terminal; used by the
# tests and the Phase 4 evaluation). Not needed for the plugin.
option(SAMPLESCRIBE_BUILD_TOOLS "Build the SampleScribe command-line tool" OFF)

add_subdirectory(Source)
