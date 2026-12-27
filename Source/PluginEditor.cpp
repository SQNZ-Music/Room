#include "PluginEditor.h"

namespace
{
const juce::Colour kBack  { 0xff1d2a2b }, kPanel { 0xff263637 }, kLine { 0xff3d5152 },
                   kText  { 0xffeae6da }, kSoft  { 0xffa3b3ae },
                   kMid   { 0xffe8a33d }, kLow   { 0xffd9644a }, kHigh { 0xff7fc4b8 };

juce::Font font (float h, bool bold = false)
{
    return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain));
}

struct KnobInfo { const char* id; const char* text; juce::Colour colour; };
const KnobInfo kKnobs[13] = {
    { "volume", "Volumen", kMid }, { "decay", "Nachhallzeit", kMid }, { "predelay", "Pre-Delay", kMid },
    { "diffusion", "Diffusion", kMid }, { "width", "Breite", kMid },
    { "low", "Bass", kLow }, { "high", "Höhen", kHigh }, { "lowcut", "Low Cut", kLow }, { "highcut", "High Cut", kHigh },
    { "firstdelay", "1. Refl. Zeit", kText }, { "firstlevel", "1. Refl. Pegel", kText }, { "late", "Nachhall", kMid }, { "mix", "Mix", kMid }
};
} // namespace

SteckiLook::SteckiLook()
{
    setColour (juce::Slider::textBoxTextColourId, kText);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::ComboBox::backgroundColourId, kPanel);
    setColour (juce::ComboBox::outlineColourId, kLine);
    setColour (juce::ComboBox::textColourId, kText);
    setColour (juce::ComboBox::arrowColourId, kSoft);
    setColour (juce::PopupMenu::backgroundColourId, kPanel);
    setColour (juce::PopupMenu::textColourId, kText);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, kMid);
    setColour (juce::PopupMenu::highlightedTextColourId, kBack);
}

juce::Label* SteckiLook::createSliderTextBox (juce::Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    l->setFont (font (14.0f));
    return l;
}

void SteckiLook::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s)
{
    const auto area = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (5.0f);
    const float r = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f;
    const auto c = area.getCentre();
    const float angle = a0 + pos * (a1 - a0);
    const juce::PathStrokeType stroke (3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

    juce::Path track, value;
    track.addCentredArc (c.x, c.y, r, r, 0, a0, a1, true);
    value.addCentredArc (c.x, c.y, r, r, 0, a0, angle, true);
    g.setColour (kLine);
    g.strokePath (track, stroke);
    g.setColour (s.findColour (juce::Slider::rotarySliderFillColourId));
    g.strokePath (value, stroke);

    const float k = r - 7.0f;
    g.setColour (s.isMouseOverOrDragging() ? kLine.brighter (0.12f) : kLine);
    g.fillEllipse (c.x - k, c.y - k, 2 * k, 2 * k);
    g.setColour (kText);
    g.drawLine ({ c.getPointOnCircumference (k * 0.35f, angle), c.getPointOnCircumference (k * 0.85f, angle) }, 2.5f);
}

DecayView::DecayView (SteckiProcessor& p) : proc (p) { timerCallback(); startTimerHz (30); }

void DecayView::timerCallback()
{
    const std::array<float, 9> now { proc.value ("volume"), proc.value ("decay"), proc.value ("predelay"),
                                     proc.value ("low"), proc.value ("high"), proc.value ("firstdelay"), proc.value ("firstlevel"), proc.value ("late"), proc.value ("freeze") };
    if (now != shown) { shown = now; repaint(); }
}

void DecayView::paint (juce::Graphics& g)
{
    const float volume = shown[0], decay = shown[1], pre = shown[2], low = shown[3],
                high = shown[4], firstMs = shown[5], firstDb = shown[6], late = shown[7];
    const bool frozen = shown[8] > 0.5f;
    g.setColour (kPanel);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);

    auto plot = getLocalBounds().toFloat().reduced (14.0f, 10.0f);
    const auto axis = plot.removeFromBottom (18.0f);
    const float start  = pre * 0.001f;
    const float longest = start + decay * juce::jmax (1.0f, low);
    float span = 0.5f;
    for (float s : { 1.f, 2.f, 3.f, 5.f, 8.f, 12.f, 20.f, 50.f, 100.f, 200.f, 500.f, 1000.f }) if (span < longest) span = s;

    auto px = [&] (float t)  { return plot.getX() + plot.getWidth() * t / span; };
    auto py = [&] (float dB) { return juce::jmap (juce::jlimit (-60.0f, 6.0f, dB), 6.0f, -60.0f, plot.getY(), plot.getBottom()); };

    g.setFont (font (12.0f));
    for (int i = 0; i <= 4; ++i)
    {
        const float t = span * (float) i / 4.0f;
        g.setColour (kLine);
        g.drawVerticalLine ((int) px (t), plot.getY(), plot.getBottom());
        g.setColour (kSoft);
        const auto just = i == 0 ? juce::Justification::left : i == 4 ? juce::Justification::right : juce::Justification::centred;
        const float x = i == 0 ? px (t) : i == 4 ? px (t) - 60.0f : px (t) - 30.0f;
        g.drawText (juce::String (t, span < 4.0f ? 2 : span < 50.0f ? 1 : 0) + " s", juce::Rectangle<float> (x, axis.getY() + 3, 60, 15), just);
    }

    // Der Hall baut sich mit der Raumgroesse langsamer auf
    const float onset = start + 0.010f * std::pow (std::cbrt (volume), 0.56f);
    auto band = [&] (float rt, juce::Colour c, bool fill)
    {
        juce::Path p;
        p.startNewSubPath (px (onset), py (late));
        p.lineTo (px (frozen ? span : onset + rt * (late + 60.0f) / 60.0f), py (frozen ? late : -60.0f));
        if (fill)
        {
            auto f = p; if (frozen) f.lineTo (px (span), py (-60.0f)); f.lineTo (px (onset), py (-60.0f)); f.closeSubPath();
            g.setColour (c.withAlpha (0.16f));
            g.fillPath (f);
        }
        g.setColour (c);
        g.strokePath (p, juce::PathStrokeType (2.0f));
    };
    juce::Graphics::ScopedSaveState save (g);
    g.reduceClipRegion (plot.toNearestInt());
    band (decay, kMid, true);
    band (decay * low, kLow, false);
    band (decay * high, kHigh, false);

    g.setColour (kText);
    if (firstDb > -39.5f)
        g.fillRect (juce::Rectangle<float> (px (firstMs * 0.001f), py (firstDb), 2.0f, 400.0f));

    auto legend = plot.removeFromTop (18.0f).removeFromRight (210.0f);
    for (auto [name, c] : { std::pair { "Bass", kLow }, std::pair { "Mitten", kMid }, std::pair { "Höhen", kHigh } })
    {
        auto cell = legend.removeFromLeft (70.0f);
        g.setColour (c);
        g.fillEllipse (cell.getX() + 4, cell.getCentreY() - 4, 8, 8);
        g.setColour (kText);
        g.drawText (utf8 (name), cell.withTrimmedLeft (17), juce::Justification::centredLeft);
    }
}

SteckiEditor::SteckiEditor (SteckiProcessor& p) : AudioProcessorEditor (p), proc (p), view (p)
{
    setLookAndFeel (&look);
    addAndMakeVisible (view);

    presets.setTextWhenNothingSelected (utf8 ("Preset wählen"));
    for (size_t i = 0; i < kPresets.size(); ++i) presets.addItem (utf8 (kPresets[i].name), (int) i + 1);
    presets.onChange = [this] { if (presets.getSelectedId() > 0) proc.applyPreset (presets.getSelectedId() - 1); };
    addAndMakeVisible (presets);
    freeze.setClickingTogglesState (true);
    freeze.setColour (juce::TextButton::buttonColourId, kPanel);
    freeze.setColour (juce::TextButton::buttonOnColourId, kHigh);
    freeze.setColour (juce::TextButton::textColourOffId, kText);
    freeze.setColour (juce::TextButton::textColourOnId, kBack);
    freezeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "freeze", freeze);
    addAndMakeVisible (freeze);

    for (size_t i = 0; i < knobs.size(); ++i)
    {
        auto& k = knobs[i];
        auto* param = proc.apvts.getParameter (kKnobs[i].id);
        k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 82, 18);
        k.slider.setColour (juce::Slider::rotarySliderFillColourId, kKnobs[i].colour);
        k.slider.setTitle (param->getName (64));
        k.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, kKnobs[i].id, k.slider);
        k.slider.setTextValueSuffix (" " + param->getLabel());
        k.slider.updateText();
        k.slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
        k.label.setText (utf8 (kKnobs[i].text), juce::dontSendNotification);
        k.label.setFont (font (14.0f));
        k.label.setJustificationType (juce::Justification::centred);
        k.label.setColour (juce::Label::textColourId, kSoft);
        addAndMakeVisible (k.slider);
        addAndMakeVisible (k.label);
    }

    setResizable (true, true);
    setResizeLimits (700, 500, 1400, 1000);
    getConstrainer()->setFixedAspectRatio (1.4);
    setSize (770, 550);
}

SteckiEditor::~SteckiEditor() { setLookAndFeel (nullptr); }

void SteckiEditor::paint (juce::Graphics& g)
{
    g.fillAll (kBack);
    g.setColour (kText);
    g.setFont (font (24.0f, true));
    g.drawText ("Stecki Room", 20, 12, 300, 32, juce::Justification::centredLeft);
    for (auto& [name, r] : groups)
    {
        g.setColour (kPanel);
        g.fillRoundedRectangle (r.toFloat(), 6.0f);
        g.setColour (kText);
        g.setFont (font (15.0f, true));
        g.drawText (name, r.reduced (14, 8).removeFromTop (18), juce::Justification::centredLeft);
    }
}

void SteckiEditor::layoutRow (int first, int count, juce::Rectangle<int> r)
{
    r = r.reduced (8, 6).withTrimmedTop (22);
    const int w = r.getWidth() / count;
    for (int i = 0; i < count; ++i)
    {
        auto cell = r.removeFromLeft (w);
        auto& k = knobs[(size_t) (first + i)];
        k.label.setBounds (cell.removeFromTop (18));
        k.slider.setBounds (cell);
    }
}

void SteckiEditor::resized()
{
    auto r = getLocalBounds().reduced (20, 12);
    auto head = r.removeFromTop (32);
    presets.setBounds (head.removeFromRight (190).reduced (0, 2));
    head.removeFromRight (10);
    freeze.setBounds (head.removeFromRight (80).reduced (0, 2));
    r.removeFromTop (10);
    const int row = (int) ((float) r.getHeight() * 0.33f);
    auto bottom = r.removeFromBottom (row);
    r.removeFromBottom (10);
    auto middle = r.removeFromBottom (row);
    r.removeFromBottom (10);
    view.setBounds (r);

    auto tone = bottom.removeFromLeft ((bottom.getWidth() - 10) / 2);
    bottom.removeFromLeft (10);
    groups = { { "Raum", middle }, { "Klang", tone }, { "Ausgang", bottom } };
    layoutRow (0, 5, middle);
    layoutRow (5, 4, tone);
    layoutRow (9, 4, bottom);
}
