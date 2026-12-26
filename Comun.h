// Parte compartida: parametros, guardado e interfaz fanzine
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>

struct Ctrl { const char* id; const char* name; float lo, hi, def; juce::Rectangle<int> area; };

struct Base : juce::AudioProcessor
{
    std::vector<Ctrl> ctrls;
    juce::String title;
    juce::Colour accent;
    juce::AudioProcessorValueTreeState params;
    std::atomic<float> meter { 0.0f };
    double sr = 44100.0;

    Base (juce::String t, juce::Colour a, std::vector<Ctrl> c)
        : AudioProcessor (BusesProperties()
              .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
              .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
          ctrls (c), title (t), accent (a), params (*this, nullptr, "P", layout (c)) {}

    static juce::AudioProcessorValueTreeState::ParameterLayout layout (const std::vector<Ctrl>& c)
    {
        juce::AudioProcessorValueTreeState::ParameterLayout p;
        for (auto& k : c)
            p.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { k.id, 1 }, k.name,
                       juce::NormalisableRange<float> (k.lo, k.hi, 0.01f), k.def));
        return p;
    }
    float value (const char* id) const { return params.getRawParameterValue (id)->load(); }
    float coeff (float s) const { return 1.0f - std::exp (-1.0f / (s * (float) sr)); }

    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        auto o = l.getMainOutputChannelSet();
        return o == l.getMainInputChannelSet()
            && (o == juce::AudioChannelSet::mono() || o == juce::AudioChannelSet::stereo());
    }
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    void releaseResources() override {}
    const juce::String getName() const override { return title; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& d) override
    {
        if (auto x = params.copyState().createXml()) copyXmlToBinary (*x, d);
    }
    void setStateInformation (const void* d, int n) override
    {
        if (auto x = getXmlFromBinary (d, n)) params.replaceState (juce::ValueTree::fromXml (*x));
    }
};

static const juce::Colour ink (0xff111111), paper (0xffe9e5da);

struct Fanzine : juce::LookAndFeel_V4
{
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float from, float to, juce::Slider&) override
    {
        auto r = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (6);
        const float s = juce::jmin (r.getWidth(), r.getHeight());
        r = r.withSizeKeepingCentre (s, s);
        g.setColour (ink);
        g.fillEllipse (r);
        g.drawEllipse (r.expanded (4).translated (1.5f, -1.0f), 1.5f);
        juce::Path needle;
        needle.addRectangle (-s * 0.03f, -s * 0.46f, s * 0.06f, s * 0.34f);
        g.setColour (paper);
        g.fillPath (needle, juce::AffineTransform::rotation (from + pos * (to - from)).translated (r.getCentre()));
    }
};

struct Panel : juce::AudioProcessorEditor, private juce::Timer
{
    Base& proc;
    Fanzine look;
    juce::OwnedArray<juce::Slider> knobs;
    juce::OwnedArray<juce::AudioProcessorValueTreeState::SliderAttachment> links;
    juce::TextButton kick { "PATEAR EL AMPLI" };

    explicit Panel (Base& b) : AudioProcessorEditor (b), proc (b)
    {
        for (auto& c : proc.ctrls)
        {
            if (c.area.isEmpty()) continue;
            auto* k = knobs.add (new juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox));
            k->setPopupDisplayEnabled (true, true, this);
            k->setLookAndFeel (&look);
            k->setBounds (c.area);
            addAndMakeVisible (k);
            links.add (new juce::AudioProcessorValueTreeState::SliderAttachment (proc.params, c.id, *k));
        }
        if (auto* p = proc.params.getParameter ("patear"))
        {
            kick.setColour (juce::TextButton::buttonColourId, proc.accent);
            kick.setColour (juce::TextButton::textColourOffId, juce::Colours::white);
            kick.setBounds (260, 385, 200, 50);
            addAndMakeVisible (kick);
            kick.onStateChange = [this, p]
            {
                const float v = kick.isDown() ? 1.0f : 0.0f;
                if (p->getValue() != v) p->setValueNotifyingHost (v);
            };
        }
        setSize (720, 460);
        startTimerHz (30);
    }
    ~Panel() override { for (auto* k : knobs) k->setLookAndFeel (nullptr); }

    static void strip (juce::Graphics& g, const juce::String& text, juce::Rectangle<int> a,
                       float angle, float height, juce::Colour back, juce::Colour front)
    {
        juce::Graphics::ScopedSaveState save (g);
        g.addTransform (juce::AffineTransform::rotation (angle, (float) a.getCentreX(), (float) a.getCentreY()));
        g.setColour (back);
        g.fillRect (a);
        g.setColour (front);
        g.setFont (juce::Font (juce::FontOptions (height, juce::Font::bold)));
        g.drawText (text, a, juce::Justification::centred);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (paper);
        juce::Random noise (7);
        g.setColour (ink.withAlpha (0.25f));
        for (int i = 0; i < 2600; ++i)
            g.fillRect (noise.nextInt (720), noise.nextInt (460), 1 + noise.nextInt (2), 1);

        const int n = proc.title.length(), step = juce::jmin (70, 660 / n);
        const int x0 = 360 - n * step / 2;
        for (int i = 0; i < n; ++i)
        {
            auto letter = proc.title.substring (i, i + 1);
            if (letter == " ") continue;
            const auto back = i % 3 == 0 ? ink : (i % 3 == 1 ? juce::Colours::white : proc.accent);
            strip (g, letter, { x0 + i * step, 20 + (i % 2) * 8, step - 6, 66 }, (float) (i % 3 - 1) * 0.08f,
                   (float) step * 0.8f, back, back == juce::Colours::white ? ink : paper);
        }
        int j = 0;
        for (auto& c : proc.ctrls)
            if (! c.area.isEmpty())
                strip (g, c.name, { c.area.getCentreX() - 70, c.area.getBottom() + 2, 140, 22 },
                       (j++ % 2 == 0 ? -0.04f : 0.035f), 16.0f, ink, paper);

        const float m = proc.meter.load();   // barra de actividad
        g.setColour (ink);
        g.fillRect (60, 444, 600, 8);
        g.setColour (proc.accent);
        g.fillRect (60.0f, 444.0f, 600.0f * juce::jlimit (0.0f, 1.0f, m), 8.0f);
    }
    void timerCallback() override { repaint (0, 440, 720, 20); }
};

inline juce::AudioProcessorEditor* Base::createEditor() { return new Panel (*this); }
