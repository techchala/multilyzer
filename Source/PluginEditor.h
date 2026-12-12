#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "SpectrumEngine.h"

class MsaEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit MsaEditor (MsaProcessor&);
    ~MsaEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    void timerCallback() override;
    void applyMode();
    void paintAnalyzer (juce::Graphics&);
    void paintSender (juce::Graphics&);

    juce::Rectangle<float> plotArea() const;
    float freqToX (float f) const;
    float xToFreq (float x) const;
    float dbToY (float db) const;
    juce::Colour slotColour (int slot) const;

    MsaProcessor& proc;
    msa::SpectrumEngine engine;

    juce::ComboBox modeBox, slopeBox, fftBox;
    juce::Slider decaySlider;
    juce::Label slopeLabel, fftLabel, decayLabel;
    juce::TextEditor nameEdit;

    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> modeAtt, slopeAtt, fftAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> decayAtt;

    bool hidden[msa::kMaxSlots] {};
    std::vector<std::pair<juce::Rectangle<int>, int>> legendRows;
    std::vector<std::pair<juce::Rectangle<int>, juce::uint32>> swatches;

    int lastMode = -1;
    double lastTick = 0.0;
    juce::Point<float> mousePos;
    bool mouseIn = false;
};
