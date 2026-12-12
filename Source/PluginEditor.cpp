#include "PluginEditor.h"
#include <array>
#include <cmath>

namespace
{
constexpr float kMinHz = 20.f, kMaxHz = 20000.f;
constexpr float kTopDb = 0.f, kBottomDb = -100.f;
const juce::uint32 kPalette[12] = {
    0xffff5252, 0xffffa040, 0xffffd740, 0xff9ccc65, 0xff26a69a, 0xff29b6f6,
    0xff5c6bc0, 0xffab47bc, 0xfff06292, 0xff8d6e63, 0xffb0bec5, 0xff69f0ae };
const juce::Colour kBg (0xff15171c), kPlotBg (0xff1c1f26), kGrid (0xff2d323d), kText (0xffaab2c0);
}

MsaEditor::MsaEditor (MsaProcessor& p) : juce::AudioProcessorEditor (&p), proc (p)
{
    modeBox.addItemList ({ "Send  (put on each track)", "Analyzer  (put on the display track)" }, 1);
    slopeBox.addItemList ({ "0 dB/oct", "3 dB/oct", "4.5 dB/oct", "6 dB/oct" }, 1);
    fftBox.addItemList ({ "2048", "4096", "8192", "16384" }, 1);
    decaySlider.setSliderStyle (juce::Slider::LinearHorizontal);
    decaySlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 56, 20);
    decaySlider.setTextValueSuffix (" dB/s");

    slopeLabel.setText ("Slope", juce::dontSendNotification);
    fftLabel.setText ("FFT", juce::dontSendNotification);
    decayLabel.setText ("Decay", juce::dontSendNotification);

    nameEdit.setTextToShowWhenEmpty ("(automatic: track name from the host)", juce::Colours::grey);
    nameEdit.setText (proc.getUserName(), false);
    nameEdit.onTextChange = [this] { proc.setUserName (nameEdit.getText()); };

    for (juce::Component* c : std::initializer_list<juce::Component*> {
             &modeBox, &slopeBox, &fftBox, &decaySlider, &slopeLabel, &fftLabel, &decayLabel, &nameEdit })
        addAndMakeVisible (c);

    modeAtt  = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "mode",  modeBox);
    slopeAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "slope", slopeBox);
    fftAtt   = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "fft",   fftBox);
    decayAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>   (proc.apvts, "decay", decaySlider);

    setResizable (true, true);
    setResizeLimits (640, 380, 2000, 1100);
    setSize (940, 540);
    applyMode();
    lastTick = juce::Time::getMillisecondCounterHiRes();
    startTimerHz (30);
}

MsaEditor::~MsaEditor() { stopTimer(); }

// ------------------------------------------------------------------ layout
void MsaEditor::applyMode()
{
    lastMode = proc.modeIndex();
    const bool an = lastMode == 1;
    for (juce::Component* c : std::initializer_list<juce::Component*> {
             &slopeBox, &fftBox, &decaySlider, &slopeLabel, &fftLabel, &decayLabel })
        c->setVisible (an);
    nameEdit.setVisible (! an);
    resized();
    repaint();
}

void MsaEditor::resized()
{
    auto top = getLocalBounds().reduced (10, 8).removeFromTop (26);
    modeBox.setBounds (top.removeFromLeft (270));
    top.removeFromLeft (14);
    slopeLabel.setBounds (top.removeFromLeft (40));
    slopeBox.setBounds (top.removeFromLeft (100));
    top.removeFromLeft (10);
    fftLabel.setBounds (top.removeFromLeft (28));
    fftBox.setBounds (top.removeFromLeft (76));
    top.removeFromLeft (10);
    decayLabel.setBounds (top.removeFromLeft (44));
    decaySlider.setBounds (top.removeFromLeft (juce::jmin (230, top.getWidth())));

    nameEdit.setBounds (10, 84, juce::jmin (420, getWidth() - 20), 26);
}

juce::Rectangle<float> MsaEditor::plotArea() const
{
    auto r = getLocalBounds().toFloat();
    r.removeFromTop (46.f);
    r.removeFromBottom (22.f);
    r.removeFromLeft (40.f);
    r.removeFromRight (170.f);
    return r.reduced (0.f, 4.f);
}

float MsaEditor::freqToX (float f) const
{
    const auto a = plotArea();
    return a.getX() + a.getWidth() * std::log (f / kMinHz) / std::log (kMaxHz / kMinHz);
}
float MsaEditor::xToFreq (float x) const
{
    const auto a = plotArea();
    return kMinHz * std::exp ((x - a.getX()) / a.getWidth() * std::log (kMaxHz / kMinHz));
}
float MsaEditor::dbToY (float db) const
{
    const auto a = plotArea();
    return a.getY() + a.getHeight() * (kTopDb - db) / (kTopDb - kBottomDb);
}

juce::Colour MsaEditor::slotColour (int s) const
{
    const auto c = proc.hub.data()->slots[s].colour.load();
    return juce::Colour (c != 0 ? c : kPalette[s % 12]);
}

// ------------------------------------------------------------------- timer
void MsaEditor::timerCallback()
{
    if (proc.modeIndex() != lastMode) applyMode();
    if (lastMode == 1 && proc.hub.ok())
    {
        const double now = juce::Time::getMillisecondCounterHiRes();
        const float dt = (float) juce::jlimit (0.001, 0.2, (now - lastTick) / 1000.0);
        lastTick = now;
        engine.setOrder (11 + (int) proc.apvts.getRawParameterValue ("fft")->load());
        engine.update (proc.hub, proc.apvts.getRawParameterValue ("decay")->load(), dt);
    }
    repaint();
}

// ------------------------------------------------------------------- mouse
void MsaEditor::mouseMove (const juce::MouseEvent& e) { mousePos = e.position; mouseIn = true; }
void MsaEditor::mouseExit (const juce::MouseEvent&) { mouseIn = false; }

void MsaEditor::mouseDown (const juce::MouseEvent& e)
{
    const auto p = e.getPosition();
    if (lastMode == 1)
    {
        for (auto& row : legendRows)
            if (row.first.contains (p)) { hidden[row.second] = ! hidden[row.second]; return; }
    }
    else
    {
        for (auto& sw : swatches)
            if (sw.first.contains (p)) { proc.setUserColour (sw.second); repaint(); return; }
    }
}

// ------------------------------------------------------------------- paint
void MsaEditor::paint (juce::Graphics& g)
{
    g.fillAll (kBg);
    if (! proc.hub.ok())
    {
        g.setColour (juce::Colours::orange);
        g.setFont (16.f);
        g.drawFittedText ("Shared memory is not available on this system, so tracks cannot talk to each other.",
                          getLocalBounds().reduced (20), juce::Justification::centred, 3);
        return;
    }
    if (lastMode == 1) paintAnalyzer (g); else paintSender (g);
}

void MsaEditor::paintSender (juce::Graphics& g)
{
    swatches.clear();
    g.setColour (juce::Colours::white);
    g.setFont (20.f);
    g.drawText ("SEND mode", 14, 46, 300, 28, juce::Justification::left);

    g.setColour (kText);
    g.setFont (13.f);
    g.drawText ("Track name shown in the analyzer:", 14, 70, 400, 14, juce::Justification::left);

    const int slot = proc.getSlot();
    const juce::String status = slot >= 0 ? "Sending as  \"" + proc.getEffectiveName() + "\"   (slot " + juce::String (slot + 1) + ")"
                                          : juce::String ("Waiting for audio... (press play)");
    g.drawText (status, 14, 118, 600, 16, juce::Justification::left);

    g.drawText ("Colour (Auto = host track colour, otherwise a palette colour):", 14, 150, 600, 14, juce::Justification::left);
    int x = 14;
    const int y = 170, sz = 26;
    const auto cur = proc.getUserColour();
    {
        juce::Rectangle<int> r (x, y, 50, sz);
        swatches.push_back ({ r, 0u });
        g.setColour (cur == 0 ? juce::Colours::white : kGrid);
        g.fillRoundedRectangle (r.toFloat(), 4.f);
        g.setColour (cur == 0 ? juce::Colours::black : kText);
        g.drawText ("Auto", r, juce::Justification::centred);
        x += 58;
    }
    for (auto c : kPalette)
    {
        juce::Rectangle<int> r (x, y, sz, sz);
        swatches.push_back ({ r, c });
        g.setColour (juce::Colour (c));
        g.fillRoundedRectangle (r.toFloat(), 4.f);
        if (c == cur) { g.setColour (juce::Colours::white); g.drawRoundedRectangle (r.toFloat().expanded (2.f), 5.f, 2.f); }
        x += sz + 6;
    }

    g.setColour (kText);
    g.drawFittedText (
        "1. Insert this plugin at the END of the effect chain on every track you want to watch (mode: Send). "
        "Audio passes through unchanged.\n"
        "2. Insert another instance on any track (a new empty track is fine) and set it to Analyzer.\n"
        "3. Every Send track appears in the Analyzer with its own colour. No routing is required.",
        { 14, 220, getWidth() - 28, 100 }, juce::Justification::topLeft, 6);
}

void MsaEditor::paintAnalyzer (juce::Graphics& g)
{
    const auto area = plotArea();
    g.setColour (kPlotBg);
    g.fillRect (area);

    // grid
    g.setFont (11.f);
    const float fl[] = { 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000 };
    for (float f : fl)
    {
        const float x = freqToX (f);
        g.setColour (kGrid);
        g.drawVerticalLine ((int) x, area.getY(), area.getBottom());
        g.setColour (kText);
        const juce::String t = f >= 1000 ? juce::String ((int) (f / 1000.f)) + "k" : juce::String ((int) f);
        g.drawText (t, (int) x - 20, (int) area.getBottom() + 3, 40, 14, juce::Justification::centred);
    }
    for (float db = kBottomDb; db <= kTopDb; db += 20.f)
    {
        const float y = dbToY (db);
        g.setColour (kGrid);
        g.drawHorizontalLine ((int) y, area.getX(), area.getRight());
        g.setColour (kText);
        g.drawText (juce::String ((int) db), 4, (int) y - 7, 32, 14, juce::Justification::right);
    }

    // curves
    const float slopeDb = std::array<float, 4> { 0.f, 3.f, 4.5f, 6.f }[(size_t) juce::jlimit (0, 3, (int) proc.apvts.getRawParameterValue ("slope")->load())];
    const int N = engine.fftSize();
    g.saveState();
    g.reduceClipRegion (area.toNearestInt());

    int activeCount = 0;
    for (int s = 0; s < msa::kMaxSlots; ++s)
    {
        const auto& t = engine.spectra[s];
        if (! t.active) continue;
        ++activeCount;
        if (hidden[s]) continue;

        juce::Path path;
        bool started = false;
        const float step = 2.f;
        for (float x = area.getX(); x <= area.getRight(); x += step)
        {
            const float f0 = xToFreq (x), f1 = xToFreq (x + step);
            const float b0 = f0 * N / t.sampleRate, b1 = f1 * N / t.sampleRate;
            const int last = N / 2 - 1;
            float db;
            if (b1 - b0 > 1.f)
            {
                db = msa::SpectrumEngine::kFloorDb;
                for (int k = juce::jmax (1, (int) b0); k <= juce::jmin (last, (int) std::ceil (b1)); ++k)
                    db = juce::jmax (db, t.db[(size_t) k]);
            }
            else
            {
                const float bb = juce::jlimit (1.f, (float) last - 1.f, b0);
                const int i = (int) bb;
                const float fr = bb - (float) i;
                db = t.db[(size_t) i] * (1.f - fr) + t.db[(size_t) i + 1] * fr;
            }
            db += slopeDb * std::log2 (0.5f * (f0 + f1) / 1000.f);
            const float y = dbToY (db);
            if (! started) { path.startNewSubPath (x, y); started = true; } else path.lineTo (x, y);
        }
        if (! started) continue;
        const auto col = slotColour (s);

        juce::Path fill (path);
        fill.lineTo (area.getRight(), area.getBottom());
        fill.lineTo (area.getX(), area.getBottom());
        fill.closeSubPath();
        g.setColour (col.withAlpha (0.10f));
        g.fillPath (fill);
        g.setColour (col);
        g.strokePath (path, juce::PathStrokeType (1.6f));
    }

    // hover read-out
    if (mouseIn && area.contains (mousePos))
    {
        g.setColour (juce::Colours::white.withAlpha (0.35f));
        g.drawVerticalLine ((int) mousePos.x, area.getY(), area.getBottom());
        const float f = xToFreq (mousePos.x);
        const float db = kTopDb - (mousePos.y - area.getY()) / area.getHeight() * (kTopDb - kBottomDb);
        const juce::String ft = f >= 1000 ? juce::String (f / 1000.f, 2) + " kHz" : juce::String ((int) f) + " Hz";
        g.setColour (juce::Colours::white);
        g.setFont (12.f);
        g.drawText (ft + "   " + juce::String ((int) db) + " dB", (int) area.getX() + 6, (int) area.getY() + 4, 200, 14,
                    juce::Justification::left);
    }
    g.restoreState();

    // legend (click a row to hide/show a track)
    legendRows.clear();
    int y = (int) area.getY();
    const int lx = (int) area.getRight() + 12;
    g.setFont (13.f);
    for (int s = 0; s < msa::kMaxSlots; ++s)
    {
        if (! engine.spectra[s].active) continue;
        char nm[msa::kNameLen];
        proc.hub.readName (s, nm);
        const juce::String name = juce::String::fromUTF8 (nm).isEmpty() ? "Track " + juce::String (s + 1)
                                                                          : juce::String::fromUTF8 (nm);
        juce::Rectangle<int> row (lx, y, 156, 20);
        legendRows.push_back ({ row, s });
        const auto col = slotColour (s);
        g.setColour (hidden[s] ? col.withAlpha (0.25f) : col);
        g.fillRoundedRectangle ((float) row.getX(), (float) row.getY() + 4.f, 12.f, 12.f, 3.f);
        g.setColour (hidden[s] ? kText.withAlpha (0.4f) : juce::Colours::white);
        g.drawText (name, row.withTrimmedLeft (18), juce::Justification::centredLeft, true);
        y += 22;
        if (y > getHeight() - 30) break;
    }
    if (activeCount == 0)
    {
        g.setColour (kText);
        g.setFont (13.f);
        g.drawFittedText ("No Send tracks found yet.\nPut this plugin on your tracks (mode: Send) and press play.",
                          { lx, (int) area.getY(), 156, 80 }, juce::Justification::topLeft, 4);
    }
}
