#include "PluginProcessor.h"
#include "PluginEditor.h"

const std::vector<Preset> kPresets {
    //                     Volumen  Decay  Pre   Bass  Hoehen Diff  1.Refl 1.dB   Hall  LoCut HiCut   Breite
    { "Kleiner Raum",    { 100.f,   0.5f,  3.f,  0.9f, 0.60f, 0.70f, 8.f,  -9.f,  -4.f, 60.f, 9000.f,  1.0f } },
    { "Drum-Raum",       { 1000.f,  0.7f,  12.f, 1.0f, 0.55f, 0.75f, 14.f, -8.f,  -3.f, 50.f, 9000.f,  1.0f } },
    { "Kammersaal",      { 1000.f,  1.6f,  10.f, 1.1f, 0.50f, 0.75f, 20.f, -12.f, -3.f, 40.f, 9000.f,  1.0f } },
    { "Konzertsaal",     { 10000.f, 2.4f,  25.f, 1.2f, 0.45f, 0.75f, 32.f, -14.f, -2.f, 35.f, 8000.f,  1.0f } },
    { "Kathedrale",      { 1.0e5f,  7.0f,  40.f, 1.4f, 0.35f, 0.65f, 60.f, -18.f, -1.f, 35.f, 7500.f,  1.0f } },
    { "Vocal-Halle",     { 10000.f, 2.8f,  55.f, 0.8f, 0.40f, 0.85f, 35.f, -24.f, -3.f, 150.f,8000.f,  1.1f } },
    { "Endlose Weite",   { 1.0e6f,  40.f,  20.f, 1.0f, 0.50f, 0.85f, 80.f, -40.f, -3.f, 60.f, 8000.f,  1.2f } },
};

static juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using P = juce::AudioParameterFloat;
    using A = juce::AudioParameterFloatAttributes;
    using R = juce::NormalisableRange<float>;

    juce::AudioProcessorValueTreeState::ParameterLayout l;
    auto add = [&l] (const char* id, juce::String name, float lo, float hi, float def, float centre,
                     juce::String unit, int decimals)
    {
        R range (lo, hi);
        if (centre > 0.0f) range.setSkewForCentre (centre);
        l.add (std::make_unique<P> (juce::ParameterID { id, 1 }, name, range, def,
               A().withLabel (unit).withStringFromValueFunction (
                   [decimals] (float v, int) { return decimals > 0 ? juce::String (v, decimals)
                                                                   : juce::String (juce::roundToInt (v)); })));
    };
    auto addPercent = [&l] (const char* id, juce::String name, float hi, float def)
    {
        l.add (std::make_unique<P> (juce::ParameterID { id, 1 }, name, R (0.0f, hi), def,
               A().withLabel ("%")
                  .withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)); })
                  .withValueFromStringFunction ([] (const juce::String& s) { return s.getFloatValue() / 100.0f; })));
    };

    // Volumen und Nachhallzeit laufen ueber mehrere Zehnerpotenzen, daher logarithmisch
    auto addLog = [&l] (const char* id, juce::String name, float lo, float hi, float def, juce::String unit, bool time)
    {
        R range (lo, hi,
                 [] (float a, float b, float n) { return a * std::pow (b / a, n); },
                 [] (float a, float b, float v) { return std::log (v / a) / std::log (b / a); });
        l.add (std::make_unique<P> (juce::ParameterID { id, 1 }, name, range, def,
               A().withLabel (unit).withStringFromValueFunction (
                   [time] (float v, int) { return time && v < 10.0f ? juce::String (v, 2)
                                                : time             ? juce::String (v, 1)
                                                : v < 10.0f        ? juce::String (v, 1)
                                                                   : juce::String (juce::roundToInt (v)); })));
    };
    addLog ("volume", "Raumvolumen",  1.0f, 1.0e6f, 1000.0f, utf8 ("m³"), false);
    addLog ("decay",  "Nachhallzeit", 0.1f, 100.0f, 2.0f, "s", true);
    addLog ("low",    "Bass-Nachhall", 0.1f, 10.0f, 1.1f, "x", true);
    add ("predelay", "Pre-Delay",              0.0f, 200.0f, 10.0f, 40.0f, "ms", 0);
    add ("high",     utf8 ("Höhen-Nachhall"),  0.1f, 2.5f, 0.5f, 0.6f, "x", 2);
    addPercent ("diffusion", "Diffusion", 1.0f, 0.75f);
    add ("firstdelay", "Erste Reflexion Zeit",  1.0f, 200.0f, 20.0f, 40.0f, "ms", 0);
    add ("firstlevel", "Erste Reflexion Pegel", -40.0f, 6.0f, -12.0f, -9.0f, "dB", 1);
    add ("late",     "Nachhall",              -40.0f, 6.0f, -3.0f, -9.0f, "dB", 1);
    add ("lowcut",   "Low Cut",                20.0f, 500.0f, 40.0f, 100.0f, "Hz", 0);
    add ("highcut",  "High Cut",               1000.0f, 20000.0f, 9000.0f, 6000.0f, "Hz", 0);
    addPercent ("width",     "Breite", 1.5f, 1.0f);
    addPercent ("mix",       "Mix", 1.0f, 0.3f);
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "bypass", 1 }, "Bypass", false));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "freeze", 1 }, "Freeze", false));
    return l;
}

SteckiProcessor::SteckiProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STECKI_ROOM", createLayout())
{
    for (size_t i = 0; i < raw.size(); ++i)
        raw[i] = apvts.getRawParameterValue (kPresetIds[i]);
    rawMix = apvts.getRawParameterValue ("mix");
    rawFreeze = apvts.getRawParameterValue ("freeze");
    bypass = dynamic_cast<juce::AudioParameterBool*> (apvts.getParameter ("bypass"));
}

stecki::Params SteckiProcessor::readParams() const
{
    stecki::Params p;
    float* dest[12] = { &p.volume, &p.decayS, &p.preDelay, &p.lowMult, &p.highMult, &p.diffusion,
                        &p.firstDelay, &p.firstDb, &p.lateDb, &p.lowCut, &p.highCut, &p.width };
    for (size_t i = 0; i < raw.size(); ++i)
        *dest[i] = raw[i]->load (std::memory_order_relaxed);
    p.freeze = rawFreeze->load (std::memory_order_relaxed) > 0.5f;
    // Bypass blendet weich auf das trockene Signal
    p.mix = bypass->get() ? 0.0f : rawMix->load (std::memory_order_relaxed);
    return p;
}

void SteckiProcessor::prepareToPlay (double sampleRate, int)
{
    reverb.setParams (readParams());
    reverb.prepare (sampleRate);
}

bool SteckiProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet();
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
        && (in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono());
}

void SteckiProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    if (buffer.getNumChannels() < 2 || buffer.getNumSamples() == 0)
        return;
    if (getTotalNumInputChannels() == 1)
        buffer.copyFrom (1, 0, buffer, 0, 0, buffer.getNumSamples());

    reverb.setParams (readParams());
    reverb.process (buffer.getWritePointer (0), buffer.getWritePointer (1), buffer.getNumSamples());
}

double SteckiProcessor::getTailLengthSeconds() const
{
    if (value ("freeze") > 0.5f)
        return std::numeric_limits<double>::infinity();
    return value ("decay") * juce::jmax (1.0f, value ("low")) + value ("predelay") * 0.001;
}

void SteckiProcessor::applyPreset (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) kPresets.size())) return;
    for (size_t i = 0; i < 12; ++i)
    {
        auto* p = apvts.getParameter (kPresetIds[i]);
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (kPresets[(size_t) index].v[i]));
        p->endChangeGesture();
    }
}

void SteckiProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void SteckiProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* SteckiProcessor::createEditor() { return new SteckiEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()     { return new SteckiProcessor(); }
