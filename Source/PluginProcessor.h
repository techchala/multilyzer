#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "SharedHub.h"

class MsaProcessor : public juce::AudioProcessor
{
public:
    MsaProcessor();
    ~MsaProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Multi Spectrum Analyzer"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    void updateTrackProperties (const TrackProperties&) override;

    // ---- shared with the editor ----
    juce::AudioProcessorValueTreeState apvts;
    msa::Hub hub;

    int  modeIndex() const { return (int) modeParam->load(); }   // 0 = Send, 1 = Analyzer
    bool isSendMode() const { return modeIndex() == 0; }
    int  getSlot() const { return slot.load(); }

    juce::String getUserName() const;
    void setUserName (const juce::String&);
    juce::uint32 getUserColour() const;                 // 0 = auto
    void setUserColour (juce::uint32 argb);
    juce::String getEffectiveName() const;

private:
    void publishMeta();
    juce::uint32 effectiveColour() const;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    std::atomic<float>* modeParam = nullptr;
    std::atomic<int> slot { -1 };
    uint64_t myId = 0;
    double currentRate = 44100.0;

    juce::String hostName;
    juce::uint32 hostColour = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MsaProcessor)
};
