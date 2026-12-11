#include "PluginProcessor.h"
#include "PluginEditor.h"

NatcomProcessor::NatcomProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "NATCOM", pdefs::createLayout()),
      reader (apvts)
{
}

void NatcomProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate);
    monoScratch.setSize (1, samplesPerBlock);
    setLatencySamples (engine.latencySamples());
    reportedLatency = engine.latencySamples();
}

void NatcomProcessor::handleAsyncUpdate()
{
    setLatencySamples (reportedLatency.load());
    updateHostDisplay (ChangeDetails().withLatencyChanged (true));
}

bool NatcomProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& in = layouts.getMainInputChannelSet();
    const auto& out = layouts.getMainOutputChannelSet();
    return in == out && (in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono());
}

void NatcomProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int numCh = buffer.getNumChannels();
    for (int c = numCh; c < getTotalNumOutputChannels(); ++c) buffer.clear (c, 0, n);
    if (numCh < 1) return;

    natcom::HostInfo host;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto bpm = pos->getBpm()) host.bpm = *bpm;
            if (auto ppq = pos->getPpqPosition()) { host.ppq = *ppq; host.hasPpq = true; }
            host.playing = pos->getIsPlaying();
        }

    const auto params = reader.read();
    if (numCh >= 2)
        engine.process (buffer.getWritePointer (0), buffer.getWritePointer (1), n, params, host);
    else
    {   // mono track: process a duplicate pair and keep the left side
        monoScratch.setSize (2, n, false, false, true);
        monoScratch.copyFrom (0, 0, buffer, 0, 0, n);
        monoScratch.copyFrom (1, 0, buffer, 0, 0, n);
        engine.process (monoScratch.getWritePointer (0), monoScratch.getWritePointer (1), n, params, host);
        buffer.copyFrom (0, 0, monoScratch, 0, 0, n);
    }
    const int lat = engine.latencySamples();
    if (std::abs (lat - reportedLatency.load()) > 16) { reportedLatency = lat; triggerAsyncUpdate(); }
}

void NatcomProcessor::setCurrentProgram (int index)
{
    currentProgram = juce::jlimit (0, getNumPrograms() - 1, index);
    presets::apply (apvts, currentProgram);
}

const juce::String NatcomProcessor::getProgramName (int index)
{
    const auto& l = presets::all();
    return (index >= 0 && index < (int) l.size()) ? juce::String (l[(size_t) index].name) : juce::String();
}

void NatcomProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("palette", paletteIndex.load(), nullptr);
    state.setProperty ("program", currentProgram, nullptr);
    state.setProperty ("uiScale", uiScale.load(), nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, destData);
}

void NatcomProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto vt = juce::ValueTree::fromXml (*xml);
            paletteIndex = (int) vt.getProperty ("palette", 3);
            currentProgram = (int) vt.getProperty ("program", 1);
            uiScale = (float) vt.getProperty ("uiScale", 1.0);
            apvts.replaceState (vt);
        }
}

juce::AudioProcessorEditor* NatcomProcessor::createEditor() { return new NatcomEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new NatcomProcessor(); }
