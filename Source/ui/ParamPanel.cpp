#include "ParamPanel.h"
#include "../PluginProcessor.h"
#include <cmath>

struct ParamPanel::Row : public juce::MouseListener
{
    sms::ParamSpec spec;
    juce::Label label;
    std::unique_ptr<juce::Slider> slider;
    std::unique_ptr<juce::ComboBox> combo;
    std::function<void()> onRightClick;
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() && onRightClick) onRightClick();
    }
};

static constexpr int kRowH = 50;

ParamPanel::ParamPanel (AudioPluginAudioProcessor& p) : proc (p) {}
ParamPanel::~ParamPanel() = default;

double ParamPanel::toSlider (const sms::ParamSpec& s, double v) const
{
    return s.quant == sms::Quantizer::Pow2 ? std::log2 (std::max (1.0, v)) : v;
}

double ParamPanel::fromSlider (const sms::ParamSpec& s, double v) const
{
    return s.quant == sms::Quantizer::Pow2 ? std::pow (2.0, std::round (v)) : v;
}

void ParamPanel::rebuild()
{
    rows.clear();
    builtFor = proc.getModelId();
    const auto& schema = proc.schemaFor (builtFor);
    for (auto& spec : schema.specs)
    {
        if (spec.tier != sms::Tier::Analysis) continue;
        auto r = std::make_unique<Row>();
        r->spec = spec;
        r->label.setText (spec.label, juce::dontSendNotification);
        r->label.setFont (juce::FontOptions (12.5f));
        r->label.setColour (juce::Label::textColourId, juce::Colours::white.withAlpha (0.85f));
        r->label.setMinimumHorizontalScale (0.7f);
        addAndMakeVisible (r->label);
        const std::string id = spec.id;
        if (spec.type == sms::ParamType::Choice)
        {
            r->combo = std::make_unique<juce::ComboBox>();
            for (int i = 0; i < (int) spec.choices.size(); ++i) r->combo->addItem (spec.choices[(size_t) i], i + 1);
            r->combo->onChange = [this, id, c = r->combo.get()] {
                if (! updating) proc.setParam (id, c->getSelectedId() - 1);
            };
            r->combo->addMouseListener (r.get(), true);
            addAndMakeVisible (*r->combo);
        }
        else
        {
            auto* sl = new juce::Slider (juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight);
            r->slider.reset (sl);
            sl->setTextBoxStyle (juce::Slider::TextBoxRight, false, 72, 20);
            if (spec.quant == sms::Quantizer::Pow2)
            {
                sl->textFromValueFunction = [] (double v) { return juce::String ((int) std::pow (2.0, std::round (v))); };
                sl->valueFromTextFunction = [] (const juce::String& t) { return std::log2 (std::max (1.0, t.getDoubleValue())); };
            }
            else if (spec.type == sms::ParamType::Float)
            {
                const int dec = spec.step >= 0.01 ? 2 : spec.step >= 0.001 ? 3 : 4;
                sl->setNumDecimalPlacesToDisplay (dec);
            }
            sl->setTextValueSuffix (spec.unit.empty() || spec.unit == "samples" ? "" : " " + spec.unit);
            sl->setDoubleClickReturnValue (true, toSlider (spec, spec.def)); // double-click = default
            sl->onValueChange = [this, id, sl, spec] {
                if (! updating) proc.setParam (id, fromSlider (spec, sl->getValue()));
            };
            sl->addMouseListener (r.get(), true);
            addAndMakeVisible (*sl);
        }
        r->onRightClick = [this, id, row = r.get()] {
            if (onContextMenu) onContextMenu (id, row->slider ? (juce::Component&) *row->slider : (juce::Component&) *row->combo);
        };
        rows.push_back (std::move (r));
    }
    refresh();
    resized();
}

void ParamPanel::refresh()
{
    if (builtFor != proc.getModelId()) { rebuild(); return; }
    const juce::ScopedValueSetter<bool> svs (updating, true);
    const auto& schema = proc.schemaFor (builtFor);
    const auto& values = proc.getParams();
    const auto ctx = proc.constraintContext();
    const auto warnings = proc.currentWarnings();
    for (auto& r : rows)
    {
        const double v = values.count (r->spec.id) ? values.at (r->spec.id) : r->spec.def;
        juce::String warn;
        for (auto& w : warnings) if (w.id == r->spec.id) warn = w.message;
        const bool learning = r->spec.id == learnId;
        r->label.setColour (juce::Label::textColourId, learning ? juce::Colours::orange
                                                                : warn.isNotEmpty() ? juce::Colours::yellow : juce::Colours::white.withAlpha (0.85f));
        r->label.setTooltip (warn.isNotEmpty() ? warn : juce::String ("Right-click the control for MIDI Learn"));
        const auto cc = proc.midiLabelFor ("param:" + r->spec.id);
        r->label.setText (juce::String (r->spec.label) + (cc.isNotEmpty() ? "   [" + cc + "]" : juce::String()), juce::dontSendNotification);
        if (r->combo) r->combo->setSelectedId ((int) v + 1, juce::dontSendNotification);
        if (r->slider)
        {
            auto range = sms::ConstraintSolver::dynamicRange (schema, values, r->spec, ctx);
            double interval = r->spec.type == sms::ParamType::Int ? 1.0 : r->spec.step;
            double lo = toSlider (r->spec, range.min), hi = toSlider (r->spec, range.max);
            if (r->spec.quant == sms::Quantizer::Pow2) interval = 1.0;
            if (r->spec.quant == sms::Quantizer::Odd) interval = 2.0;
            if (hi <= lo) hi = lo + interval; // keep the slider usable even when the range collapses
            r->slider->setRange (lo, hi, interval);
            r->slider->setValue (toSlider (r->spec, v), juce::dontSendNotification);
            r->slider->setColour (juce::Slider::textBoxTextColourId, warn.isNotEmpty() ? juce::Colours::yellow : juce::Colours::white);
            r->slider->setTooltip (warn);
        }
    }
    repaint();
}

int ParamPanel::preferredHeight() const { return (int) rows.size() * kRowH + 8; }

void ParamPanel::resized()
{
    auto b = getLocalBounds().reduced (8, 4);
    for (auto& r : rows)
    {
        auto row = b.removeFromTop (kRowH);
        r->label.setBounds (row.removeFromTop (20));
        auto ctl = row.removeFromTop (24);
        if (r->slider) r->slider->setBounds (ctl);
        if (r->combo) r->combo->setBounds (ctl.removeFromLeft (180));
    }
}

void ParamPanel::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff22222b));
}
