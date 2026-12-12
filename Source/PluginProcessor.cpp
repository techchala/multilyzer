#include "PluginProcessor.h"
#include "PluginEditor.h"

juce::AudioProcessorValueTreeState::ParameterLayout MsaProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "mode", 1 }, "Mode",
                                                   StringArray { "Send", "Analyzer" }, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "slope", 1 }, "Slope",
                                                   StringArray { "0 dB/oct", "3 dB/oct", "4.5 dB/oct", "6 dB/oct" }, 2));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "fft", 1 }, "FFT Size",
                                                   StringArray { "2048", "4096", "8192", "16384" }, 2));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "decay", 1 }, "Decay",
                                                  NormalisableRange<float> (5.f, 120.f, 1.f), 30.f));
    return l;
}

MsaProcessor::MsaProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    modeParam = apvts.getRawParameterValue ("mode");
    juce::Random r;
    myId = ((uint64_t) (juce::uint32) r.nextInt() << 32) | (juce::uint32) r.nextInt();
    myId |= 1;   // never 0
}

MsaProcessor::~MsaProcessor()
{
    const int s = slot.exchange (-1);
    if (s >= 0) hub.release (s, myId);
}

bool MsaProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto& o = l.getMainOutputChannelSet();
    return (o == juce::AudioChannelSet::stereo() || o == juce::AudioChannelSet::mono())
           && o == l.getMainInputChannelSet();
}

void MsaProcessor::prepareToPlay (double sr, int)
{
    currentRate = sr;
    if (isSendMode() && hub.ok())
    {
        if (! hub.owns (slot.load(), myId)) slot = hub.claim (myId);
        publishMeta();
    }
}

void MsaProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;            // audio passes through untouched
    if (! hub.ok()) return;

    if (! isSendMode())
    {
        const int s = slot.exchange (-1);
        if (s >= 0) hub.release (s, myId);
        return;
    }

    int s = slot.load();
    if (s < 0 || ! hub.owns (s, myId))
    {
        s = hub.claim (myId);
        slot = s;
        if (s < 0) return;
        publishMeta();
    }

    const int numCh = buffer.getNumChannels();
    const int total = buffer.getNumSamples();
    if (numCh == 0) return;

    float mono[1024];
    const float scale = 1.0f / (float) numCh;
    for (int pos = 0; pos < total; pos += 1024)
    {
        const int n = juce::jmin (1024, total - pos);
        const float* c0 = buffer.getReadPointer (0) + pos;
        for (int i = 0; i < n; ++i) mono[i] = c0[i];
        for (int ch = 1; ch < numCh; ++ch)
        {
            const float* cp = buffer.getReadPointer (ch) + pos;
            for (int i = 0; i < n; ++i) mono[i] += cp[i];
        }
        if (numCh > 1) for (int i = 0; i < n; ++i) mono[i] *= scale;
        hub.push (s, mono, n);
    }
}

// ---------------------------------------------------------------- metadata
juce::String MsaProcessor::getUserName() const { return apvts.state.getProperty ("trackName").toString(); }
void MsaProcessor::setUserName (const juce::String& n) { apvts.state.setProperty ("trackName", n, nullptr); publishMeta(); }
juce::uint32 MsaProcessor::getUserColour() const { return (juce::uint32) (juce::int64) apvts.state.getProperty ("trackColour", 0); }
void MsaProcessor::setUserColour (juce::uint32 c) { apvts.state.setProperty ("trackColour", (juce::int64) c, nullptr); publishMeta(); }

juce::String MsaProcessor::getEffectiveName() const
{
    auto n = getUserName().trim();
    if (n.isEmpty()) n = hostName.trim();
    if (n.isEmpty()) n = "Track " + juce::String (slot.load() + 1);
    return n;
}

juce::uint32 MsaProcessor::effectiveColour() const
{
    if (auto c = getUserColour()) return c;
    return hostColour;   // 0 = analyzer picks a palette colour by slot
}

void MsaProcessor::publishMeta()
{
    const int s = slot.load();
    if (s < 0 || ! hub.owns (s, myId)) return;
    hub.setMeta (s, getEffectiveName().toRawUTF8(), effectiveColour(), (juce::uint32) currentRate);
}

void MsaProcessor::updateTrackProperties (const TrackProperties& p)
{
    if (p.name.has_value())   hostName = *p.name;
    if (p.colour.has_value()) hostColour = p.colour->getARGB() | 0xff000000u;
    publishMeta();
}

// ------------------------------------------------------------------- state
void MsaProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void MsaProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
    publishMeta();
}

juce::AudioProcessorEditor* MsaProcessor::createEditor() { return new MsaEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MsaProcessor(); }
