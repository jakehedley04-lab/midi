#include "PreviewSynth.h"
#include <cmath>

//==============================================================================
PreviewSynth::PreviewSynth()
{
    // One cycle of a soft tone: fundamental plus a little 2nd and 3rd harmonic.
    for (int i = 0; i <= tableSize; ++i)
    {
        const double x = juce::MathConstants<double>::twoPi * (double) i / (double) tableSize;
        wavetable[(size_t) i] = (float) (0.80 * std::sin (x) + 0.15 * std::sin (2.0 * x) + 0.05 * std::sin (3.0 * x));
    }
    prepare (44100.0);
}

void PreviewSynth::prepare (double newSampleRate) noexcept
{
    sampleRate   = newSampleRate > 0.0 ? newSampleRate : 44100.0;
    attackStep   = (float) (1.0 / (0.004 * sampleRate));                      // 4 ms attack
    decayCoeff   = (float) std::exp (-1.0 / (0.6 * sampleRate));              // decays towards sustain
    releaseCoeff = (float) std::exp (-1.0 / (0.08 * sampleRate));             // 80 ms release
    allNotesOff();
    for (auto& v : voices)
        v = {};
}

void PreviewSynth::noteOn (int pitch, float velocity) noexcept
{
    // Re-use a voice already playing this pitch, else a free one, else the oldest.
    Voice* chosen = nullptr;
    for (auto& v : voices)
        if (v.pitch == pitch) { chosen = &v; break; }

    if (chosen == nullptr)
        for (auto& v : voices)
            if (v.pitch < 0) { chosen = &v; break; }

    if (chosen == nullptr)
    {
        chosen = &voices[0];
        for (auto& v : voices)
            if (v.age > chosen->age)
                chosen = &v;
    }

    const double frequency = 440.0 * std::pow (2.0, (pitch - 69) / 12.0);
    chosen->pitch        = pitch;
    chosen->released     = false;
    chosen->increment    = frequency / sampleRate;
    chosen->velocityGain = 0.03f + 0.12f * velocity * velocity;   // gentle velocity curve
    chosen->age          = 0;
    // keep the current level and phase if the voice was still sounding (no click)
}

void PreviewSynth::noteOff (int pitch) noexcept
{
    for (auto& v : voices)
        if (v.pitch == pitch && ! v.released)
            v.released = true;
}

void PreviewSynth::allNotesOff() noexcept
{
    for (auto& v : voices)
        if (v.pitch >= 0)
            v.released = true;
}

float PreviewSynth::nextEnvelope (Voice& v) noexcept
{
    if (v.released)
    {
        v.level *= releaseCoeff;
        if (v.level < 1.0e-4f)
        {
            v.level = 0.0f;
            v.pitch = -1;
        }
    }
    else if (v.age < (int) (1.0f / attackStep) && v.level < 1.0f)
    {
        v.level = juce::jmin (1.0f, v.level + attackStep);
    }
    else
    {
        v.level = sustainLevel + (v.level - sustainLevel) * decayCoeff;
    }
    ++v.age;
    return v.level;
}

void PreviewSynth::render (juce::AudioBuffer<float>& output, int startSample, int numSamples,
                           float gainStart, float gainEnd) noexcept
{
    if (numSamples <= 0)
        return;

    const int numChannels = output.getNumChannels();
    const float gainStep = (gainEnd - gainStart) / (float) numSamples;

    for (auto& v : voices)
    {
        if (v.pitch < 0)
            continue;

        for (int i = 0; i < numSamples; ++i)
        {
            const float env = nextEnvelope (v);
            if (v.pitch < 0)
                break;

            const double pos  = v.phase * tableSize;
            const int    idx  = (int) pos;
            const float  frac = (float) (pos - idx);
            const float  wave = wavetable[(size_t) idx] + frac * (wavetable[(size_t) idx + 1] - wavetable[(size_t) idx]);

            v.phase += v.increment;
            if (v.phase >= 1.0)
                v.phase -= 1.0;

            const float s = wave * env * v.velocityGain * (gainStart + gainStep * (float) i);
            for (int ch = 0; ch < numChannels; ++ch)
                output.addSample (ch, startSample + i, s);
        }
    }
}

//==============================================================================
void MidiPreview::prepare (double hostSampleRate, int maximumBlockSize)
{
    synth.prepare (hostSampleRate);
    blockEvents.ensureSize ((size_t) juce::jmax (4096, maximumBlockSize * 8));
    active.fill (false);
    lastNotes = nullptr;
}

void MidiPreview::noteOff (int pitch, int sampleOffset) noexcept
{
    if (! active[(size_t) pitch])
        return;
    active[(size_t) pitch] = false;
    blockEvents.addEvent (juce::MidiMessage::noteOff (1, pitch), sampleOffset);
}

void MidiPreview::allNotesOff (int sampleOffset) noexcept
{
    for (int p = 0; p < 128; ++p)
        noteOff (p, sampleOffset);
}

void MidiPreview::process (const SamplePlayer& player, const NoteSet* notes, double sampleRate,
                           juce::AudioBuffer<float>& output, juce::MidiBuffer& hostMidi) noexcept
{
    blockEvents.clear();
    const int numSamples = output.getNumSamples();

    // New notes (re-analysed, or a different sample): stop whatever was playing.
    if (notes != lastNotes)
    {
        allNotesOff (0);
        lastNotes = notes;
    }

    const double step = player.getFramesPerOutputSample();
    int lastPlayedSample = 0;

    if (notes != nullptr && sampleRate > 0.0 && step > 0.0)
    {
        for (int s = 0; s < player.getNumSegments(); ++s)
        {
            const auto& seg = player.getSegment (s);
            if (seg.isNewPass)
                allNotesOff (seg.startSample);

            const double t0 = seg.startFrame / sampleRate;
            const double t1 = (seg.startFrame + seg.numSamples * step) / sampleRate;
            const double outSamplesPerSecond = sampleRate / step;

            for (size_t e = notes->firstEventAtOrAfter (t0); e < notes->events.size(); ++e)
            {
                const auto& ev = notes->events[e];
                if (ev.seconds >= t1)
                    break;

                const int offset = seg.startSample
                                 + juce::jlimit (0, seg.numSamples - 1, (int) ((ev.seconds - t0) * outSamplesPerSecond));

                if (ev.velocity == 0)
                    noteOff (ev.pitch, offset);
                else
                {
                    noteOff (ev.pitch, offset);   // (never two of the same note at once)
                    active[ev.pitch] = true;
                    blockEvents.addEvent (juce::MidiMessage::noteOn (1, (int) ev.pitch, (juce::uint8) ev.velocity), offset);
                }
            }

            lastPlayedSample = seg.startSample + seg.numSamples;
        }
    }

    // Transport stopped: release everything where the sound ended.
    if (! player.isActive())
        allNotesOff (juce::jlimit (0, juce::jmax (0, numSamples - 1), lastPlayedSample));

    // Render the synth between events, so every note starts sample-accurately.
    const float target = juce::jlimit (0.0f, 1.0f, volumeTarget.load());
    const float volumeStart = volume;
    volume = target;
    auto gainAt = [&] (int sample) { return volumeStart + (target - volumeStart) * (float) sample / (float) juce::jmax (1, numSamples); };

    int position = 0;
    for (const auto metadata : blockEvents)
    {
        const int eventPos = juce::jlimit (0, numSamples, metadata.samplePosition);
        synth.render (output, position, eventPos - position, gainAt (position), gainAt (eventPos));
        position = eventPos;

        const auto msg = metadata.getMessage();
        if (msg.isNoteOn())
            synth.noteOn (msg.getNoteNumber(), msg.getFloatVelocity());
        else if (msg.isNoteOff())
            synth.noteOff (msg.getNoteNumber());
    }
    synth.render (output, position, numSamples - position, gainAt (position), gainAt (numSamples));

    const bool send = sendToHost.load();
    if (send)
        hostMidi.addEvents (blockEvents, 0, numSamples, 0);
    else if (wasSendingToHost)
    {
        // MIDI output was just switched off: release the host's notes.
        for (int p = 0; p < 128; ++p)
            if (active[(size_t) p])
                hostMidi.addEvent (juce::MidiMessage::noteOff (1, p), 0);
    }
    wasSendingToHost = send;
}
