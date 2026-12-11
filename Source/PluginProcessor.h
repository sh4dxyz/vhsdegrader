#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Parameters.h"
#include "Presets.h"

class NatcomProcessor : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
    NatcomProcessor();
    ~NatcomProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 1.0; }

    int getNumPrograms() override { return (int) presets::all().size(); }
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    natcom::Engine engine;
    std::atomic<int> paletteIndex { 3 };   // ICE LINE (blue) by default
    std::atomic<float> uiScale { 1.0f };

private:
    void handleAsyncUpdate() override;
    std::atomic<int> reportedLatency { -1 };
    pdefs::Reader reader;
    int currentProgram = 1;
    juce::AudioBuffer<float> monoScratch;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NatcomProcessor)
};
