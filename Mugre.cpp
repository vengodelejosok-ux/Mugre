#include "Comun.h"

static const char* presetNames[] = { "VOZ", "GUITARRA", "BAJO", "BATERIA", "MASTER SUCIO" };
static const char* presetIds[]   = { "mugre", "graves", "medios", "filo", "aplaste", "sala", "mezcla", "salida", "corte" };
static const float presets[5][9] = {
    { 0.35f, -2.0f,  3.0f, 2.0f, 0.60f, 0.25f, 0.80f,  0.0f,  90.0f },
    { 0.75f,  2.0f, -3.0f, 4.0f, 0.35f, 0.15f, 1.00f, -3.0f,  70.0f },
    { 0.55f,  2.0f,  1.0f, 1.0f, 0.55f, 0.00f, 0.85f, -1.0f, 180.0f },
    { 0.30f,  3.0f, -2.0f, 3.0f, 0.70f, 0.35f, 0.70f, -1.0f, 110.0f },
    { 0.15f,  1.0f, -1.0f, 1.5f, 0.30f, 0.05f, 0.60f, -1.0f, 120.0f } };

struct Mugre : Base
{
    juce::IIRFilter split[2], lows[2], mids[2], highs[2], cab[2];
    juce::Reverb room;
    float env = 0;

    Mugre() : Base ("MUGRE", juce::Colour (0xff8c1c13), {
        { "mugre",   "MUGRE",     0, 1, 0.35f, {  40, 105, 130,  95 } },
        { "graves",  "GRAVES",  -12, 12, -2,   { 210, 105, 130,  95 } },
        { "medios",  "MEDIOS",  -12, 12, 3,    { 380, 105, 130,  95 } },
        { "filo",    "FILO",    -12, 12, 2,    { 550, 105, 130,  95 } },
        { "aplaste", "APLASTE",   0, 1, 0.6f,  {  40, 240, 130,  95 } },
        { "sala",    "SALA",      0, 1, 0.25f, { 210, 240, 130,  95 } },
        { "mezcla",  "MEZCLA",    0, 1, 0.8f,  { 380, 240, 130,  95 } },
        { "salida",  "SALIDA",  -24, 12, 0,    { 550, 240, 130,  95 } },
        { "corte",   "CORTE",    40, 300, 90,  {} } }) {}

    void load (int n)
    {
        for (int i = 0; i < 9; ++i)
            if (auto* p = params.getParameter (presetIds[i]))
            {
                p->beginChangeGesture();
                p->setValueNotifyingHost (p->convertTo0to1 (presets[n][i]));
                p->endChangeGesture();
            }
    }

    void prepareToPlay (double rate, int) override
    {
        sr = rate;
        env = 0;
        room.setSampleRate (sr);
        room.reset();
        for (int c = 0; c < 2; ++c) { split[c].reset(); lows[c].reset(); mids[c].reset(); highs[c].reset(); cab[c].reset(); }
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        const float dirt = value ("mugre"), crush = value ("aplaste"), wet = value ("sala"), mix = value ("mezcla");
        const float out = juce::Decibels::decibelsToGain (value ("salida"));
        const int channels = juce::jmin (2, buffer.getNumChannels()), samples = buffer.getNumSamples();
        auto gain = [this] (const char* id) { return juce::Decibels::decibelsToGain (value (id)); };

        for (int c = 0; c < channels; ++c)
        {
            split[c].setCoefficients (juce::IIRCoefficients::makeLowPass (sr, value ("corte")));
            lows[c].setCoefficients  (juce::IIRCoefficients::makeLowShelf (sr, 180.0, 0.7, gain ("graves")));
            mids[c].setCoefficients  (juce::IIRCoefficients::makePeakFilter (sr, 900.0, 0.8, gain ("medios")));
            highs[c].setCoefficients (juce::IIRCoefficients::makeHighShelf (sr, 3500.0, 0.7, gain ("filo")));
            cab[c].setCoefficients   (juce::IIRCoefficients::makeLowPass (sr, 14000.0 - 7000.0 * dirt));
        }

        juce::AudioBuffer<float> dry;
        dry.makeCopyOf (buffer);
        const float drive = 1.0f + 25.0f * dirt * dirt;
        const float up = coeff (0.008f), down = coeff (0.120f);

        for (int i = 0; i < samples; ++i)
        {
            float level = 0;
            for (int c = 0; c < channels; ++c) level = juce::jmax (level, std::abs (buffer.getSample (c, i)));
            env += (level - env) * (level > env ? up : down);

            // Compresor: baja lo que pasa de -24 dB y compensa
            const float over = juce::jmax (0.0f, juce::Decibels::gainToDecibels (env) + 24.0f);
            const float squash = juce::Decibels::decibelsToGain (crush * (7.0f - over * 0.75f));

            for (int c = 0; c < channels; ++c)
            {
                const float in = buffer.getSample (c, i) * squash;
                const float low = split[c].processSingleSampleRaw (in);   // los graves quedan limpios
                float x = in - low;
                x = (std::tanh (x * drive + 0.15f * dirt) - std::tanh (0.15f * dirt)) / std::pow (drive, 0.45f);
                x = cab[c].processSingleSampleRaw (x) + low;
                x = lows[c].processSingleSampleRaw (x);
                x = mids[c].processSingleSampleRaw (x);
                x = highs[c].processSingleSampleRaw (x);
                buffer.setSample (c, i, x);
            }
        }

        juce::Reverb::Parameters r;
        r.roomSize = 0.35f;
        r.damping = 0.6f;
        r.wetLevel = 0.3f * wet;
        r.dryLevel = 0.5f;               // JUCE multiplica el seco por 2
        room.setParameters (r);
        if (channels > 1) room.processStereo (buffer.getWritePointer (0), buffer.getWritePointer (1), samples);
        else              room.processMono (buffer.getWritePointer (0), samples);

        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < samples; ++i)
            {
                const float d = dry.getSample (c, i);
                buffer.setSample (c, i, std::tanh ((d + mix * (buffer.getSample (c, i) - d)) * out));
            }
        meter.store (juce::jmin (1.0f, env * 2.0f));
    }

    juce::AudioProcessorEditor* createEditor() override;
};

struct MugrePanel : Panel
{
    juce::OwnedArray<juce::TextButton> buttons;

    explicit MugrePanel (Mugre& m) : Panel (m)
    {
        for (int n = 0; n < 5; ++n)
        {
            auto* b = buttons.add (new juce::TextButton (presetNames[n]));
            b->setColour (juce::TextButton::buttonColourId, ink);
            b->setColour (juce::TextButton::textColourOffId, paper);
            b->setBounds (30 + n * 134, 385 + (n % 2) * 4, 124, 40);
            b->onClick = [&m, n] { m.load (n); };
            addAndMakeVisible (b);
        }
    }

    void paint (juce::Graphics& g) override
    {
        Panel::paint (g);
        // Franela a cuadros en los costados
        for (auto x : { 0, 692 })
        {
            g.setColour (proc.accent);
            g.fillRect (x, 0, 28, 460);
            g.setColour (ink.withAlpha (0.45f));
            for (int y = 0; y < 460; y += 28) g.fillRect (x, y, 28, 12);
            g.fillRect (x + 8, 0, 10, 460);
        }
        // Cintas de enmascarar
        strip (g, {}, { 20, 14, 100, 24 }, -0.6f, 10.0f, juce::Colour (0xc0cdb98a), ink);
        strip (g, {}, { 600, 14, 100, 24 }, 0.6f, 10.0f, juce::Colour (0xc0cdb98a), ink);
        strip (g, "PRESETS", { 305, 362, 110, 19 }, 0.0f, 14.0f, proc.accent, paper);
    }
};

juce::AudioProcessorEditor* Mugre::createEditor() { return new MugrePanel (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Mugre(); }
