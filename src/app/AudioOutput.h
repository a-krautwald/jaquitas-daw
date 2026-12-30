#pragma once

#include "engine/Engine.h"

#include <juce_audio_devices/juce_audio_devices.h>

/** Connects the engine to the soundcard. */
class AudioOutput final : public juce::AudioIODeviceCallback
{
public:
    explicit AudioOutput (house::Engine& e) : engine (e) {}

    void audioDeviceAboutToStart (juce::AudioIODevice* device) override
    {
        engine.prepare (device->getCurrentSampleRate());
        spare.setSize (2, juce::jmax (512, device->getCurrentBufferSizeSamples()));
    }

    void audioDeviceStopped() override {}

    void audioDeviceIOCallbackWithContext (const float* const*, int, float* const* outputs, int numOutputs, int numSamples, const juce::AudioIODeviceCallbackContext&) override
    {
        for (int i = 2; i < numOutputs; ++i)
            if (outputs[i] != nullptr)
                juce::FloatVectorOperations::clear (outputs[i], numSamples);
        for (int done = 0; done < numSamples;)
        {
            const auto count = juce::jmin (numSamples - done, spare.getNumSamples());
            auto *left = spare.getWritePointer (0), *right = spare.getWritePointer (1);
            engine.process (left, right, count);
            if (numOutputs == 1 && outputs[0] != nullptr) // a single speaker gets both sides
                for (int i = 0; i < count; ++i)
                    outputs[0][done + i] = 0.5f * (left[i] + right[i]);
            else
                for (int side = 0; side < juce::jmin (2, numOutputs); ++side)
                    if (outputs[side] != nullptr)
                        juce::FloatVectorOperations::copy (outputs[side] + done, spare.getReadPointer (side), count);
            done += count;
        }
    }

private:
    house::Engine& engine;
    juce::AudioBuffer<float> spare { 2, 512 };
};
