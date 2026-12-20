#include "PluginEditor.h"
#include "ConsoleHardware.h"
#include "FrameClock.h"
#include "ToneFiles.h"

namespace
{
using namespace juce;
using Processor = AdvancedVSTiAudioProcessor;
using Rect = Rectangle<int>;
using State = AudioProcessorValueTreeState;

const Colour canvas (0xff101419), panel (0xff1c222a), edge (0xff303943), ink (0xfff1f4f6),
             muted (0xffa7b3bf), dark (0xff10151b), soft (0xff29323c);

Font type (float h, bool bold = false)
{
    return Font (FontOptions ("Segoe UI", h, bold ? Font::bold : Font::plain));
}

void drawCaption (Graphics& g, Rect area, const String& str, float h, Colour colour,
           Justification pos = Justification::centredLeft, bool bold = false)
{
    g.setColour (colour);
    g.setFont (type (h, bold));
    g.drawText (str, area, pos, true);
}

void sheet (Graphics& g, Rect area, Colour fill, Colour border, float radius = 7.0f)
{
    auto r = area.toFloat().reduced (0.5f);
    g.setColour (fill);
    g.fillRoundedRectangle (r, radius);
    g.setColour (border);
    g.drawRoundedRectangle (r, radius, 1.0f);
}

Rect cell (Rect area, int index, int count, int gap = 0)
{
    const int width = area.getWidth() + gap;
    const int x0 = index * width / count;
    const int x1 = (index + 1) * width / count;
    return { area.getX() + x0, area.getY(), x1 - x0 - gap, area.getHeight() };
}

struct Style final : mutagenConsole::Feel
{
    explicit Style (Colour a) : accent (a)
    {
        setColour (PopupMenu::backgroundColourId, panel);
        setColour (PopupMenu::textColourId, ink);
        setColour (PopupMenu::highlightedBackgroundColourId, accent.withAlpha (0.23f));
        setColour (PopupMenu::highlightedTextColourId, ink);
        setColour (ComboBox::textColourId, ink);
        setColour (Slider::textBoxTextColourId, accent);
        setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
        setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
        setColour (TextEditor::backgroundColourId, dark);
        setColour (TextEditor::textColourId, ink);
        setColour (TextEditor::focusedOutlineColourId, accent);
        setColour (TooltipWindow::backgroundColourId, soft);
        setColour (TooltipWindow::textColourId, ink);
        setColour (TooltipWindow::outlineColourId, edge);
    }

    Font getComboBoxFont (ComboBox& box) override { return type (box.getHeight() > 34 ? 17.0f : 15.0f, true); }
    Font getPopupMenuFont() override { return type (16.0f); }

    void positionComboBoxText (ComboBox& c, Label& label) override
    {
        label.setBounds (8, 0, c.getWidth() - 31, c.getHeight());
        label.setFont (getComboBoxFont (c));
        label.setMinimumHorizontalScale (0.88f);
    }

    void drawComboBox (Graphics& g, int w, int h, bool down, int, int, int, int, ComboBox& c) override
    {
        sheet (g, { 0, 0, w, h }, dark, down || c.hasKeyboardFocus (true) || c.isMouseOver (true) ? accent : Colour (0xff3f4b58), 5);
        const auto x = (float) w - 16.0f, y = (float) h * 0.5f;
        Path p;
        p.startNewSubPath (x - 4, y - 2);
        p.lineTo (x, y + 2);
        p.lineTo (x + 4, y - 2);
        g.setColour (accent);
        g.strokePath (p, PathStrokeType (1.6f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    Label* createSliderTextBox (Slider& s) override
    {
        auto* label = LookAndFeel_V4::createSliderTextBox (s);
        label->setFont (type (14, true));
        label->setMinimumHorizontalScale (0.86f);
        label->setBorderSize (BorderSize<int> (0));
        return label;
    }

    void drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos,
                           float start, float end, Slider& s) override
    {
        const bool hot = s.isMouseOverOrDragging() || s.hasKeyboardFocus (true);
        const float cx = x + w * .5f, cy = y + h * .5f;
        const float r = jmin (47.0f, .5f * jmin (w, h) - 2.5f);
        if (r < 6) return;
        const float angle = start + pos * (end - start);
        const auto point = [=] (float a, float distance)
        {
            return Point<float> (cx + std::sin (a) * distance, cy - std::cos (a) * distance);
        };
        const float line = jlimit (2.2f, 4.2f, r * .105f);
        const float outer = r - (r >= 32 ? 5 : 0);
        if (r >= 32)
        {
            for (int i = 0; i <= 20; ++i)
            {
                const auto a = start + (end - start) * i / 20.0f;
                g.setColour (i % 5 == 0 ? muted : Colour (0xff536271));
                g.drawLine ({ point (a, r - 1.0f), point (a, r + (i % 5 == 0 ? 1.8f : .3f)) }, 1.2f);
            }
        }
        auto arc = [&] (float from, float to, Colour col)
        {
            if (std::abs (to - from) < .001f) return;
            Path path;
            path.addCentredArc (cx, cy, outer, outer, 0, from, to, true);
            g.setColour (col);
            g.strokePath (path, PathStrokeType (line, PathStrokeType::curved, PathStrokeType::rounded));
        };
        arc (start, end, Colour (0xff414b57));
        const auto origin = s.getMinimum() < 0 ? (float) s.valueToProportionOfLength (0) : 0.0f;
        arc (start + origin * (end - start), angle, hot ? accent.brighter (.35f) : accent);
        const float cap = outer - line - 1.6f;
        mutagenConsole::knob (g,cx,cy,cap,angle,hot ? accent : ink);
    }

    Colour accent;
};

struct Key final : Button
{
    enum Kind { normal, tab, back, next, listen, stop, bypass };
    Key (String name, Colour a, Kind k = normal) : Button (name), accent (a), kind (k)
    {
        setButtonText (name);
        setMouseCursor (MouseCursor::PointingHandCursor);
    }
    void paintButton (Graphics& g, bool hover, bool pressed) override
    {
        const bool on = getToggleState();
        auto area = getLocalBounds();
        const bool hot = (hover || pressed || hasKeyboardFocus (false)) && isEnabled();
        if (kind == tab)
        {
            if (hot || on)
            {
                g.setColour (accent.withAlpha (on ? .09f : .04f));
                g.fillRect (area);
            }
            if (on)
            {
                g.setColour (accent);
                g.fillRect (area.removeFromBottom (3));
            }
            auto tabArea=getLocalBounds().reduced(4,0);
            const auto caption=getButtonText()=="Arpeggiator" && tabArea.getWidth()<98 ? String ("Arp") : getButtonText();
            const auto icon=mutagenIcons::forCaption(getButtonText());
            const int slot=icon==mutagenIcons::Symbol::none ? 0 : 18;
            const int w=jmin(tabArea.getWidth(),slot+1+roundToInt(GlyphArrangement::getStringWidth(type(14.8f,true),caption)));
            tabArea=tabArea.withSizeKeepingCentre(w,tabArea.getHeight());
            if (slot) mutagenIcons::draw(g,icon,tabArea.removeFromLeft(slot).withWidth(15).toFloat(),on ? accent:muted);
            g.setColour(on || hot ? ink:muted);g.setFont(type(14.8f,true));
            g.drawFittedText(caption,tabArea,Justification::centred,1,.76f);
            return;
        }
        const auto highlight = kind == stop ? Colour (0xffff968c) : accent;
        const auto fg = ! isEnabled() ? muted.withAlpha (.45f) : (on || hot || kind == listen ? highlight : ink);
        mutagenConsole::press (g,area,highlight,on || kind==listen,hot,pressed);
        if (kind == back || kind == next)
        {
            const float x = getWidth() * .5f, y = getHeight() * .5f, dir = kind == back ? -1.0f : 1.0f;
            Path arrow;
            arrow.startNewSubPath (x - 2*dir, y - 5);
            arrow.lineTo (x + 3*dir, y);
            arrow.lineTo (x - 2*dir, y + 5);
            g.setColour (fg);
            g.strokePath (arrow, PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));
            return;
        }
        if (kind==listen || kind==stop || kind==bypass || getButtonText()=="Random")
        {
            using mutagenIcons::Symbol;
            const auto symbol=kind==listen ? Symbol::play : kind==stop ? Symbol::stop :
                              kind==bypass ? Symbol::power : Symbol::random;
            const int size = getWidth()<72 ? 10:14;
            const int room = jmin(getWidth()-6, size+7+roundToInt(GlyphArrangement::getStringWidth(type(getWidth()<78 ? 13.f:14.5f,true),getButtonText())));
            area=area.withSizeKeepingCentre(room,area.getHeight()).translated(0,pressed?1:0);
            mutagenIcons::draw(g,symbol,area.removeFromLeft(size).toFloat(),kind==bypass && !on ? muted:highlight);
            area.removeFromLeft(3);
        }
        g.setFont(type(getWidth() < 78 ? 13.f : 14.5f,true));
        g.setColour(fg);
        g.drawFittedText(getButtonText(),area,Justification::centred,1,.8f);
    }
    Colour accent;
    Kind kind;
};

struct Dial final : Slider
{
    Dial (String parameter, String name, Processor& processor, int note)
        : id (std::move (parameter)), owner (processor), preview (note)
    {
        setName (name);
        setSliderStyle (RotaryHorizontalVerticalDrag);
        setRotaryParameters (MathConstants<float>::pi * 1.24f, MathConstants<float>::pi * 2.76f, true);
        setTextBoxStyle (TextBoxBelow, false, 88, 20);
        setMouseDragSensitivity (155);
        setMouseCursor (MouseCursor::UpDownResizeCursor);
        setScrollWheelEnabled (false);
        setTooltip (name + "   Â/   Shift for fine adjustment   Â/   Double-click to reset");
    }
    void mouseDown (const MouseEvent& event) override
    {
        if (preview >= 0 && event.mods.isLeftButtonDown()) owner.previewDrumPad (preview);
        setMouseDragSensitivity (event.mods.isShiftDown() ? 1000 : 155);
        Slider::mouseDown (event);
    }
    void mouseDrag (const MouseEvent& event) override
    {
        setMouseDragSensitivity (event.mods.isShiftDown() ? 1000 : 155);
        Slider::mouseDrag (event);
    }

    bool isTime() const
    {
        return id.startsWith ("AMP") && id != "AMPSUSTAIN"
            || id.startsWith ("FILT") && (id.endsWith ("ATTACK") || id.endsWith ("RELEASE") || id.endsWith ("DECAY"))
            || id == "DELAYTIME" || id == "OSCGATE" || id == "PORTAMENTO"
            || id == "VIBDELAY" || id == "VIBFADE"
            || id.containsIgnoreCase ("SUSTAIN_") || id.containsIgnoreCase ("RELEASE_")
            || id.startsWith ("VECPADATTACK_");
    }
    bool isPercent() const
    {
        return getMinimum() >= 0.0 && getMaximum() <= 1.51 && ! isTime()
               && ! id.endsWith ("RATE") && ! id.startsWith ("RESONANCE") && id != "DETUNE";
    }
    String getTextFromValue (double v) override
    {
        if (id.startsWith ("VECPADTUNE_")) return String (v, 2) + " st";
        if (id.startsWith ("VECPADSUSTAIN_") && v >= 119.995) return "Full hit";
        if (id.startsWith ("VECPADATTACK_")) return String (v * 1000.0, v < .01 ? 2 : 1) + " ms";
        if (isTime()) return v < 1 ? String (roundToInt (v*1000)) + " ms" : String (v, 2) + " s";
        if (id.startsWith ("CUTOFF") || id.endsWith ("FREQ"))
            return v >= 1000 ? String (v / 1000, 2) + " kHz" : String (roundToInt (v)) + " Hz";
        if (id.endsWith ("RATE") || id == "PADMOTION") return String (v, 2) + " Hz";
        if (id.endsWith ("GAIN")) return String (v, 1) + " dB";
        if (id == "PITCHOFFSET" || id == "BENDRANGE") return String (v, id == "BENDRANGE" ? 0 : 2) + " st";
        if (id == "VIBDEPTH" || id == "WHEELDEPTH") return String (v, 1) + " ct";
        if (id.endsWith ("SEMITONE") || id.startsWith ("DRUMTUNE")) return String (v, 1) + " st";
        if (getInterval() == 1.0) return String (roundToInt (v));
        if (isPercent()) return String (v*100.0, std::abs (v) < .1 ? 1 : 0) + " %";
        return String (v, id.contains ("DETUNE") ? 3 : 2);
    }
    double getValueFromText (const String& value) override
    {
        auto t = value.trim().toLowerCase();
        if (id.startsWith ("VECPADSUSTAIN_") && t.startsWith ("full")) return 120.0;
        double v = t.getDoubleValue();
        if (t.contains ("khz") || t.endsWith ("k")) return v*1000;
        if (t.endsWith ("ms")) return v/1000;
        if (id.startsWith ("VECPADATTACK_") && ! t.endsWith ("s")) return v/1000;
        if (t.endsWith ("%") || (isPercent() && id != "PADMOTION")) return v/100;
        return v;
    }
    String id;
    Processor& owner;
    int preview;
};


// A single virtualised list covers the pad grid while digging through a pack.
// The selected pad, tuning, envelope and level stay accessible underneath it.
struct PadLibrary final : Component, private ListBoxModel
{
    PadLibrary (Processor& owner, Colour colour, std::function<void(int)> audition)
        : processor (owner), accent (colour), onChoice (std::move (audition)),
          kit ("Use kit sound", accent), done ("Done", accent), list ("Samples", this)
    {
        addAndMakeVisible (list);
        addAndMakeVisible (search);
        addAndMakeVisible (packs);
        addAndMakeVisible (kit);
        addAndMakeVisible (done);
        list.setRowHeight (30);
        list.setColour (ListBox::backgroundColourId, dark);
        list.setMultipleSelectionEnabled (false);
        search.setName ("Search samples");
        search.setFont (type (16));
        search.setTextToShowWhenEmpty ("Search by name or slot", muted);
        search.onTextChange = [this] { filter(); };
        search.onEscapeKey = [this] { setVisible (false); };
        search.onReturnKey = [this]
        {
            if (! rows.empty()) list.selectRow (0);
            list.grabKeyboardFocus();
        };
        packs.setName ("Sample pack");
        packs.setScrollWheelEnabled (false);
        packs.onChange = [this] { filter(); };
        kit.setTooltip ("Restore only this pad from the current kit");
        kit.onClick = [this] { choose (0); setVisible (false); };
        done.onClick = [this] { setVisible (false); };
    }
    ~PadLibrary() override { list.setModel (nullptr); }

    void open (int pad)
    {
        index = pad;
        packs.clear (dontSendNotification);
        StringArray groups;
        for (const auto& entry : processor.personalPadChoices (index))
            groups.addIfNotAlreadyThere (entry.group);
        groups.sortNatural();
        packs.addItem ("All packs", 1);
        packs.addItemList (groups, 2);
        packs.setSelectedId (1, dontSendNotification);
        search.setText ({}, false);
        filter();
        setVisible (true);
        toFront (false);
        if (isShowing()) search.grabKeyboardFocus();
    }
    void filter()
    {
        const ScopedValueSetter<bool> block (updating, true);
        const auto& choices = processor.personalPadChoices (index);
        const auto state = processor.getExternalPadState (index);
        const auto query = search.getText().trim();
        const auto group = packs.getSelectedId() == 1 ? String() : packs.getText();
        int active = -1;
        rows.clear();
        list.deselectAllRows();
        for (int i = 0; i < (int) choices.size(); ++i)
        {
            const auto& item = choices[(size_t) i];
            if (group.isNotEmpty() && item.group != group) continue;
            if (query.isNotEmpty() && ! item.title.containsIgnoreCase (query)
                && ! item.group.containsIgnoreCase (query) && String (i + 1) != query) continue;
            if (state.personalSlot == i + 1) active = (int) rows.size();
            rows.push_back (i + 1);
        }
        list.updateContent();
        if (active >= 0) list.selectRow (active);
        else list.setVerticalPosition (0.0);
        kit.setEnabled (state.personalSlot != 0);
        repaint();
    }
    void choose (int slot)
    {
        processor.selectPersonalPadSample (index, slot);
        kit.setEnabled (slot != 0);
        onChoice (index);
    }
    bool keyPressed (const KeyPress& key) override
    {
        if (key != KeyPress::escapeKey) return false;
        setVisible (false);
        return true;
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (14, 11);
        auto bar = r.removeFromTop (35);
        done.setBounds (bar.removeFromRight (79));
        bar.removeFromRight (8);
        kit.setBounds (bar.removeFromRight (132));
        bar.removeFromRight (12);
        packs.setBounds (bar.removeFromLeft (235));
        bar.removeFromLeft (10);
        search.setBounds (bar);
        r.removeFromTop (10);
        status = r.removeFromBottom (27);
        list.setBounds (r);
    }
    void paint (Graphics& g) override
    {
        g.fillAll (canvas);
        sheet (g, getLocalBounds(), panel, edge);
        drawCaption (g, status, String (getNumRows()) + (getNumRows() == 1 ? " sound" : " sounds"),
                     15, accent, Justification::centredLeft, true);
        drawCaption (g, status, "Select to audition and assign     /     Double-click to close", 14, muted, Justification::centredRight);
    }
    void paintOverChildren (Graphics& g) override
    {
        if (rows.empty()) drawCaption (g, list.getBounds(), "No matching samples", 18, muted, Justification::centred);
    }
    int getNumRows() override { return (int) rows.size(); }
    void paintListBoxItem (int row, Graphics& g, int width, int height, bool selected) override
    {
        if (! isPositiveAndBelow (row, getNumRows())) return;
        const auto slot = rows[(size_t) row];
        const auto& entry = processor.personalPadChoices (index)[(size_t) slot - 1];
        g.fillAll (selected ? accent.withAlpha (.2f) : (row % 2 == 0 ? dark : panel));
        if (selected) { g.setColour (accent); g.fillRect (0, 0, 3, height); }
        auto r = Rect (0, 0, width, height).reduced (12, 0);
        drawCaption (g, r.removeFromLeft (65), String (slot).paddedLeft ('0', 4), 14, selected ? accent : muted);
        drawCaption (g, r.removeFromRight (225), entry.group, 14, muted, Justification::centredRight);
        drawCaption (g, r, entry.title, 16, selected ? accent : ink, Justification::centredLeft, true);
    }
    void selectedRowsChanged (int row) override
    {
        if (! updating && isPositiveAndBelow (row, getNumRows())) choose (rows[(size_t) row]);
    }
    void listBoxItemDoubleClicked (int, const MouseEvent&) override { setVisible (false); }
    void returnKeyPressed (int) override { setVisible (false); }

    Processor& processor;
    Colour accent;
    std::function<void(int)> onChoice;
    Key kit, done;
    TextEditor search;
    ComboBox packs;
    std::vector<int> rows;
    int index = 0;
    bool updating = false;
    Rect status;
    ListBox list;
};

struct Control : Component
{
    Control (Processor& p, Style& lf, const String& id, const String& title, int preview = -1)
        : name (title)
    {
        setName (id);
        auto* parameter = p.apvts.getParameter (id);
        jassert (parameter != nullptr);
        if (auto* list = dynamic_cast<AudioParameterChoice*> (parameter))
        {
            combo = std::make_unique<ComboBox>();
            combo->setName (title);
            combo->setTooltip (id == "SESSIONVOICE" ? "Choose a Session voice for new notes, or Original to use the Source bank."
                : id == "SAMPLEBANK" && p.apvts.getParameter ("SESSIONVOICE") != nullptr
                ? "Select Original under Session to hear this bank." : parameter->getName (60));
            combo->addItemList (list->choices, 1);
            combo->setScrollWheelEnabled (false);
            addAndMakeVisible (*combo);
            choiceAttachment = std::make_unique<State::ComboBoxAttachment> (p.apvts, id, *combo);
        }
        else if (dynamic_cast<AudioParameterBool*> (parameter))
        {
            button = std::make_unique<Key> (title, lf.accent, Key::bypass);
            button->setClickingTogglesState (true);
            button->setTooltip (id == "OSCFULLNOTE"
                ? "Bypass the timed note gate. Hold the note until MIDI note-off, then play the envelope release."
                : parameter->getName (60));
            addAndMakeVisible (*button);
            buttonAttachment = std::make_unique<State::ButtonAttachment> (p.apvts, id, *button);
        }
        else if (parameter)
        {
            dial = std::make_unique<Dial> (id, title, p, preview);
            if (id.startsWith ("MATRIX"))
            {
                dial->setSliderStyle (Slider::LinearHorizontal);
                dial->setColour (Slider::thumbColourId, lf.accent);
                dial->setColour (Slider::trackColourId, lf.accent.withAlpha (.6f));
                dial->setMouseCursor (MouseCursor::LeftRightResizeCursor);
            }
            addAndMakeVisible (*dial);
            sliderAttachment = std::make_unique<State::SliderAttachment> (p.apvts, id, *dial);
            dial->setDoubleClickReturnValue (true, parameter->convertFrom0to1 (parameter->getDefaultValue()));
            // Drag in perceptually useful increments without changing host automation.
            if (id.startsWith ("MODE_") && dial->getMaximum() == 16000)
                dial->setSkewFactorFromMidPoint (800.0);
            else if (id.startsWith ("MODE_") && dial->getMaximum() == 5000)
                dial->setSkewFactorFromMidPoint (600.0);
            else if (id.startsWith ("CUTOFF")) dial->setSkewFactorFromMidPoint (1500.0);
            else if (id == "PORTAMENTO" || id == "VIBDELAY" || id == "VIBFADE")
                dial->setSkewFactorFromMidPoint (.16);
            else if (id == "VIBDEPTH" || id == "WHEELDEPTH")
                dial->setSkewFactorFromMidPoint (22.0);
            else if (id == "OSCGATE" || id == "DELAYTIME") dial->setSkewFactorFromMidPoint (.4);
            else if (dial->isTime() && dial->getMaximum() == 10) dial->setSkewFactorFromMidPoint (.35);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds();
        if (dial)
        {
            r.removeFromTop (dial->isHorizontal() ? 14 : 19);
            dial->setBounds (r);
            const auto width = jmin (92, r.getWidth());
            const auto height = dial->isHorizontal() ? 16 : 19;
            if (dial->getTextBoxWidth()!=width || dial->getTextBoxHeight()!=height)
                dial->setTextBoxStyle (Slider::TextBoxBelow, false, width, height);
        }
        if (combo || button)
        {
            auto box = r.withSizeKeepingCentre (r.getWidth()-6, jmin (58, r.getHeight()));
            label = box.removeFromTop (20);
            box.removeFromBottom (3);
            if (combo) combo->setBounds (box);
            if (button) button->setBounds (box);
        }
    }
    void paint (Graphics& g) override
    {
        if (dial)
            drawCaption (g, getLocalBounds().removeFromTop (19), name, getWidth() < 82 ? 13.0f : 15.0f,
                  ink, Justification::centred, true);
        if (combo) drawCaption (g, label, name, 13.5f, muted, Justification::centredLeft, true);
    }

    String name;
    Rect label;
    std::unique_ptr<Dial> dial;
    std::unique_ptr<ComboBox> combo;
    std::unique_ptr<Key> button;
    std::unique_ptr<State::SliderAttachment> sliderAttachment;
    std::unique_ptr<State::ComboBoxAttachment> choiceAttachment;
    std::unique_ptr<State::ButtonAttachment> buttonAttachment;
};

struct Envelope : Component, SettableTooltipClient
{
    Envelope (Processor& p, String prefix, Colour col)
        : accent (col), meter(p.editorEnvelope[prefix=="AMP"?0u:1u])
    {
        int i = 0;
        for (auto id : { "ATTACK", "DECAY", "SUSTAIN", "RELEASE" })
        {
            controls[(size_t)i] = p.apvts.getParameter (prefix + id);
            params[(size_t)i++] = p.apvts.getRawParameterValue (prefix + id);
        }
        controls[4] = p.apvts.getParameter ("ENVCURVE");
        params[4] = p.apvts.getRawParameterValue ("ENVCURVE");
        params[5] = p.apvts.getRawParameterValue ("LOGENV");
        setTooltip ("Drag attack, decay / sustain or release. Scroll for curve. Double-click to reset.");
        setName (prefix+" envelope");
        setComponentID ("mutagen.envelope."+prefix);
        refresh();
    }
    ~Envelope() override { finish(); }
    void refresh()
    {
        std::array<float, 6> values {};
        for (size_t i = 0; i < values.size(); ++i) if (params[i]) values[i] = params[i]->load();
        if (values != envelope) { envelope = values; repaint(); }
        const float target=meter.exchange(0.f,std::memory_order_relaxed);
        const float value=jmax(live*.76f,target);
        if (value!=live) {live=value<.001f?0.f:value;repaint();}
    }
    Rectangle<float> bounds() const {return getLocalBounds().reduced(14,13).toFloat();}
    int findHandle(Point<float> at) const
    {
        int best=-1;
        float distance=16.f;
        for (int i=0;i<3;++i)
        {
            const float d=points[(size_t)i].getDistanceFrom(at);
            if(d<distance) {best=i;distance=d;}
        }
        return best;
    }
    void mouseMove (const MouseEvent& e) override
    {
        hover=findHandle(e.position);
        setMouseCursor(hover<0?MouseCursor::NormalCursor:MouseCursor::DraggingHandCursor);
        repaint();
    }
    void mouseExit (const MouseEvent&) override {hover=-1;repaint();}
    void finish()
    {
        for (auto* control:active) if (control)control->endChangeGesture();
        active={};drag=-1;
    }
    void mouseDown(const MouseEvent& e) override
    {
        finish();
        drag=findHandle(e.position);
        if(drag<0)return;
        start=points[(size_t)drag];
        active[0]=controls[drag==2?3u:(size_t)drag];
        if(drag==1)active[1]=controls[2];
        for(auto* control:active) if(control)
        {
            control->beginChangeGesture();
            if(e.getNumberOfClicks()>1)control->setValueNotifyingHost(control->getDefaultValue());
        }
        if(e.getNumberOfClicks()>1)finish();
        refresh();
    }
    void mouseDrag(const MouseEvent& e) override
    {
        if(drag<0 || !active[0])return;
        const auto r=bounds();
        const auto pt=start+e.getOffsetFromDragStart().toFloat()*(e.mods.isShiftDown()?.15f:1.f);
        const float x=jlimit(.001f,.999f,(pt.x-r.getX())/r.getWidth());
        const auto a=std::sqrt(envelope[0]), d=std::sqrt(envelope[1]), rel=std::sqrt(envelope[3]);
        const auto seconds=drag==0?x*(d+rel+.8f)/(1.f-x)
                         :drag==1?jmax(0.f,x*(rel+.8f)/(1.f-x)-a)
                         :(1.f-x)*(a+d+.8f)/x;
        active[0]->setValueNotifyingHost(active[0]->convertTo0to1(jlimit(.001f,10.f,seconds*seconds)));
        if(active[1])
        {
            const float value=jlimit(0.f,1.f,(r.getBottom()-pt.y)/r.getHeight());
            float lo=0.f, hi=1.f;
            for(int i=0; i<18; ++i)
            {
                const auto v=(lo+hi)*.5f;
                if(MusicalContour::classic(v,envelope[4])<value)lo=v;else hi=v;
            }
            active[1]->setValueNotifyingHost(envelope[5]>=.5f || value<=0 || value>=1?value:(lo+hi)*.5f);
        }
        refresh();
    }
    void mouseUp(const MouseEvent&) override {finish();repaint();}
    void mouseWheelMove(const MouseEvent& e,const MouseWheelDetails& w) override
    {
        if(auto* shape=controls[4])
        {
            shape->beginChangeGesture();
            shape->setValueNotifyingHost(jlimit(0.f,1.f,shape->getValue()+w.deltaY*(e.mods.isShiftDown()?.04f:.25f)));
            shape->endChangeGesture(); refresh();
        }
    }
    void paint (Graphics& g) override
    {
        auto b = getLocalBounds().reduced (4, 5);
        sheet (g, b, dark, edge, 4);
        const auto r = b.reduced (10, 8).toFloat();
        g.setColour (edge);
        for (int j=1; j<4; ++j) g.drawHorizontalLine (roundToInt (r.getY()+r.getHeight()*j/4), r.getX(), r.getRight());
        const auto a = std::sqrt (envelope[0]), d = std::sqrt (envelope[1]), rel = std::sqrt (envelope[3]);
        const auto scale = r.getWidth() / (a + d + rel + .8f);
        MusicalContour contour;
        contour.set (envelope[4]);
        const bool logMode = envelope[5] >= .5f;
        const auto level = [this,logMode] (float x) { return logMode ? x : MusicalContour::classic (x, envelope[4]); };
        const float y = r.getBottom() - r.getHeight()*level (envelope[2]);
        const Point<float> peak (r.getX() + a*scale, r.getY()), sustain (peak.x+d*scale, y), end (r.getRight()-rel*scale, y);
        Path p;
        p.startNewSubPath (r.getBottomLeft());
        auto segment = [&] (float x0, float x1, float from, float to, bool rising)
        {
            for (int i = 1; i <= 64; ++i)
            {
                const float t = i / 64.0f;
                float fraction = logMode ? (rising ? contour.attack (t) : 1.0f - contour.tail (t)) : t;
                p.lineTo (x0 + (x1 - x0) * t, r.getBottom() - r.getHeight() * level (from + (to - from) * fraction));
            }
        };
        segment (r.getX(), peak.x, 0, 1, true);
        segment (peak.x, sustain.x, 1, envelope[2], false);
        p.lineTo (end);
        segment (end.x, r.getRight(), envelope[2], 0, false);
        g.setColour (accent);
        g.strokePath (p, PathStrokeType (1.8f));
        p.closeSubPath();
        g.setGradientFill (ColourGradient (accent.withAlpha (.25f), 0, r.getY(), accent.withAlpha (.02f), 0, r.getBottom(), false));
        g.fillPath (p);
        points={peak,sustain,end};
        if(live>.001f)
        {
            const auto meterY=r.getBottom()-r.getHeight()*jlimit(0.f,1.f,live);
            g.setColour(Colour(0xff71e7ca).withAlpha(.58f));
            g.drawLine(r.getX(),meterY,r.getRight(),meterY,1.f);
            g.fillRoundedRectangle(r.getRight()+3,meterY,3.f,r.getBottom()-meterY,1.5f);
        }
        for(int i=0;i<3;++i)
        {
            const auto centre=points[(size_t)i];
            const float diameter=i==drag || i==hover?13.f:10.f;
            const auto node=Rectangle<float>(diameter,diameter).withCentre(centre);
            g.setColour(dark);g.fillEllipse(node.expanded(1.5f));
            g.setColour(i==hover||i==drag?ink:accent);g.fillEllipse(node);
            g.setColour(dark);g.fillEllipse(node.reduced(3));
        }
        const int focus=drag>=0?drag:hover;
        if (focus>=0)
        {
            const String time=String(envelope[focus==2?3u:(size_t)focus]*1000.f,1)+" ms";
            const String msg=focus==0?"Attack   "+time:focus==2?"Release   "+time:
                  "Decay   "+time+"    Sustain   "+String(envelope[2]*100.f,1)+"%";
            auto box=b.reduced(6,3).removeFromBottom(18);
            g.setColour(dark.withAlpha(.91f));g.fillRoundedRectangle(box.toFloat(),3);
            drawCaption(g,box,msg,12.5f,ink,Justification::centred,true);
        }
    }
    Colour accent;
    std::atomic<float>& meter;
    std::array<RangedAudioParameter*,5> controls {};
    std::array<RangedAudioParameter*,2> active {};
    std::array<Point<float>,3> points {};
    Point<float> start;
    int hover=-1,drag=-1;
    float live=0;
    std::array<std::atomic<float>*, 6> params {};
    std::array<float, 6> envelope {};
};

#include "SynthGraph.h"

struct Group : Component
{
    Group (Processor& proc, Style& style, String title) : p (proc), lf (style), name (std::move (title)) {}
    void add (const String& id, const String& title, float weight = 1.0f, int note = -1)
    {
        if (p.apvts.getParameter (id) == nullptr) return;
        auto* item = controls.add (new Control (p, lf, id, title, note));
        addAndMakeVisible (*item);
        weights.push_back (weight);
        total += weight;
    }
    void graph (String prefix)
    {
        curve = std::make_unique<Envelope> (p, prefix, lf.accent);
        addAndMakeVisible (*curve);
    }
    void addDisplay(bool vocal=false)
    {
        display=std::make_unique<SynthGraph>(p,lf.accent,vocal);
        addAndMakeVisible(*display);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (9, 5);
        if (name.isNotEmpty())
        {
            auto top = r.removeFromTop (22);
            if (action) action->setBounds (top.removeFromRight (178).reduced (0, 1));
        }
        if (display) display->setBounds(r);
        if (curve) curve->setBounds (r.removeFromRight (roundToInt (r.getWidth()*.34f)));
        float done = 0;
        for (int i=0; i<controls.size(); ++i)
        {
            int x = roundToInt (r.getWidth()*done/total);
            done += weights[(size_t)i];
            controls[i]->setBounds (r.getX()+x, r.getY(), roundToInt (r.getWidth()*done/total)-x, r.getHeight());
        }
    }
    void paint (Graphics& g) override
    {
        auto r = getLocalBounds();
        sheet (g, r, panel, edge);
        mutagenConsole::panel (g,r,.73f);
        if (focusedOsc)
        {
            g.setColour (lf.accent.withAlpha (.85f));
            g.drawRoundedRectangle (r.toFloat().reduced (1), 6, 1.5f);
        }
        if (name.isNotEmpty())
        {
            auto top = r.reduced (24, 5).removeFromTop (20);
            drawCaption (g, top, name.toUpperCase(), 12.8f, lf.accent, Justification::centredLeft, true);
            top.removeFromLeft (roundToInt (GlyphArrangement::getStringWidth (type (12.8f,true), name.toUpperCase())) + 12);
            g.setColour (Colour (0xff555b60)); g.fillRect (top.withSizeKeepingCentre (top.getWidth(), 1));
        }
    }
    Processor& p;
    Style& lf;
    String name;
    bool focusedOsc = false;
    std::unique_ptr<TextButton> action;
    OwnedArray<Control> controls;
    std::unique_ptr<Envelope> curve;
    std::unique_ptr<SynthGraph> display;
    float total = 0;
    std::vector<float> weights;
};

struct Page : Component
{
    struct Row { int weight; std::vector<std::pair<Group*,int>> list; };
    Page (Processor& proc, Style& style) : p(proc), lf(style) {}
    void row (int weight) { rows.push_back ({weight,{}}); }
    Group& group (String name, int weight = 1)
    {
        auto* g = groups.add (new Group (p, lf, name));
        addAndMakeVisible (*g);
        rows.back().list.emplace_back (g, weight);
        return *g;
    }
    void resized() override
    {
        int total=0;
        for (const auto& row : rows) total+=row.weight;
        auto r = getLocalBounds();
        int remaining = getHeight() - (int (rows.size()) - 1)*9;
        for (const auto& row : rows)
        {
            const int height = remaining * row.weight / total;
            auto band = r.removeFromTop (height);
            remaining -= height; total -= row.weight;
            r.removeFromTop (9);
            int w=0;
            for (const auto& group : row.list) w+=group.second;
            int width = band.getWidth() - (int (row.list.size())-1)*9;
            for (const auto& [group, weight] : row.list)
            {
                auto slice = width * weight / w;
                group->setBounds (band.removeFromLeft (slice));
                band.removeFromLeft (9);
                width -= slice; w -= weight;
            }
        }
    }
    Processor& p;
    Style& lf;
    OwnedArray<Group> groups;
    std::vector<Row> rows;
};

struct Pad final : Button
{
    Pad (String label, int midi, Colour a, bool big)
        : Button (label), title (label), note (MidiMessage::getMidiNoteName (midi, true, true, 3)), accent (a), large (big)
    {
        setMouseCursor (MouseCursor::PointingHandCursor);
        setTriggeredOnMouseDown (true);
        setButtonText (title);
    }
    void paintButton (Graphics& g, bool over, bool pressed) override
    {
        auto b = getLocalBounds();
        const bool on = getToggleState(), lit = pressed || flash > 0;
        auto col = lit ? accent.withMultipliedBrightness (.94f) : (on ? panel.interpolatedWith (accent,.19f) : over ? soft.brighter (.1f) : soft);
        mutagenConsole::press (g,b,accent,on,over,lit);
        if (lit)
        {
            g.setColour(accent.withAlpha(.9f));
            g.fillRoundedRectangle(b.toFloat().reduced(2),5.f);
        }
        const Colour fg = lit ? dark : ink;
        if (large)
        {
            auto r=b.reduced (12,7);
            auto head=r.removeFromTop (21);
            drawCaption (g, head.removeFromRight (32), note, 13.5f, lit ? dark : accent, Justification::centredRight, true);
            drawCaption (g,head,title,15.8f,fg,Justification::centredLeft,true);
            drawCaption (g,r,sample,14,lit ? dark : muted);
            auto strip = r.removeFromBottom (3).toFloat();
            g.setColour (dark.withAlpha (.35f)); g.fillRoundedRectangle (strip,1.5f);
            g.setColour (lit ? dark : accent.withAlpha (on ? 1.f : .62f));
            g.fillRoundedRectangle (strip.withWidth (strip.getWidth()*level),1.5f);
        }
        else
        {
            drawCaption (g,b.removeFromTop (getHeight()/2).translated (0,2),title,13.4f,fg,Justification::centred,true);
            drawCaption (g,b,note,12.5f,lit ? dark : accent,Justification::centred,true);
        }
    }
    void pulse() { flash=Time::getMillisecondCounterHiRes()+125.; repaint(); }
    void tick(double now) { if (flash>0 && now>=flash) {flash=0; repaint();} }
    String title,note,sample;
    Colour accent;
    bool large;
    float level = 0;
    double flash = 0;
};

Colour accentFor (const String& name)
{
    if (name.contains ("Drum") || name.contains ("808") || name.contains ("303")) return Colour (0xffffb36c);
    if (name.contains ("Virus")) return Colour (0xff9eb4ff);
    if (name.contains ("Synth") || name.contains ("Sampler")) return Colour (0xff6fe0ca);
    return Colour (0xffe8c593);
}
}


class AdvancedVSTiAudioProcessorEditor::Surface final : public Component, private AsyncUpdater
{
public:
    explicit Surface (Processor& owner)
        : p (owner), name (p.getName().fromFirstOccurrenceOf ("AI ", false, false)),
          lf (accentFor (p.getName())), prev ("Previous", lf.accent, Key::back),
          next ("Next", lf.accent, Key::next), listen ("Audition", lf.accent, Key::listen),
          panic ("Stop", lf.accent, Key::stop), lower ("Octave down", lf.accent, Key::back),
          upper ("Octave up", lf.accent, Key::next), hold ("Hold",lf.accent,Key::bypass),
          random ("Random",lf.accent), bypassAutomation ("Bypass automation",lf.accent,Key::bypass),
          browse ("Browse", lf.accent), kickPage ("Kick synth", lf.accent),
          ringPage ("Resonance", lf.accent), tips (this, 550)
    {
        if (name.isEmpty()) name = p.getName();
        setLookAndFeel (&lf);
        setOpaque (true);
        vec = p.isVec1DrumPadFlavor();
        drum = !vec && (name.contains ("Drum") || name.contains ("808"));
        virus = p.getName().contains ("Virus");
        if (virus) name = "Virus Synth";
        pad = name == "Pad Synth";
        acid = name.contains ("303");
        if (vec) name = "VEC1 Drum Pads";
        for (auto* k : { &prev, &next, &listen, &panic }) addAndMakeVisible (*k);
        prev.setTooltip (vec ? "Previous sample" : "Previous preset");
        next.setTooltip (vec ? "Next sample" : "Next preset");
        prev.onClick = [this]{ step (-1); };
        next.onClick = [this]{ step (1); };
        listen.setTriggeredOnMouseDown (true);
        panic.setTriggeredOnMouseDown (true);
        listen.setTooltip ("Play a preview through this track");
        listen.onClick = [this]
        {
            if (vec || drum) fire (selectedPad);
            else if (name == "Sampler")
            {
                const int voice = roundToInt (p.apvts.getRawParameterValue ("SESSIONVOICE")->load());
                p.auditionPresetNote (voice == 1 || voice == 2 ? 30 : voice == 3 ? 42 : voice == 4 ? 61 : 60,
                                      .8f, voice == 9 ? 1650 : 900);
            }
            else p.auditionPresetNote (name.contains ("Bass") || acid ? 43 : 60, .8f, pad ? 1600 : 900);
        };
        panic.setTooltip ("Stop all active notes on this instrument");
        panic.onClick = [this]{ p.panicAllNotes(); };
        if (!vec)
        {
            addAndMakeVisible (preset);
            preset.setName ("Preset");
            preset.setScrollWheelEnabled (false);
            preset.addItemList (p.presetNames(),1);
            presetAttachment = std::make_unique<State::ComboBoxAttachment> (p.apvts, "PRESET", preset);
            preset.onChange = [this]{ repaint (header); };
        }
        bypassAutomation.setClickingTogglesState(true);
        bypassAutomation.setTooltip("Suspend Mutagen instrument automation and keep manual changes. Switch off to follow the lanes again.");
        addAndMakeVisible(bypassAutomation);
        automationAttachment=std::make_unique<State::ButtonAttachment>(p.apvts,"AUTOMATIONBYPASS",bypassAutomation);
        if (vec)
        {
            buildPads();
            library = std::make_unique<PadLibrary> (p, lf.accent, [this] (int i) { fire (i); });
            addChildComponent (*library);
            addAndMakeVisible (browse);
            browse.onClick = [this]
            {
                if (library->isVisible()) library->setVisible (false);
                else library->open (selectedPad);
            };
            preset.setName ("Drum kit preset");
            preset.setTooltip ("Live Room and Concert Percussion respond to velocity and alternate takes. Use the arrows to lock a take.");
            preset.setScrollWheelEnabled (false);
            auto kits = p.drumKitNames();
            if (! p.hasLinnKit()) kits.set (kits.size() - 1, "Local / use Studio");
            // Keep all old kit IDs stable, including the optional local kit.
            // The first two menu rows recall a kit and the console voicing together.
            preset.addItem ("Linn Mix", 12);
            if (p.hasLocalMix()) preset.addItem ("Linn Mix / Local", 13);
            else { preset.addItem ("Local / use Linn Mix", 13); preset.setItemEnabled (13, false); }
            preset.addItem ("Live Room", 14);
            preset.addItem ("Concert Percussion", 15);
            preset.addSeparator();
            preset.addItemList (kits, 1);
            preset.setItemEnabled (1, p.hasMainKit());
            preset.setItemEnabled (kits.size(), p.hasLinnKit());
            addAndMakeVisible (preset);
            preset.setSelectedId (p.currentKit()+1, dontSendNotification);
            preset.onChange = [this]
            {
                p.selectKit (preset.getSelectedId()-1);
                updateSamples();
            };
            auto update = [this] (float) { triggerAsyncUpdate(); };
            kitWatch = std::make_unique<ParameterAttachment> (*p.apvts.getParameter ("VECKIT"), update);
            mixWatch = std::make_unique<ParameterAttachment> (*p.apvts.getParameter ("VECCONSOLE"), update);
            roomWatch = std::make_unique<ParameterAttachment> (*p.apvts.getParameter ("VECROOM"), update);
            concertWatch = std::make_unique<ParameterAttachment> (*p.apvts.getParameter ("VECCONCERT"), update);
        }
        else if (drum) buildMachine();
        else
        {
            keyboard = std::make_unique<MidiKeyboardComponent> (p.getKeyboardState(), MidiKeyboardComponent::horizontalKeyboard);
            keyboard->setWantsKeyboardFocus (false);
            keyboard->setKeyPressBaseOctave (4);
            keyboard->setScrollButtonsVisible (false);
            keyboard->setBlackNoteLengthProportion (.62f);
            keyboard->setBlackNoteWidthProportion (.68f);
            keyboard->setOctaveForMiddleC (3);
            keyboard->setColour (MidiKeyboardComponent::whiteNoteColourId, Colour (0xffdbe1e7));
            keyboard->setColour (MidiKeyboardComponent::blackNoteColourId, Colour (0xff11161d));
            keyboard->setColour (MidiKeyboardComponent::keySeparatorLineColourId, Colour (0xff45515d));
            keyboard->setColour (MidiKeyboardComponent::mouseOverKeyOverlayColourId, lf.accent.withAlpha (.45f));
            keyboard->setColour (MidiKeyboardComponent::keyDownOverlayColourId, lf.accent.withAlpha (.86f));
            addAndMakeVisible (*keyboard);
            addAndMakeVisible (lower); addAndMakeVisible (upper);
            lower.onClick = [this]{ octave = jmax (0,octave-1); layoutKeys(); };
            upper.onClick = [this]{ octave = jmin (5,octave+1); layoutKeys(); };
            octave = name.contains ("Bass") || acid ? 1 : 3;
            if (virus) buildVirus();
            else buildVoice();
            buildPitch();
            buildMatch();
        }
        pageIndex=0;
        showPage (0);
        p.editorMeterActive.store (true);
        lastFrame=Time::getMillisecondCounterHiRes();
        frames.start(*this,[this] { updateFrame(); });
    }

    ~Surface() override
    {
        cancelPendingUpdate();
        frames.stop();
        p.editorMeterActive.store (false);
        p.editorFeed.enabled.store(false,std::memory_order_relaxed);
        setLookAndFeel (nullptr);
    }

    Point<int> designSize() const
    {
        if (vec) return {1090,610};
        if (drum) return {1080,630};
        if (virus) return {1080,642};
        return {pad ? 940 : 880, 508};
    }

private:
    void step (int direction)
    {
        if (vec)
        {
            p.stepExternalPadSample (selectedPad, direction);
            if (library && library->isVisible()) library->filter();
            updateSamples();
            fire (selectedPad);
            return;
        }
        auto count = preset.getNumItems();
        if (count > 1) preset.setSelectedItemIndex ((preset.getSelectedItemIndex()+direction+count)%count, sendNotificationSync);
    }

    Page& page (String title)
    {
        const int index=pages.size();
        auto* page = pages.add (new Page (p,lf));
        auto* tab = tabs.add (new Key (title,lf.accent,Key::tab));
        tab->onClick = [this,index]{ showPage (index); };
        addChildComponent (*page);
        addAndMakeVisible (*tab);
        return *page;
    }

    void showPage (int index)
    {
        pageIndex=index;
        for (int i=0; i<pages.size(); ++i)
        {
            pages[i]->setVisible (i==index);
            tabs[i]->setToggleState (i==index,dontSendNotification);
            if (drum) tabs[i]->setVisible (false);
        }
        if (virus) hold.setVisible (index==6);
        bool active=false;
        if(isPositiveAndBelow(index,pages.size()))
            for(auto* group:pages[index]->groups)active|=group->display!=nullptr;
        p.editorFeed.enabled.store(active,std::memory_order_relaxed);
        auto& fifo=p.editorFeed.fifo;
        fifo.finishedRead(fifo.getNumReady());
        resized();
        repaint();
    }

    void filter (Group& g)
    {
        g.add ("FILTERTYPE","Mode",1.25f);
        g.add ("FILTERSLOPE","Slope",1);
        g.add ("FILTERBYPASS","Bypass",1);
    }

    void envelope (Page& pg, String family, String label)
    {
        auto& g=pg.group (label);
        g.add (family+"ATTACK","Attack"); g.add (family+"DECAY","Decay");
        g.add (family+"SUSTAIN","Sustain"); g.add (family+"RELEASE","Release");
        g.graph (family);
    }


    void showFingerprints (TextButton& target)
    {
        using namespace mutagen::tone;
        PopupMenu menu, saved;
        std::vector<Profile> options;
        auto files = libraryFolder().findChildFiles (File::findFiles, false, "*.json");
        files.sort();
        for (int i = 0; i < jmin (128, files.size()); ++i)
        {
            Profile f;
            var data;
            if (readProfile (files[i], f, data).failed()) continue;
            options.push_back (f);
            saved.addItem (int (options.size()), String (f.name));
        }
        if (saved.getNumItems() > 0) menu.addSubMenu ("My tones", saved);
        StringArray families;
        for (const auto& f : references()) families.addIfNotAlreadyThere (f.instrument);
        families.sortNatural();
        for (const auto& family : families)
        {
            PopupMenu tones;
            for (const auto& f : references())
                if (family == f.instrument)
                {
                    options.push_back (f);
                    tones.addItem (int (options.size()), String (f.name));
                }
            menu.addSubMenu (family.startsWith ("AI ") ? family.substring (3) : family, tones);
        }
        menu.addSeparator();
        menu.addItem (int (options.size()) + 1, "Reset Match controls");
        menu.showMenuAsync (PopupMenu::Options().withTargetComponent (&target)
                                .withDeletionCheck (*this),
            [safe = Component::SafePointer<Surface> (this), items = std::move (options)] (int id)
            {
                if (safe == nullptr || id <= 0) return;
                mutagen::tone::setFingerprint (safe->p.apvts,
                    id <= int (items.size()) ? &items[size_t (id-1)] : nullptr);
            });
    }

    void buildMatch()
    {
        const auto row = [&] (Page& pg, const char* title, size_t first, size_t end)
        {
            pg.row (1);
            auto& group = pg.group (title);
            if (first == 0 || first == 16)
            {
                group.action = std::make_unique<TextButton> ("Load fingerprint");
                auto& button = *group.action;
                button.setName ("Load fingerprint");
                button.setTooltip ("Apply a reference or a saved tone to the Match controls. The current preset and its effects are kept.");
                button.onClick = [this, target = &button] { showFingerprints (*target); };
                group.addAndMakeVisible (button);
            }
            for (auto i = first; i < end; ++i)
            {
                const auto& control = mutagen::tone::controls[i];
                group.add (control.id, control.caption);
            }
        };
        auto& match = page ("Match");
        row (match, "Tone blend and lower harmonics", 0, 8);
        row (match, "Upper harmonics", 8, 16);
        auto& response = page ("Response");
        row (response, "Match dynamics and response", 16, mutagen::tone::modeStart);
        row (response, "Additional resonances  /  ratios follow the note frequency",
             mutagen::tone::modeStart, mutagen::tone::numControls);
       #if AIMS_LEAD_TEXTURE
        auto& texture = page ("Texture");
        texture.row (1);
        auto& noise = texture.group ("Noise oscillator, Match phase and expression");
        texture.row (1);
        auto& bank = texture.group ("Noise bands in Hz");
        for (size_t i=0; i<std::size (mutagen::texture::controls); ++i)
        {
            const auto& spec = mutagen::texture::controls[i];
            (i < mutagen::texture::start ? noise : bank).add (spec.id, spec.label);
        }
        bank.action = std::make_unique<TextButton>();
        bank.addAndMakeVisible (*bank.action);
        auto show = [&bank] (bool upper)
        {
            bank.name = upper ? "High bands in Hz" : "Low bands in Hz";
            bank.action->setButtonText (upper ? "Show low bands" : "Show high bands");
            bank.action->setName (bank.action->getButtonText());
            bank.total = 8.f;
            for (int i=0; i<bank.controls.size(); ++i)
            {
                const bool active = (i>=8) == upper;
                bank.controls[i]->setVisible (active);
                bank.weights[size_t(i)] = active ? 1.f : 0.f;
            }
            bank.resized();
            bank.repaint();
        };
        bank.action->onClick = [show, upper=false]() mutable { show (upper = !upper); };
        show (false);
       #endif
        auto& eq = page ("Harmonics");
        for (size_t start : { 0u, 8u })
        {
            eq.row (1);
            auto& group = eq.group (start ? "Upper partials and EQ response" : "Pitch-tracking EQ  /  gain in dB");
            for (auto i = start; i < start + 8; ++i)
            {
                const auto& item = mutagen::harmonic::controls[i];
                group.add (item.id, item.caption);
            }
        }
    }

    void buildPitch()
    {
        auto& pg = page ("Pitch");
        pg.row (1);
        auto& glide = pg.group ("Portamento");
        glide.add ("GLIDEMODE", "Glide mode", 1.25f);
        glide.add ("PORTAMENTO", "Time");
        glide.add ("MONOENABLE", "Mono");
        if (p.apvts.getParameter ("STACKVOICES") != nullptr)
        {
            auto& stack = pg.group ("Unison and tone", 1);
            stack.add ("STACKVOICES", "Voice stack", 1.18f);
            stack.add ("DETUNE", "Detune");
            stack.add ("STACKPHASE", "Phase spread");
            stack.add ("OSCTONE", "Brightness");
        }
        pg.row (1);
        auto& vibrato = pg.group ("Vibrato");
        vibrato.add ("VIBRATE", "Rate");
        vibrato.add ("VIBDEPTH", "Depth");
        vibrato.add ("VIBDELAY", "Delay");
        vibrato.add ("VIBFADE", "Fade in");
        pg.row (1);
        auto& expression = pg.group ("Pitch and performance");
        expression.add ("PITCHOFFSET", "Pitch offset");
        expression.add ("BENDRANGE", "Bend range");
        expression.add ("WHEELDEPTH", "Wheel depth");
    }

    void buildVoice()
    {
        auto& tone=page ("Instrument");
        const bool acoustic = !name.contains ("Synth") && !acid;
        const bool strings = name == "String Synth";
        tone.row (68);
        const bool secondMenu = name == "Sampler" || p.apvts.getParameter ("RECVOICE") != nullptr;
        const bool hasBowing = p.apvts.getParameter ("SECBOW") != nullptr;
        auto& source=tone.group ("", hasBowing ? 12 : secondMenu ? 6 : 4);
        if (acoustic) source.add ("SAMPLEBANK","Source",hasBowing ? 1.38f : 1.f);
        else source.add ("OSCTYPE","Oscillator");
       #if defined(MUTAGEN_RECORDED_VOICES)
        source.add ("RECVOICE","Recorded voice",1.33f);
       #if AIMS_INSTRUMENT_FLAVOR == 12
        source.add ("SECBOW","Bowing",.96f);
       #endif
       #endif
        if (name == "Sampler") source.add ("SESSIONVOICE","Session",1.12f);
        if (pad || strings) source.add ("OSC2TYPE","Oscillator 2");
        filter (tone.group ("",6));

        tone.row (144);
        auto& sound=tone.group (pad ? "Tone" : "Performance");
        if (pad)
        {
            sound.add ("CUTOFF","Cutoff");sound.add ("RESONANCE","Resonance");sound.add ("FILTERENVAMOUNT","Bloom");
            sound.add ("DETUNE","Detune");sound.add ("AMPATTACK","Attack");sound.add ("AMPRELEASE","Release");sound.add ("PADGAIN","Output");
        }
        else if (strings)
        {
            sound.add ("POLYPHONY","Polyphony");sound.add ("UNISON","Unison");sound.add ("DETUNE","Detune");
            sound.add ("CUTOFF","Cutoff");sound.add ("RESONANCE","Resonance");sound.add ("FILTERENVAMOUNT","Env amount");
        }
        else
        {
            for (const auto& spec : macros()) sound.add (spec.id,spec.title);
           #if defined(MUTAGEN_RECORDED_VOICES)
            sound.add ("RECMIX","Rec mix");
           #endif
        }

        auto& shape=page ("Envelopes");
        shape.row (1); envelope (shape,"AMP","Amplitude");
        shape.row (1); envelope (shape,"FILT","Filter");
        shape.row (1);
        auto& contour = shape.group ("Contour");
        contour.add ("LOGENV", "Log ADSR");
        contour.add ("ENVCURVE", "Curve");
        contour.add ("FILTERENVAMOUNT", "Env amount");
        contour.add ("OSCGATE", "Note gate");

        auto& fx=page ("Effects");
        fx.row (1);
        auto& insert=fx.group ("Insert");
        insert.add ("FXTYPE","Effect",1.6f); insert.add ("FXMIX","Mix"); insert.add ("FXINTENSITY","Depth");
        fx.row (1);
        auto& echo=fx.group ("Delay",3);
        echo.add ("DELAYSEND","Send");echo.add ("DELAYTIME","Time");echo.add ("DELAYFEEDBACK","Feedback");
        fx.group ("Reverb").add ("REVERBMIX","Mix");
        fx.row(1);
        fx.group("").addDisplay();

        auto& movement=page ("Motion");
        movement.row (1);
        auto& lfo=movement.group ("Pitch modulation");
        lfo.add ("LFO1SHAPE","Shape",1.4f); lfo.add ("LFO1RATE","Rate");lfo.add ("LFO1PITCH","Depth");
        auto& lfo2=movement.group ("Filter modulation");
        lfo2.add ("LFO2SHAPE","Shape",1.4f);lfo2.add ("LFO2RATE","Rate");lfo2.add ("LFO2FILTER","Depth");
        movement.row (1);
        auto& section=movement.group (pad ? "Pad colour" : "Filter");
        if (pad)
        {
            section.add ("PADMOTION","Drift");section.add ("PADBODY","Sub body");section.add ("PADAIR","Air");
        }
        else
        {
            section.add ("CUTOFF","Cutoff");section.add ("RESONANCE","Resonance");section.add ("FILTERENVAMOUNT","Env amount");
        }
        auto& gate=movement.group ("Rhythm gate");
        gate.add ("RHYTHMGATE_RATE","Rate");gate.add ("RHYTHMGATE_DEPTH","Depth");
       #if AIMS_ADAGIO
        auto& adagioPage = page (AIMS_INSTRUMENT_FLAVOR == 13 ? "Solo bow" : "Adagio");
        for (size_t first : { 0u, 4u })
        {
            adagioPage.row (1);
            auto& row = adagioPage.group (first ? (AIMS_INSTRUMENT_FLAVOR == 13 ? "Pitch and tone" : "Players and stage")
                                                 : "Bow and phrasing");
            for (size_t i = first; i < first + 6; ++i)
            {
                const auto index = i < first + 4 ? i : 8u + 2u * (i-first-4u) + (first ? 1u : 0u);
                const auto& spec = mutagen::adagio::controls[index];
                row.add (spec.id, spec.caption);
            }
            if (! first) row.add ("ADGRAIN", "Friction");
        }
       #endif
       #if AIMS_STRIKE_FM
        auto& strike = page ("FM layer");
        for (size_t first : { 0u, 4u })
        {
            strike.row (1);
            auto& layer = strike.group (first ? "Modulation envelope and bell" : "Frequency modulation");
            for (size_t i = first; i < first + 4; ++i)
            {
                const auto& spec = mutagen::strike::controls[i];
                layer.add (spec.id, spec.caption);
            }
        }
       #endif
        if (!acoustic || name=="Sampler")
        {
            auto& layers=page ("Voices");
            layers.row (1);
            auto& osc=layers.group ("Second oscillator");
            osc.add ("OSC2TYPE","Waveform",1.4f);osc.add ("OSC2SEMITONE","Semitone");osc.add ("OSC2DETUNE","Detune");osc.add ("OSC2MIX","Mix");
            layers.row (1);
            auto& mix=layers.group ("Voice mix");
            mix.add ("UNISON","Unison");mix.add ("DETUNE","Spread");mix.add ("SUBOSCLEVEL","Sub");mix.add ("NOISELEVEL","Noise");
            mix.add ("RINGMOD","Ring mod");mix.add ("FMAMOUNT","FM");mix.add ("OSCGATE","Gate");
        }
    }

    struct Macro { String id, title, hint; int midi = -1; };
    std::vector<Macro> macros() const
    {
        const auto key = name.toLowerCase();
            if (key.contains ("808"))
        return {
            { "FMAMOUNT", "Accent", "", -1 },
            { "DRUMMASTERLEVEL", "Volume", "", -1 },
            { "CUTOFF", "Tone", "", -1 },
            { "FILTERENVAMOUNT", "Noise", "", -1 },

            { "DRUMTUNE_KICK", "Tune", "", 36 },
            { "DRUMLEVEL_KICK", "Level", "", 36 },
            { "DRUM_KICK_ATTACK", "Attack", "", 36 },
            { "DRUMDECAY_KICK", "Decay", "", 36 },

            { "DRUMTUNE_SNARE", "Tune", "", 38 },
            { "DRUMLEVEL_SNARE", "Level", "", 38 },
            { "DRUM_SNARE_TONE", "Tone", "", 38 },
            { "DRUM_SNARE_SNAPPY", "Snappy", "", 38 },

            { "DRUMTUNE_LOW_TOM", "Tune", "", 42 },
            { "DRUMLEVEL_LOW_TOM", "Level", "", 42 },
            { "DRUMDECAY_LOW_TOM", "Decay", "", 42 },

            { "DRUMTUNE_MID_TOM", "Tune", "", 43 },
            { "DRUMLEVEL_MID_TOM", "Level", "", 43 },
            { "DRUMDECAY_MID_TOM", "Decay", "", 43 },

            { "DRUMTUNE_HIGH_TOM", "Tune", "", 44 },
            { "DRUMLEVEL_HIGH_TOM", "Level", "", 44 },
            { "DRUMDECAY_HIGH_TOM", "Decay", "", 44 },

            { "DRUMLEVEL_RIM", "Rim", "", 37 },
            { "DRUMLEVEL_CLAP", "Clap", "", 39 },

            { "DRUMLEVEL_CLOSED_HAT", "CH Level", "", 40 },
            { "DRUMLEVEL_OPEN_HAT", "OH Level", "", 41 },
            { "DRUMDECAY_CLOSED_HAT", "CH Dec", "", 40 },
            { "DRUMDECAY_OPEN_HAT", "OH Dec", "", 41 },

            { "DRUMLEVEL_CRASH", "Crash Lv", "", 45 },
            { "DRUMLEVEL_RIDE", "Ride Lv", "", 46 },
            { "DRUMTUNE_CRASH", "Crash Tun", "", 45 },
            { "DRUMTUNE_RIDE", "Ride Tun", "", 46 },

            { "DRUMLEVEL_COWBELL", "Cowbell", "", 47 },
            { "DRUMLEVEL_CLAVE", "Clave", "", 48 },
            { "DRUMLEVEL_MARACA", "Maraca", "", 49 },
            { "DRUMLEVEL_PERC", "Perc", "", 50 },
        };

    if (key.contains ("303"))
        return {
            { "DETUNE", "Tune", "Fine tuning around the sweet spot" },
            { "CUTOFF", "Cutoff", "Main acid filter sweep" },
            { "RESONANCE", "Resonance", "Squelch and focus" },
            { "FILTERENVAMOUNT", "Env Mod", "Envelope push into the filter" },
            { "AMPDECAY", "Decay", "Short acidic note length" },
            { "FMAMOUNT", "Accent", "Extra bite and hit emphasis" },
            { "OSCGATE", "Slide", "Held length and glide-style overlap" },
        };

    if (key.contains ("drum"))
        return {
            { "FMAMOUNT", "Accent", "", -1 },
            { "DRUMMASTERLEVEL", "Volume", "", -1 },
            { "CUTOFF", "Tone", "", -1 },
            { "FILTERENVAMOUNT", "Noise", "", -1 },

            { "DRUMTUNE_KICK", "Tune", "", 36 },
            { "DRUMLEVEL_KICK", "Level", "", 36 },
            { "DRUM_KICK_ATTACK", "Attack", "", 36 },
            { "DRUMDECAY_KICK", "Decay", "", 36 },

            { "DRUMTUNE_SNARE", "Tune", "", 38 },
            { "DRUMLEVEL_SNARE", "Level", "", 38 },
            { "DRUM_SNARE_TONE", "Tone", "", 38 },
            { "DRUM_SNARE_SNAPPY", "Snappy", "", 38 },

            { "DRUMTUNE_LOW_TOM", "Tune", "", 42 },
            { "DRUMLEVEL_LOW_TOM", "Level", "", 42 },
            { "DRUMDECAY_LOW_TOM", "Decay", "", 42 },

            { "DRUMTUNE_MID_TOM", "Tune", "", 43 },
            { "DRUMLEVEL_MID_TOM", "Level", "", 43 },
            { "DRUMDECAY_MID_TOM", "Decay", "", 43 },

            { "DRUMTUNE_HIGH_TOM", "Tune", "", 44 },
            { "DRUMLEVEL_HIGH_TOM", "Level", "", 44 },
            { "DRUMDECAY_HIGH_TOM", "Decay", "", 44 },

            { "DRUMLEVEL_RIM", "Rim", "", 37 },
            { "DRUMLEVEL_CLAP", "Clap", "", 39 },

            { "DRUMLEVEL_CLOSED_HAT", "CH Level", "", 40 },
            { "DRUMLEVEL_OPEN_HAT", "OH Level", "", 41 },
            { "DRUMDECAY_CLOSED_HAT", "CH Dec", "", 40 },
            { "DRUMDECAY_OPEN_HAT", "OH Dec", "", 41 },

            { "DRUMLEVEL_CRASH", "Crash Lv", "", 45 },
            { "DRUMLEVEL_RIDE", "Ride Lv", "", 46 },
            { "DRUMTUNE_CRASH", "Crash Tun", "", 45 },
            { "DRUMTUNE_RIDE", "Ride Tun", "", 46 },

            { "DRUMLEVEL_COWBELL", "Cowbell", "", 47 },
            { "DRUMLEVEL_CLAVE", "Clave", "", 48 },
            { "DRUMLEVEL_MARACA", "Maraca", "", 49 },
            { "DRUMLEVEL_PERC", "Perc", "", 50 },
        };

    if (key.contains ("piano") && ! AIMS_MODELLED_INSTRUMENT)
        return {
            { "CUTOFF", "Tone", "Brightness and felt" },
            { "FILTERENVAMOUNT", "Hammer", "Transient snap" },
            { "AMPDECAY", "Decay", "Body bloom" },
            { "AMPRELEASE", "Release", "Tail length" },
            { "REVERBMIX", "Room", "Instrument space" },
            { "FXMIX", "Color", "Subtle cabinet / character" },
        };

    if (key=="strings")
        return {
            { "CUTOFF", "Tone", "Section brightness" },
            { "FILTERENVAMOUNT", "Bow", "Attack and bow pressure" },
            { "AMPATTACK", "Attack", "Section onset" },
            { "AMPRELEASE", "Release", "Ensemble tail" },
            { "REVERBMIX", "Room", "Stage depth" },
            { "FXMIX", "Ensemble", "Width and motion" },
        };

    if (key.contains ("bass guitar"))
        return {
            { "CUTOFF", "Tone", "Pickup brightness" },
            { "RESONANCE", "Res", "Focused edge" },
            { "FILTERENVAMOUNT", "Attack", "Pluck emphasis" },
            { "AMPDECAY", "Decay", "String settle" },
            { "AMPRELEASE", "Release", "Tail length" },
        };

    if (key.contains ("violin"))
        return {
            { "CUTOFF", "Tone", "Bow brightness" },
            { "AMPATTACK", "Attack", "Bow rise" },
            { "AMPRELEASE", "Release", "Bow-off tail" },
            { "LFO1PITCH", "Vibrato", "Pitch motion" },
            { "REVERBMIX", "Room", "Stage space" },
            { "FXMIX", "Ensemble", "Width and movement" },
        };

   #if AIMS_MODELLED_INSTRUMENT
    if (key.isNotEmpty())
        return {
            { "ACEXCITE", mutagen::acoustic::macros[0], "Articulation and strength" },
            { "ACSHAPE", mutagen::acoustic::macros[1], "Resonant character" },
            { "ACMOTION", mutagen::acoustic::macros[2], "Movement of sustained notes" },
           #if AIMS_INSTRUMENT_FLAVOR == 20
            { "ACDEPTH", "Choir Depth", "Blend in four independently pitched singers" },
           #endif
            { "CUTOFF", "Tone", "High frequency roll-off" },
            { "AMPATTACK", "Attack", "Time to reach full level" },
            { "AMPRELEASE", "Release", "Note-off decay" },
            { "REVERBMIX", "Room", "Stage ambience" },
            { "FXMIX", "Ensemble", "Chorus mix" },
        };
   #endif
    if (key.contains ("flute"))
        return {
            { "CUTOFF", "Tone", "Air brightness" },
            { "AMPATTACK", "Attack", "Breath onset" },
            { "AMPRELEASE", "Release", "Breath tail" },
            { "LFO1PITCH", "Vibrato", "Pitch motion" },
            { "REVERBMIX", "Room", "Air around the source" },
        };

    if (key.contains ("sax"))
        return {
            { "CUTOFF", "Tone", "Reed brightness" },
            { "RESONANCE", "Focus", "Nasal peak" },
            { "FILTERENVAMOUNT", "Bite", "Attack push" },
            { "LFO1PITCH", "Vibrato", "Pitch motion" },
            { "FXMIX", "Color", "Saturation / body" },
            { "REVERBMIX", "Room", "Stage depth" },
        };

    if (key.contains ("organ"))
        return {
            { "CUTOFF", "Tone", "Top-end contour" },
            { "FXMIX", "Chorus", "Motion blend" },
            { "FXINTENSITY", "Depth", "Rotary / chorus depth" },
            { "AMPRELEASE", "Release", "Key-off tail" },
            { "REVERBMIX", "Room", "Cabinet / hall space" },
        };

    if (key.contains ("bass"))
        return {
            { "CUTOFF", "Cutoff", "Low-end brightness" },
            { "RESONANCE", "Resonance", "Focused filter edge" },
            { "FILTERENVAMOUNT", "Env Mod", "Envelope filter push" },
            { "FMAMOUNT", "Growl", "Extra harmonic bite" },
            { "AMPRELEASE", "Release", "Tail and sustain feel" },
        };

    if (key.contains ("lead") || key.contains ("pluck"))
        return {
            { "CUTOFF", "Cutoff", "Top-end bite" },
            { "RESONANCE", "Resonance", "Focused edge" },
            { "FMAMOUNT", "Bite", "Extra harmonic attack" },
            { "AMPDECAY", "Decay", "Hook length" },
            { "FILTERENVAMOUNT", "Env Mod", "Filter snap" },
        };

    if (key.contains ("sampler"))
        return {
            { "SAMPLESTART", "Start", "Playback start point" },
            { "SAMPLEEND", "End", "Playback end point" },
            { "CUTOFF", "Cutoff", "Tone shaping" },
            { "AMPRELEASE", "Release", "Tail length" },
        };
        return {};
    }

    void buildMachine()
    {
        auto& pg=page ("Kit");
        pg.row (115);
        filter (pg.group ("Tone filter",3));
        auto& global=pg.group ("Kit",2);
        global.add ("DETUNE","Kit tune"); global.add ("OSCGATE","Gate");
        const auto list=macros();
        int index=0;
        auto bank=[&](String title,int n)
        {
            auto& g=pg.group (title,n);
            for (int j=0;j<n;++j)
            {
                if (index >= (int) list.size()) break;
                const auto& spec=list[(size_t)index++];
                g.add (spec.id,spec.title,1,spec.midi);
            }
        };
        pg.row (122);bank ("Master",4); bank ("Kick",4); bank ("Snare",4);
        pg.row (122);bank ("Low tom",3); bank ("Mid tom",3); bank ("High tom",3); bank ("Rim & clap",2);
        pg.row (122);bank ("Hi-hats",4);bank ("Cymbals",4);bank ("Percussion",4);
        for (auto label : {"Kick","Rim","Snare","Clap","Closed","Open","Low","Mid","High","Crash","Ride","Bell","Clave","Maraca","Perc"})
            makePad (label,36+pads.size());
    }

    void makePad (String label,int note)
    {
        const auto i=pads.size();
        auto* padButton=pads.add (new Pad (label,note,lf.accent,vec));
        padButton->onClick=[this,i]{ fire (i); };
        addAndMakeVisible (*padButton);
    }
    void fire (int i)
    {
        if (!isPositiveAndBelow (i,pads.size())) return;
        if (vec)
        {
            pads[selectedPad]->setToggleState (false,dontSendNotification);
            padControls[selectedPad]->setVisible (false);
            selectedPad=i;
            pads[i]->setToggleState (true,dontSendNotification);
            showPadControls();
            updateSamples();
            repaint (inspector);
            repaint (header);
        }
        else selectedPad=i;
        pads[i]->pulse();
        p.previewDrumPad (36+i);
    }
    void refreshRing()
    {
        // The send is per pad. A shared bank has one set of controls
        // even when two pads trigger it with different tuning.
        if (!ringPage.getToggleState() || !vec) return;
        const int bank = ringBank.getSelectedItemIndex()-1;
        const int mode = jmax(0, ringMode.getSelectedItemIndex());
        const auto bounds = padControls[selectedPad]->getBounds();
        auto group = std::make_unique<Group> (p, lf, "Resonance");
        if (bank >= 0)
        {
            auto append = [&](int i)
            {
                const auto c = mutagen::modes::control(bank,i);
                group->add (String(mutagen::modes::id(bank,i)),c.caption);
            };
            for (int i=0; i<mutagen::modes::knobs; ++i) append(i);
            for (int i=0; i<3; ++i) append(mutagen::modes::knobs + 3*mode + i);
        }
        group->setBounds(bounds);
        ringDials = std::move(group);
        addAndMakeVisible(*ringDials);
        ringDials->toBack();
        ringHint.setVisible(bank<0);
        ringMode.setEnabled(bank>=0);
    }
    void showPadControls()
    {
        const bool kick = selectedPad == 0;
        const bool available = kick || mutagen::percussion::supported (selectedPad);
        const bool resonance = ringPage.getToggleState();
        const bool synth = available && kickPage.getToggleState() && !resonance;
        ringPage.setButtonText (resonance ? "Back" : "Resonance");
        ringDials.reset();
        ringHint.setVisible (false);
        ringAttachment.reset();
        ringMode.setVisible (resonance);
        ringBank.setVisible (resonance);
        if (resonance)
        {
            ringAttachment = std::make_unique<State::ComboBoxAttachment> (
                p.apvts, String(mutagen::modes::assignment(selectedPad)), ringBank);
            refreshRing();
        }
        kickPage.setVisible (available);
        kickPage.setButtonText (synth ? "Pad controls" : kick ? "Kick synth" : "Drum synth");
        kickPage.setTooltip (kick ? "Blend a descending sine with this pad. Hold and Release shape the tail."
                                 : "Blend a pitched body and filtered noise with this pad. Ring and Noise set the two decay times.");
        padControls[selectedPad]->setVisible (!synth && !resonance);
        kickDials->setVisible (synth && kick);
        for (int i=mutagen::percussion::first; i<=mutagen::percussion::last; ++i)
            percussionDials[i]->setVisible (synth && selectedPad==i);
    }

    void buildPads()
    {
        for (int i=0; i<p.externalPadCount(); ++i)
        {
            const auto state=p.getExternalPadState (i);
            makePad (state.title,state.midiNote);
            auto* g=padControls.add (new Group (p,lf,"Pad sound"));
            g->add (p.externalPadLevelParameterId (i),"Level");
            g->add (p.padPanId (i),"Pan");
            g->add (p.padTuningId (i),"Tune");
            g->add (p.padAttackId (i),"Attack");
            g->add (p.externalPadSustainParameterId (i),"Hold");
            g->add (p.externalPadReleaseParameterId (i),"Release");
            g->add ("LOGENV", "Log tails");
            addChildComponent (*g);
        }
        if (!pads.isEmpty())
        {
            kickDials=std::make_unique<Group> (p,lf,"Kick synth");
            for (const auto& control : mutagen::kick::controls)
                kickDials->add (control.id,control.caption);
            addChildComponent (*kickDials);
            for (int slot=mutagen::percussion::first; slot<=mutagen::percussion::last; ++slot)
            {
                auto& group=percussionDials[slot];
                group=std::make_unique<Group> (p,lf,"Drum synth");
                for (size_t i=0; i<std::size(mutagen::percussion::controls); ++i)
                    group->add (juce::String(mutagen::percussion::id(slot,i)),
                                mutagen::percussion::controls[i].caption);
                addChildComponent (*group);
            }
            ringPage.setName ("Resonance");
            ringPage.setTooltip ("Assign this pad to a bank of twelve tunable, decaying resonances.");
            addAndMakeVisible (ringPage);
            ringPage.onClick = [this]
            {
                ringPage.setToggleState (!ringPage.getToggleState(), dontSendNotification);
                showPadControls();
            };
            ringBank.setName("Resonance bank");
            ringBank.setTooltip ("Pads assigned to the same letter share resonances. Choose Off to bypass.");
            ringBank.addItemList (StringArray{"Off", "Bank A", "Bank B", "Bank C"}, 1);
            ringBank.setScrollWheelEnabled(false);
            ringBank.onChange = [this]{ refreshRing(); };
            addChildComponent(ringBank);
            ringMode.setName("Resonance number");
            ringMode.setTooltip ("Edit one frequency, level and decay. Blend, gain, rise and damping affect all twelve.");
            for (int i=1; i<=mutagen::modes::count; ++i)
                ringMode.addItem("Mode "+String(i), i);
            ringMode.setSelectedId(1,dontSendNotification);
            ringMode.onChange = [this]{ refreshRing(); };
            addChildComponent(ringMode);
            ringHint.setText("Choose a bank for this pad, then raise Blend to hear its modes.", dontSendNotification);
            ringHint.setColour(Label::textColourId,ink);
            ringHint.setJustificationType(Justification::centred);
            addChildComponent(ringHint);
            kickPage.setName ("Pad synth");
            addAndMakeVisible (kickPage);
            kickPage.onClick = [this]
            {
                const bool start = ringPage.getToggleState() || !kickPage.getToggleState();
                ringPage.setToggleState(false, dontSendNotification);
                kickPage.setToggleState (start,dontSendNotification);
                showPadControls();
            };
            kickPage.setToggleState (p.apvts.getParameter ("KICKMIX")->getValue() > 0,dontSendNotification);
            pads[0]->setToggleState (true,dontSendNotification);
            showPadControls();
            updateSamples();
        }
    }

    void handleAsyncUpdate() override
    {
        if (vec)
        {
            preset.setSelectedId (p.currentKit()+1, dontSendNotification);
            updateSamples();
            repaint (header);
        }
    }

    void updateSamples()
    {
        for (int i=0;i<pads.size();++i)
        {
            auto& button=*pads[i];
            const auto state=p.getExternalPadState (i);
            auto sound=state.sample;
            if (i==0)
            {
                const float mix=p.apvts.getParameter ("KICKMIX")->getValue();
                if (mix>=.9999f)sound="Synth kick";
                else if (mix>0.f)sound="Synth + "+sound;
            }
            const float gain=p.apvts.getParameter (p.externalPadLevelParameterId (i))->getValue();
            if (sound!=button.sample || state.title!=button.title || button.level!=gain
                || displayedKit!=state.preset)
            {
                button.title=state.title;
                button.setName (state.title + " " + state.note);
                button.sample=sound;
                button.setTooltip (state.title+"  /  "+state.preset+"  /  "+sound);
                button.level=gain;
                button.repaint();
            }
            if (i!=selectedPad) continue;
            const auto count = (int) p.personalPadChoices (selectedPad).size();
            browse.setEnabled (count > 0 || state.personalSlot != 0);
            browse.setButtonText (count > 0 ? "Browse (" + String (count) + ")" : "Browse");
            browse.setTooltip (count > 0 ? "Search your packs or restore this pad's kit sound"
                                          : "No imported one-shots for this pad");
            prev.setEnabled (state.canStepLeft);
            next.setEnabled (state.canStepRight);
            if (sampleName!=sound || sampleBank!=state.preset)
            {
                sampleName=sound; sampleBank=state.preset;
                repaint (inspector);
                repaint (header);
            }
        }
        if (vec) displayedKit=sampleBank;
    }

    void buildVirus()
    {
        auto& osc=page ("Oscillators");
        // The waveform selectors remain reachable from every edit page.
        for (int i=0; i<3; ++i)
        {
            auto* button = oscSelect.add (new Key ("OSC " + String(i+1), lf.accent));
            button->setTooltip ("Select oscillator " + String(i+1) + " and choose a waveform");
            button->onClick = [this,i]
            {
                showPage (0);
                for (int j=0; j<3; ++j)
                {
                    oscSelect[j]->setToggleState (j==i,dontSendNotification);
                    pages[0]->groups[j]->focusedOsc = (j==i);
                }
                pages[0]->repaint();
                pages[0]->groups[i]->controls[0]->combo->showPopup();
            };
            addAndMakeVisible (button);
        }
        for (int i=1;i<=3;++i)
        {
            const auto id="OSC"+String(i);
            osc.row (1);
            auto& g=osc.group ("Oscillator "+String(i));
            g.add (i==1 ? "OSCTYPE" : id+"TYPE","Waveform",1.65f);
            g.add (id+"SEMITONE","Semitone");g.add (id+"DETUNE","Detune");g.add (id+"PW","Pulse width");
            auto* wave = g.controls[0]->combo.get();
            if (i > 1) wave->setItemEnabled (5,false);
            auto describe = [&g, wave]
            {
                auto* shape = g.controls[3];
                const int choice = wave->getSelectedId();
                shape->name = choice == 6 ? "Saw spread" : choice >= 7 ? "WT shape" : "Pulse width";
                shape->setEnabled (choice == 3 || choice >= 6);
                shape->repaint();
            };
            wave->onChange = describe;
            describe();
            if (i==1)
            {
                g.add ("UNISON","Unison");g.add ("DETUNE","Spread");
                g.add ("PORTAMENTO","Glide");g.add ("MONOENABLE","Mono");
            }
            if (i==2)
            {
                g.add ("OSC2MIX","Balance");g.add ("SYNC","Sync amt");g.add ("SYNCENABLE","Sync");
                g.add ("NOISELEVEL","Noise");
            }
            if (i==3)
            {
                g.add ("SUBOSCLEVEL","Level");g.add ("OSC3ENABLE","Osc 3");
                g.add ("PANORAMA","Pan");g.add ("MASTERLEVEL","Master");
            }
        }
        auto& filters=page ("Filters");
        for (int i=1;i<=2;++i)
        {
            const auto suffix = i==1 ? String() : String("2");
            filters.row(1);
            auto& f=filters.group ("Filter "+String(i));
            f.add ("FILTER"+String(i)+"ENABLE","Enabled");
            f.add ("FILTER"+suffix+"TYPE","Mode",1.1f);f.add ("FILTER"+suffix+"SLOPE","Slope",1.1f);
            f.add ("CUTOFF"+suffix,"Cutoff"); f.add ("RESONANCE"+suffix,"Resonance");
            if (i==1) {f.add ("FILTERENVAMOUNT","Env amount");f.add ("KEYFOLLOW","Key follow");}
            else {f.add ("FILTERBALANCE","Balance");f.add ("FILTERBYPASS","Bypass all",1.25f);}
        }
        filters.row(1);
        auto& fm=filters.group ("Frequency modulation");
        fm.add ("FMENABLE","Enabled");fm.add ("FMAMOUNT","Depth");
        auto& ring=filters.group ("Ring modulation");
        ring.add ("RINGMODENABLE","Enabled");ring.add ("RINGMOD","Mix");

        auto& env=page ("Envelopes");
        env.row(1);envelope(env,"AMP","Amplitude");
        env.row(1);envelope(env,"FILT","Filter");
        env.row(1);
        auto& depth=env.group("Contour");
        depth.add ("LOGENV","Log ADSR");
        depth.add ("ENVCURVE","Curve");depth.add ("FILTERENVAMOUNT","Env amount");depth.add ("OSCGATE","Note gate");
        depth.add ("OSCFULLNOTE","Full note",1.12f);
        depth.add ("CUTOFF","Cutoff 1");depth.add ("CUTOFF2","Cutoff 2");depth.add ("MASTERLEVEL","Master");

        auto& lfos=page ("LFOs");
        for(int i=1;i<=3;++i)
        {
            auto l="LFO"+String(i);
            lfos.row (1);
            auto& g=lfos.group ("LFO "+String(i));
            g.add (l+"ENABLE","Enabled");g.add (l+"ENVMODE","Retrigger");
            g.add (l+"SHAPE","Shape",1.3f);g.add (i==3?"RHYTHMGATE_RATE":l+"RATE","Rate");
            g.add (l+"DEST","Destination",1.3f);g.add (l+"ASSIGNDEST","Assign",1.5f);g.add (l+"AMOUNT","Amount");
            if(i==1)g.add ("LFO1PITCH","Pitch");
            if(i==2)g.add ("LFO2FILTER","Filter");
            if(i==3)g.add ("RHYTHMGATE_DEPTH","Gate");
        }

        auto& matrix=page ("Matrix");
        for(int i=1;i<=6;++i)
        {
            auto id="MATRIX"+String (i);
            matrix.row(1);
            auto& g=matrix.group ("");
            g.add (id+"SOURCE","Source "+String (i),1.7f);
            for(int j=1;j<=3;++j)
            {
                g.add (id+"DEST"+String (j),"Destination "+String (j),1.75f);
                g.add (id+"AMOUNT"+String (j),"Depth");
            }
        }
        auto& fx=page("Effects");
        fx.row(1);
        auto& insert=fx.group ("Insert");
        insert.add ("FXTYPE","Algorithm",1.55f);insert.add ("SATURATIONTYPE","Saturation",1.35f);
        insert.add ("FXMIX","Mix");insert.add ("FXINTENSITY","Depth");insert.add ("FXRATE","Rate");
        insert.add ("FXCOLOUR","Colour");insert.add ("FXSPREAD","Spread");
        fx.row(1);
        auto& echo=fx.group ("Delay");
        echo.add ("DELAYSEND","Send");echo.add ("DELAYTIME","Time");echo.add ("DELAYFEEDBACK","Feedback");
        auto& room=fx.group ("Reverb");
        room.add ("REVERBMIX","Mix");room.add ("REVERBTIME","Length");room.add ("REVERBDAMP","Damping");
        fx.row(1);
        for(auto band:{"Low","Mid","High"})
        {
            auto id=String (band).toUpperCase()+"EQ";
            auto& eq=fx.group (String(band)+" EQ");
            eq.add (id+"FREQ","Frequency");eq.add (id+"GAIN","Gain");eq.add (id+"Q","Q");
        }
        fx.row(1);
        fx.group("").addDisplay();
        auto& arp=page("Arpeggiator");
        arp.row (1);
        auto& sequence=arp.group ("Pattern");
        sequence.add ("ARPENABLE","Arp on");
        sequence.add ("ARPMODE","Direction");sequence.add ("ARPPATTERN","Pattern");sequence.add ("ARPOCTAVES","Octaves");
        arp.row(1);
        auto& timing=arp.group ("Timing");
        timing.add ("ARPRATE","Rate");timing.add ("ARPSWING","Swing");timing.add ("ARPGATE","Gate");
        timing.add ("RHYTHMGATE_RATE","LFO 3 rate");timing.add ("RHYTHMGATE_DEPTH","Gate depth");
        arp.row(1);
        auto& performance=arp.group ("Performance");
        performance.add ("MONOENABLE","Mono"); performance.add ("PORTAMENTO","Glide");
        performance.add ("OSC1SEMITONE","Osc 1 pitch");performance.add ("OSC2SEMITONE","Osc 2 pitch");
        performance.add ("OSC3SEMITONE","Osc 3 pitch");performance.add ("MASTERLEVEL","Master");
        auto& vox = page ("Vocal");
        vox.row (1); auto& v0 = vox.group ("Vocal tract");
        v0.add ("VXON", "Enabled");
        v0.add ("VXMIX", "Mix");
        v0.add ("VXMODE", "Mode", 1.35f);
        v0.add ("VXVOWEL", "A E I O U");
        v0.add ("VXSHIFT", "Shift st");
        v0.add ("VXQ", "Focus");
        v0.add ("VXAIR", "Breath");
        v0.add ("VXGRIT", "Grit");
        vox.row (1); auto& v1 = vox.group ("Manual formants and levels");
        v1.add ("VXF1", "F1 Hz");
        v1.add ("VXG1", "F1 dB");
        v1.add ("VXF2", "F2 Hz");
        v1.add ("VXG2", "F2 dB");
        v1.add ("VXF3", "F3 Hz");
        v1.add ("VXG3", "F3 dB");
        v1.add ("VXF4", "F4 Hz");
        v1.add ("VXG4", "F4 dB");
        vox.row (1); auto& v2 = vox.group ("Notch and presence EQ",5);
        v2.add ("VXNF", "Notch Hz");
        v2.add ("VXNQ", "Notch Q");
        v2.add ("VXND", "Depth");
        v2.add ("VXPF", "Air Hz");
        v2.add ("VXPG", "Air dB");
        vox.group("",7).addDisplay(true);
        vox.row (1); auto& v3 = vox.group ("Syllable envelope");
        v3.add ("VXT", "Time ms");
        v3.add ("VXSHAPE", "Shape", 1.35f);
        v3.add ("VXMOD", "Motion");
        v3.add ("VXPUSH", "Accent dB");
        addChildComponent (hold);
        hold.setToggleState (p.isArpHoldEnabled(),dontSendNotification);
        hold.onClick=[this]{hold.setToggleState (p.toggleArpHold(),dontSendNotification);};
        addAndMakeVisible (random);
        random.setTooltip ("Choose another preset at random");
        random.onClick=[this]
        {
            if (preset.getNumItems()>1)
                step (1+Random::getSystemRandom().nextInt(preset.getNumItems()-1));
        };
    }

    void layoutKeys()
    {
        if (!keyboard) return;
        auto area=footer;
        auto nav=area.removeFromLeft (90);
        nav.removeFromRight (10);
        lower.setBounds (nav.getX(), nav.getCentreY()-1,37,30);
        upper.setBounds (nav.getX()+42,nav.getCentreY()-1,37,30);
        lower.setEnabled (octave>0); upper.setEnabled (octave<5);
        keyboard->setAvailableRange (octave*12,octave*12+60);
        keyboard->setKeyWidth ((float)area.getWidth()/36.0f);
        keyboard->setLowestVisibleKey (octave*12);
        keyboard->setBounds (area);
        repaint (footer);
    }

    void resized() override
    {
        auto area=getLocalBounds();
        if (area.isEmpty()) return;
        header=area.removeFromTop (69);
        auto h=header.reduced (18,0);
        meter=h.removeFromRight (66).withSizeKeepingCentre (66,17);
        h.removeFromRight (10);
        listen.setBounds (h.removeFromRight (102).withSizeKeepingCentre (102,36));
        h.removeFromRight (8);
        if (!vec)
        {
            panic.setBounds (h.removeFromRight (55).withSizeKeepingCentre (55,36));
            h.removeFromRight (16);
        }
        bypassAutomation.setBounds(h.removeFromRight(148).withSizeKeepingCentre(148,36));
        h.removeFromRight(8);
        brand=h.removeFromLeft (jmin (260,roundToInt (getWidth()*.22f)));
        patch=h.withSizeKeepingCentre (h.getWidth(),38);
        if (!vec)
        {
            prev.setBounds (patch.removeFromLeft (35)); patch.removeFromLeft (5);
            next.setBounds (patch.removeFromRight (35)); patch.removeFromRight (5);
            preset.setBounds (patch);
        }
        if (vec && kitWatch)
            preset.setBounds (patch.removeFromLeft (jmin (205,patch.getWidth() * 3 / 5)));
        if (!vec && !drum)
        {
            auto bar=area.removeFromTop (39).reduced (12,0);
            const int tabWidth = jmin (110,(bar.getWidth()-(virus ? 332 : 0))/tabs.size());
            for(auto* tab:tabs) tab->setBounds (bar.removeFromLeft (tabWidth));
            if (virus)
            {
                for (auto* button : oscSelect)
                    button->setBounds (bar.removeFromLeft (54).withSizeKeepingCentre (51,29));
                random.setBounds (bar.removeFromRight (81).withSizeKeepingCentre (81,29));
                bar.removeFromRight (6);
                hold.setBounds (bar.removeFromRight (78).withSizeKeepingCentre (78,29));
            }
        }
        area=area.reduced (14,12);
        if (vec)
        {
            auto tools=area.removeFromBottom (137);
            auto dials=tools.removeFromRight (roundToInt (getWidth()*.56f));
            for(auto* group:padControls)group->setBounds (dials);
            if (kickDials)kickDials->setBounds (dials);
            if (ringDials)ringDials->setBounds (dials);
            auto modeTools=dials.reduced(12,4).removeFromTop(24);
            ringPage.setBounds(modeTools.removeFromRight(108));
            modeTools.removeFromRight(8);
            ringMode.setBounds(modeTools.removeFromRight(101));
            modeTools.removeFromRight(8);
            ringBank.setBounds(modeTools.removeFromRight(99));
            ringHint.setBounds(dials.reduced(18,8).withTrimmedTop(28));
            for (auto& group:percussionDials)if (group)group->setBounds (dials);
            tools.removeFromRight (10);inspector=tools;
            kickPage.setBounds (tools.reduced (17,10).removeFromTop (28).removeFromRight (123));
            auto nav=tools.reduced (17,12).removeFromBottom (36);
            prev.setBounds (nav.removeFromLeft (40)); nav.removeFromLeft (6);
            next.setBounds (nav.removeFromLeft (40));
            browse.setBounds (nav.removeFromRight (144));
            area.removeFromBottom (10);
            if (library) library->setBounds (area);
            for(int i=0;i<24;++i)
            {
                auto r=cell (area,i%6,6,8);
                const int y=(area.getHeight()+8)*(i/6)/4;
                const int bottom=(area.getHeight()+8)*(i/6+1)/4-8;
                r=r.withY (area.getY()+y).withHeight (bottom-y);
                if(i<pads.size()) pads[i]->setBounds (r);
                else {panic.setButtonText ("Stop all pads");panic.setBounds (r);}
            }
        }
        else
        {
            footer=area.removeFromBottom (drum ? 50 : 73);
            area.removeFromBottom (12);
            if(drum)
                for(int i=0;i<pads.size();++i) pads[i]->setBounds (cell (footer,i,pads.size(),5));
            else layoutKeys();
            for(auto* pg:pages)pg->setBounds (area);
        }
    }

    void paint (Graphics& g) override
    {
        g.fillAll (canvas);
        g.setColour (panel); g.fillRect (header);
        mutagenConsole::panel (g,header,.46f);
        auto b=brand;
        g.setColour (lf.accent);g.fillRoundedRectangle (b.removeFromLeft(4).reduced(0,16).toFloat(),2);
        b.removeFromLeft (12);
        drawCaption (g,b.removeFromTop(27).translated(0,5),"M U T A G E N",12,lf.accent,Justification::centredLeft,true);
        drawCaption (g,b.translated(0,-5),name,23,ink,Justification::centredLeft,true);
        for(int ch=0;ch<2;++ch)
        {
            auto line=meter.withHeight(6).translated(0,11*ch).toFloat();
            g.setColour(dark);g.fillRoundedRectangle(line,2.f);
            g.setColour(level[ch]>=1 ? Colour(0xfffa836f):lf.accent);
            g.fillRoundedRectangle(line.withWidth(line.getWidth()*jlimit(0.f,1.f,1+Decibels::gainToDecibels(level[ch])/54.f)),2.f);
        }
        if(vec && !pads.isEmpty())
        {
            const auto group = preset.getSelectedId() > 1 && ! sampleBank.endsWith ("fallback")
                             ? (patch.getWidth() < 165 ? "23 pads" : "23 pads   /   MIDI 36-58") : sampleBank;
            drawCaption (g,patch,group,15,muted,Justification::centred,true);
            sheet(g,inspector,panel,edge);
            mutagenConsole::panel (g,inspector);
            auto r=inspector.reduced(17,12);
            auto nav=r.removeFromBottom(36);nav.removeFromLeft(100);
            nav.removeFromRight (148);
            drawCaption (g,nav,p.getExternalPadState (selectedPad).personalSlot > 0 ? sampleBank
                                : (prev.isEnabled() || next.isEnabled() ? "Change sample" : "Single sample"),15,muted);
            drawCaption (g,r.removeFromTop(26).withTrimmedRight(kickPage.isVisible()?128:0),pads[selectedPad]->title+"     "+pads[selectedPad]->note,16,lf.accent,Justification::centredLeft,true);
            drawCaption (g,r.translated(0,-4),sampleName,19,ink,Justification::centredLeft,true);
        }
        if(keyboard)drawCaption (g,footer.withWidth(79).withHeight(34),"Octave "+String(octave-2),14,muted,Justification::centred,true);
    }

    void updateFrame()
    {
        if (!isShowing()) return;
        const auto now=Time::getMillisecondCounterHiRes();
        const auto release=std::exp(float((now-lastFrame)*(-.004763)));
        lastFrame=now;
        bool changed=false;
        for(int ch=0;ch<2;++ch)
        {
            const float nextPeak=jmax(level[ch]*release,p.editorPeaks[(size_t)ch].exchange(0.f));
            changed |= nextPeak!=level[ch];
            level[ch]=nextPeak<.001f ? 0.f : nextPeak;
        }
        if(changed)repaint(meter);
        if(isPositiveAndBelow(pageIndex,pages.size()))
        {
            for(auto* group:pages[pageIndex]->groups)
            {
                if(group->curve)group->curve->refresh();
                if(group->display)group->display->refresh();
            }
        }
        for(auto* button:pads)button->tick(now);
        if(vec && now-lastSamples>=250.) {lastSamples=now; updateSamples();}
    }

    Processor& p;
    String name,sampleBank,sampleName,displayedKit;
    Style lf;
    Key prev,next,listen,panic,lower,upper,hold,random,bypassAutomation,browse,kickPage;
    Key ringPage;
    ComboBox ringBank,ringMode;
    Label ringHint;
    std::unique_ptr<State::ComboBoxAttachment> ringAttachment;
    std::unique_ptr<Group> ringDials,kickDials;
    std::array<std::unique_ptr<Group>,mutagen::percussion::last+1> percussionDials;
    std::unique_ptr<PadLibrary> library;
    std::unique_ptr<State::ButtonAttachment> automationAttachment;
    ComboBox preset;
    std::unique_ptr<State::ComboBoxAttachment> presetAttachment;
    std::unique_ptr<ParameterAttachment> kitWatch, mixWatch, roomWatch, concertWatch;
    OwnedArray<Key> tabs, oscSelect;
    OwnedArray<Page> pages;
    OwnedArray<Pad> pads;
    OwnedArray<Group> padControls;
    std::unique_ptr<MidiKeyboardComponent> keyboard;
    TooltipWindow tips;
    Rect header,brand,patch,meter,footer,inspector;
    bool vec=false,drum=false,virus=false,pad=false,acid=false;
    int selectedPad=0,pageIndex=0,octave=3;
    double lastFrame=0,lastSamples=0;
    mutagen::ui::FrameClock frames;
    float level[2]{};
};

AdvancedVSTiAudioProcessorEditor::AdvancedVSTiAudioProcessorEditor(AdvancedVSTiAudioProcessor& owner)
    : AudioProcessorEditor(owner),surface(std::make_unique<Surface>(owner))
{
    addAndMakeVisible(*surface);
    const auto s=surface->designSize();
    setResizable(true,true);
    setResizeLimits(s.x-80,s.y-24,s.x*2,s.y*2);
    setSize(s.x,s.y);
}
AdvancedVSTiAudioProcessorEditor::~AdvancedVSTiAudioProcessorEditor()=default;
void AdvancedVSTiAudioProcessorEditor::resized(){surface->setBounds(getLocalBounds());}
