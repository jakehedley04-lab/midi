#pragma once

/*
    Constants of Spotify's Basic Pitch model (Apache-2.0).
    Verified against basic-pitch 0.4.0's source (basic_pitch/constants.py,
    inference.py, note_creation.py) and its ONNX model:

      * input audio:  22050 Hz mono, processed in windows of 43844 samples
      * hop size:     256 samples  ->  172 frames per window (86.13 frames/s)
      * outputs per frame: 88 note + 88 onset probabilities (MIDI 21..108),
                           264 contour bins (3 per semitone)
*/
namespace BasicPitch
{
    constexpr double sampleRate        = 22050.0;
    constexpr int    hopSize           = 256;                     // FFT_HOP
    constexpr int    windowLengthSec   = 2;                       // AUDIO_WINDOW_LENGTH
    constexpr int    framesPerSecondInt = 22050 / hopSize;        // ANNOTATIONS_FPS (integer: 86)
    constexpr int    framesPerWindow   = framesPerSecondInt * windowLengthSec;               // 172
    constexpr int    samplesPerWindow  = 22050 * windowLengthSec - hopSize;                  // 43844
    constexpr int    overlapFrames     = 30;                      // frames shared by neighbouring windows
    constexpr int    overlapSamples    = overlapFrames * hopSize;                            // 7680
    constexpr int    windowHopSamples  = samplesPerWindow - overlapSamples;                  // 36164

    constexpr int    numNotes          = 88;                      // piano keys
    constexpr int    midiOffset        = 21;                      // MIDI number of note index 0 (A0)
    constexpr int    numContourBins    = 264;                     // 3 bins per semitone
    constexpr int    contourBinsPerSemitone = 3;
    constexpr int    numHarmonics      = 8;                       // 0.5, 1, 2, 3, 4, 5, 6, 7

    // CQT front end
    constexpr int    cqtOctaves        = 9;
    constexpr int    cqtBinsPerOctave  = 36;
    constexpr int    cqtKernelLength   = 256;
    constexpr int    cqtNumBinsKept    = 309;                     // highest 309 of 9*36 bins

    /** Shift (in CQT bins) that lines each harmonic up with its fundamental:
        round(36 * log2(h)) for h = 0.5, 1, 2, 3, 4, 5, 6, 7. */
    constexpr int    harmonicShifts[numHarmonics] = { -36, 0, 36, 57, 72, 84, 93, 101 };
}
