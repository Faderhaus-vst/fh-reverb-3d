#pragma once

// FH Reverb 3D im Look der FH Profi-Linie (kit/FhPro.h). Vorlage: profi-linie-handoff, Abschnitt "FH Reverb 3D",
// mockups/quelle/Reverb3D.dc.html (Maße in Design-Pixeln des Inhalts 960 x 520).
//
//   links   Raumkarte von oben: Kopf in der Mitte, Abstandsringe 1-50 m (logarithmisch), Achsen, Raum als gestricheltes
//           Polygon (aus der Raumgröße), Wellenringe von der Quelle zum Kopf, Quelle zum Ziehen (Richtung, Entfernung),
//           Weg des LFO; rechts daneben der Höhenbalken -45..90° (senkrecht ziehen); oben Position und Modus als Text
//   rechts  Box mit den Gruppen Position (Air, TRAVEL TIME), Room (Size, Damping, Ducking), Delay (Mini-Echos, Time,
//           Feedback, Echo, To Reverb), LFO (Mini-Wellenform, Target, Sync, Rate, Depth)
//   unten   Konsole: Mode Phones/Speakers, Distance als Ring, Direction, Room, Width, Tilt, Mix, Output

#include "FhPro.h"
#include "SpaceDsp.h"
#include <functional>
#include <vector>

namespace s3ui
{
    namespace pro = pb::pro;

    //==============================================================================
    /** Leucht-Schild wie im Mockup: klein 20 hoch (LINK, PING-PONG, LOCK MIX) oder groß 24 hoch (FREEZE). */
    class Tag : public juce::Component,
                public juce::SettableTooltipClient,
                private juce::AudioProcessorParameter::Listener,
                private juce::AsyncUpdater
    {
    public:
        Tag (juce::AudioProcessorValueTreeState& p, const juce::String& id, const juce::String& textKey, bool bigTag)
            : param (p, id), key (textKey), big (bigTag)
        {
            if (param.get() != nullptr)
                param.get()->addListener (this);
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
        }

        ~Tag() override
        {
            cancelPendingUpdate();
            if (param.get() != nullptr)
                param.get()->removeListener (this);
        }

        void setTooltipKey (const juce::String& k)   { pb::setTooltipKey (*this, k); }

        juce::Point<int> preferredSize() const
        {
            return { (int) std::ceil (2.0f * pad() + 6.0f + 6.0f + pro::textWidth (textFont(), pro::upper (pb::tr (key)))) + 2,
                     big ? 24 : 20 };
        }

        void setTopCentre (int x, int top)
        {
            const auto s = preferredSize();
            setBounds (x - s.x / 2, top, s.x, s.y);
        }

        void paint (juce::Graphics& g) override
        {
            const auto& look = pro::lookOf (*this);
            const auto& T = look.tokens();
            const auto acc = look.acc();
            const bool on = param.value01() > 0.5f;
            const auto b = getLocalBounds().toFloat().reduced (0.5f);
            const float rr = b.getHeight() * 0.5f;
            if (on || isMouseOver())
            {
                g.setColour (on ? look.A (look.dark ? 0.16f : 0.12f) : T.ctrl);
                g.fillRoundedRectangle (b, rr);
            }
            g.setColour (on ? acc : T.line2);
            g.drawRoundedRectangle (b, rr, 1.0f);

            const auto dot = juce::Rectangle<float> (6.0f, 6.0f).withCentre ({ b.getX() + pad() + 3.0f, b.getCentreY() });
            if (on)
            {
                juce::Path p;
                p.addEllipse (dot);
                juce::DropShadow (acc, 6, {}).drawForPath (g, p);
                g.setColour (acc);
                g.fillPath (p);
            }
            else
            {
                g.setColour (T.faint);
                g.drawEllipse (dot.reduced (0.75f), 1.5f);
            }
            pro::drawText (g, pro::upper (pb::tr (key)), b.withTrimmedLeft (pad() + 12.0f).withTrimmedRight (pad() - 2.0f), textFont(),
                           on ? (look.dark ? acc : look.mixAcc (juce::Colours::black, 0.25f)) : T.muted, juce::Justification::centredLeft);
        }

        void mouseEnter (const juce::MouseEvent&) override  { repaint(); }
        void mouseExit (const juce::MouseEvent&) override   { repaint(); }
        void mouseUp (const juce::MouseEvent& e) override
        {
            if (e.mouseWasClicked() && getLocalBounds().contains (e.getPosition()))
                param.setOnce01 (param.value01() > 0.5f ? 0.0f : 1.0f);
        }

    private:
        void parameterValueChanged (int, float) override  { triggerAsyncUpdate(); }
        void parameterGestureChanged (int, bool) override {}
        void handleAsyncUpdate() override                  { repaint(); }
        float pad() const                                  { return big ? 12.0f : 9.0f; }
        static juce::Font textFont()                       { return pro::font (10.0f, pro::Weight::bold, 0.14f); }

        pro::ParamRef param;
        juce::String key;
        bool big;
    };

    //==============================================================================
    /** Bogenschieber, der nur über seinem Bogen Klicks annimmt (eng stehende Schieber überlappen sonst). */
    class Arc : public pro::ArcSlider
    {
    public:
        Arc (juce::AudioProcessorValueTreeState& p, const juce::String& id, int w) : pro::ArcSlider (p, id, w), arcW (w) {}
        bool hitTest (int x, int) override
        {
            const float x0 = ((float) getWidth() - (float) arcW) * 0.5f;
            return (float) x >= x0 - 8.0f && (float) x <= x0 + (float) arcW + 8.0f;
        }

    private:
        int arcW;
    };

    /** Überschrift einer Gruppe in der rechten Box ("POSITION", "ROOM" ...). */
    class GroupLabel : public juce::Component
    {
    public:
        explicit GroupLabel (const juce::String& textKey) : key (textKey)   { setInterceptsMouseClicks (false, false); }
        void paint (juce::Graphics& g) override
        {
            pro::drawText (g, pro::upper (pb::tr (key)), getLocalBounds().toFloat(), pro::font (9.5f, pro::Weight::bold, 0.16f),
                           pro::lookOf (*this).tokens().muted, juce::Justification::centredLeft);
        }

    private:
        juce::String key;
    };

    /** Beschriftung über einem Bauteil (MODE). */
    using Caption = GroupLabel;

    //==============================================================================
    /** Feld mit Beschriftung darüber: "TARGET" / ‹ Off › (Reverb3D.dc.html, Felder der LFO-Gruppe). */
    class ColumnField : public juce::Component,
                        public juce::SettableTooltipClient,
                        private juce::AudioProcessorParameter::Listener,
                        private juce::AsyncUpdater
    {
    public:
        ColumnField (juce::AudioProcessorValueTreeState& p, const juce::String& id, const juce::String& captionKey, float minValueW)
            : param (p, id), caption (captionKey), minW (minValueW)
        {
            if (param.get() != nullptr)
                param.get()->addListener (this);
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
        }

        ~ColumnField() override
        {
            cancelPendingUpdate();
            if (param.get() != nullptr)
                param.get()->removeListener (this);
        }

        void setTooltipKey (const juce::String& k)   { pb::setTooltipKey (*this, k); }

        juce::Point<int> preferredSize() const
        {
            return { (int) std::ceil (juce::jmax (rowW(), pro::textWidth (capFont(), capText()) + 2.0f)), (int) std::ceil (capH() + 3.0f + 22.0f) };
        }

        void paint (juce::Graphics& g) override
        {
            const auto& look = pro::lookOf (*this);
            const auto& T = look.tokens();
            pro::drawText (g, capText(), { 0.0f, 0.0f, (float) getWidth(), capH() }, capFont(), T.muted);
            const float x0 = ((float) getWidth() - rowW()) * 0.5f, y = capH() + 3.0f;
            const auto arrowFont = pro::font (14.0f, pro::Weight::regular);
            pro::drawText (g, juce::String::charToString ((juce::juce_wchar) 0x2039), { x0, y, 14.0f, 22.0f }, arrowFont, T.muted);
            pro::drawText (g, juce::String::charToString ((juce::juce_wchar) 0x203a), { x0 + rowW() - 14.0f, y, 14.0f, 22.0f }, arrowFont, T.muted);
            const auto value = juce::Rectangle<float> (x0 + 16.0f, y, valueW(), 22.0f).reduced (0.5f);
            g.setColour (open ? T.ctrlHi : T.ctrl);
            g.fillRoundedRectangle (value, 10.5f);
            g.setColour (open ? look.acc() : T.line2);
            g.drawRoundedRectangle (value, 10.5f, 1.0f);
            pro::drawText (g, param.text(), value, valueFont(), T.text);
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (! e.mouseWasClicked())
                return;
            const float x0 = ((float) getWidth() - rowW()) * 0.5f;
            if (e.position.x < x0 + 14.0f)                  step (-1);
            else if (e.position.x > x0 + rowW() - 14.0f)    step (+1);
            else                                            showList();
        }

    private:
        void parameterValueChanged (int, float) override  { triggerAsyncUpdate(); }
        void parameterGestureChanged (int, bool) override {}
        void handleAsyncUpdate() override                  { repaint(); }

        static juce::Font capFont()     { return pro::font (9.5f, pro::Weight::bold, 0.14f); }
        static juce::Font valueFont()   { return pro::font (11.5f, pro::Weight::bold); }
        static float capH()             { return pro::lineHeight (9.5f); }
        juce::String capText() const    { return pro::upper (pb::tr (caption)); }
        int current() const             { return juce::roundToInt (param.plain()); }
        float rowW() const              { return 14.0f + 2.0f + valueW() + 2.0f + 14.0f; }

        float valueW() const
        {
            float w = minW;
            for (auto& t : param.choices())
                w = juce::jmax (w, std::ceil (pro::textWidth (valueFont(), t)) + 18.0f);
            return w;
        }

        void step (int d)
        {
            const int n = param.numChoices();
            if (n > 0)
                param.setOncePlain ((float) ((current() + d + n) % n));
        }

        void showList()
        {
            juce::PopupMenu menu;
            const auto list = param.choices();
            for (int i = 0; i < list.size(); ++i)
                menu.addItem (i + 1, list[i], true, i == current());
            auto* lnf = dynamic_cast<pro::LookAndFeel*> (&getLookAndFeel());
            if (lnf != nullptr)
                menu.setLookAndFeel (lnf);
            open = true;
            repaint();
            auto options = lnf != nullptr ? lnf->menuOptions (*this) : juce::PopupMenu::Options().withTargetComponent (this);
            menu.showMenuAsync (options, [safe = juce::Component::SafePointer<ColumnField> (this)] (int result)
            {
                if (safe == nullptr)
                    return;
                safe->open = false;
                safe->repaint();
                if (result > 0)
                    safe->param.setOncePlain ((float) (result - 1));
            });
        }

        pro::ParamRef param;
        juce::String caption;
        float minW;
        bool open = false;
    };

    //==============================================================================
    /** Anzeige: Raumkarte von oben (Mitte 250/180, 0,5 m am Kopf bis 50 m bei Radius 138), Höhenbalken (x 460,
        -45..90° auf 300 px), rechte Box (486, 14, 460 x 342) mit Mini-Anzeigen für Delay und LFO. */
    class Display : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        Display (juce::AudioProcessorValueTreeState& p, std::function<SpaceDsp::Shown()> shownPosition)
            : params (p), shown (std::move (shownPosition)), azimuth (p, "azimuth"), distance (p, "distance"), elevation (p, "elevation")
        {
        }

        float wavePhase = 0.0f, lfoPhase = 0.0f;

        float value (const char* id) const
        {
            auto* v = params.getRawParameterValue (id);
            return v != nullptr ? v->load() : 0.0f;
        }

        bool hitTest (int x, int y) override   { return y < 370 && (x < 486 || ! juce::Rectangle<int> (486, 14, 460, 342).contains (x, y)); }

        /** Position wie gezeigt: bewegt der LFO die Quelle, die vom DSP gemeldete, sonst die Einstellung. */
        SpaceDsp::Shown position() const
        {
            const int lfo = juce::roundToInt (value ("lfo_target"));
            const bool moving = lfo == SpaceDsp::lfoCircle
                             || (lfo >= SpaceDsp::lfoSway && lfo <= SpaceDsp::lfoHeight && value ("lfo_depth") > 0.001f);
            if (moving && shown)
                return shown();
            return { value ("azimuth"), value ("elevation"), value ("distance") };
        }

        void paint (juce::Graphics& g) override
        {
            const auto& look = pro::lookOf (*this);
            const auto& T = look.tokens();
            const auto acc = look.acc();
            const auto pos = position();
            const auto small = pro::font (10.0f, pro::Weight::semiBold, 0.0f, true);

            //--- Raumkarte ----------------------------------------------------------------
            for (float m : { 1.0f, 2.0f, 5.0f, 10.0f, 20.0f, 50.0f })
            {
                const float r = rOf (m);
                g.setColour (m == 50.0f ? T.grid2 : T.grid);
                g.drawEllipse (juce::Rectangle<float> (2.0f * r, 2.0f * r).withCentre (centre()), 1.0f);
                pro::drawText (g, pro::fmt::number (m, 0) + " m", { cx + 4.0f, cy - r - 12.0f, 50.0f, pro::lineHeight (10.0f) }, small, T.faint,
                               juce::Justification::centredLeft);
            }
            juce::Path axes;
            axes.startNewSubPath (104.0f, 180.0f); axes.lineTo (396.0f, 180.0f);
            axes.startNewSubPath (250.0f, 34.0f);  axes.lineTo (250.0f, 326.0f);
            axes.startNewSubPath (150.0f, 80.0f);  axes.lineTo (350.0f, 280.0f);
            axes.startNewSubPath (350.0f, 80.0f);  axes.lineTo (150.0f, 280.0f);
            g.setColour (T.grid);
            g.strokePath (axes, juce::PathStrokeType (1.0f));

            // Raum (Grundriss aus der Raumgröße in der logarithmischen Abbildung)
            float rw, rd, rh;
            SpaceDsp::roomDimensions (value ("size"), rw, rd, rh);
            juce::Path room;
            for (int k = 0; k <= 160; ++k)
            {
                const float u = (float) k / 160.0f * 4.0f;
                const int edge = juce::jmin (3, (int) u);
                const float f = u - (float) edge;
                float x = 0.0f, y = 0.0f;
                switch (edge)
                {
                    case 0:  x = -0.5f * rw + f * rw; y = 0.5f * rd; break;
                    case 1:  x = 0.5f * rw; y = 0.5f * rd - f * rd; break;
                    case 2:  x = 0.5f * rw - f * rw; y = -0.5f * rd; break;
                    default: x = -0.5f * rw; y = -0.5f * rd + f * rd; break;
                }
                const auto p = pointFor (juce::radiansToDegrees (std::atan2 (x, y)), std::hypot (x, y));
                if (k == 0) room.startNewSubPath (p); else room.lineTo (p);
            }
            room.closeSubPath();
            const float roomR = room.getBounds().getWidth() * 0.5f;
            const float roomOp = (look.dark ? 0.20f : 0.14f) * (0.4f + 0.6f * value ("room"));
            g.setGradientFill (juce::ColourGradient (acc.withAlpha (roomOp), centre(), acc.withAlpha (0.02f), centre() + juce::Point<float> (roomR, 0.0f), true));
            g.fillPath (room);
            juce::Path roomDashed;
            const float dash[] = { 5.0f, 4.0f };
            juce::PathStrokeType (1.2f).createDashedStroke (roomDashed, room, dash, 2);
            g.setColour (acc.withAlpha (0.9f));
            g.fillPath (roomDashed);

            // Wellenringe: laufen von der Quelle bis zum Kopf
            const auto src = pointFor (pos.azimuth, pos.distance);
            const float reach = src.getDistanceFrom (centre()) + 16.0f;
            for (int i = 0; i < 4; ++i)
            {
                const float ph = std::fmod (wavePhase + (float) i / 4.0f, 1.0f);
                const float r = 10.0f + ph * reach;
                g.setColour (acc.withAlpha ((1.0f - ph) * (look.dark ? 0.55f : 0.45f)));
                g.drawEllipse (juce::Rectangle<float> (2.0f * r, 2.0f * r).withCentre (src), 1.6f);
            }

            // Weg des LFO
            const int target = juce::roundToInt (value ("lfo_target"));
            const float depth = value ("lfo_depth"), setAz = value ("azimuth"), setDist = value ("distance");
            juce::Path lfoPath;
            if (target == SpaceDsp::lfoCircle)
                lfoPath.addEllipse (juce::Rectangle<float> (2.0f * rOf (setDist), 2.0f * rOf (setDist)).withCentre (centre()));
            else if (target == SpaceDsp::lfoSway && depth > 0.001f)
                lfoPath = pro::arc (centre(), rOf (setDist), setAz - 90.0f * depth, setAz + 90.0f * depth);
            else if (target == SpaceDsp::lfoDistance && depth > 0.001f)
            {
                lfoPath.startNewSubPath (pointFor (setAz, setDist / std::pow (4.0f, depth)));
                lfoPath.lineTo (pointFor (setAz, setDist * std::pow (4.0f, depth)));
            }
            if (! lfoPath.isEmpty())
            {
                g.setColour (acc.withAlpha (0.45f));
                g.strokePath (lfoPath, juce::PathStrokeType (target == SpaceDsp::lfoCircle ? 1.5f : 3.0f, juce::PathStrokeType::curved,
                                                             juce::PathStrokeType::rounded));
            }

            g.setColour (acc.withAlpha (0.7f));
            g.drawLine (juce::Line<float> (centre(), src), 1.5f);

            // Kopf von oben: Nase vorn, Ohren links/rechts
            const auto headR = juce::Rectangle<float> (30.0f, 30.0f).withCentre (centre());
            g.setColour (look.dark ? juce::Colour (0xff24272c) : juce::Colours::white);
            g.fillEllipse (headR);
            g.setColour (T.muted);
            g.drawEllipse (headR, 1.5f);
            juce::Path nose;
            nose.addTriangle (250.0f, 163.0f, 245.0f, 169.0f, 255.0f, 169.0f);
            g.fillPath (nose);
            g.fillRoundedRectangle ({ 233.0f, 174.0f, 4.0f, 12.0f }, 2.0f);
            g.fillRoundedRectangle ({ 263.0f, 174.0f, 4.0f, 12.0f }, 2.0f);

            // Quelle
            const float hot = dragging == Drag::source || hover == Drag::source ? pro::interact::hoverGrow : 1.0f;
            g.setColour (acc.withAlpha (0.18f));
            g.fillEllipse (juce::Rectangle<float> (32.0f * hot, 32.0f * hot).withCentre (src));
            g.setColour (acc);
            g.fillEllipse (juce::Rectangle<float> (14.0f * hot, 14.0f * hot).withCentre (src));
            g.setColour (juce::Colours::white);
            g.drawEllipse (juce::Rectangle<float> (14.0f * hot, 14.0f * hot).withCentre (src), 2.0f);

            const auto capFont = pro::font (10.0f, pro::Weight::bold, 0.14f);
            pro::drawText (g, pro::upper (pb::tr ("pad.front")), { cx + 44.0f - 60.0f, 22.0f, 120.0f, pro::lineHeight (10.0f) }, capFont, T.muted);
            pro::drawText (g, pro::upper (pb::tr ("pad.back")), { cx + 44.0f - 60.0f, 326.0f, 120.0f, pro::lineHeight (10.0f) }, capFont, T.muted);
            pro::drawText (g, pb::tr ("pad.left"), { 94.0f, cy - 7.0f, 20.0f, pro::lineHeight (10.0f) }, pro::font (10.0f, pro::Weight::bold), T.muted,
                           juce::Justification::centredLeft);
            pro::drawText (g, pb::tr ("pad.right"), { 400.0f, cy - 7.0f, 20.0f, pro::lineHeight (10.0f) }, pro::font (10.0f, pro::Weight::bold), T.muted,
                           juce::Justification::centredLeft);

            //--- Höhenbalken ----------------------------------------------------------------
            pro::drawText (g, pro::upper (pb::tr ("pad.height")), { 462.0f - 50.0f, 16.0f, 100.0f, pro::lineHeight (9.5f) },
                           pro::font (9.5f, pro::Weight::bold, 0.12f), T.muted);
            for (float h : { 90.0f, 45.0f, 0.0f, -45.0f })
                pro::drawText (g, pro::fmt::realMinus (juce::String ((int) h)) + juce::String::fromUTF8 ("°"), { 408.0f, hy (h) - 6.0f, 40.0f, pro::lineHeight (9.5f) },
                               pro::font (9.5f, pro::Weight::semiBold, 0.0f, true), T.faint, juce::Justification::centredRight);
            g.setColour (T.track);
            g.fillRoundedRectangle ({ 460.0f, 40.0f, 4.0f, 300.0f }, 2.0f);
            const float yh = hy (pos.elevation), y0 = hy (0.0f);
            g.setColour (acc);
            g.fillRoundedRectangle ({ 460.0f, juce::jmin (yh, y0), 4.0f, std::abs (yh - y0) }, 2.0f);
            const auto cap = juce::Rectangle<float> (20.0f, 14.0f).withCentre ({ 462.0f, yh });
            g.setColour (acc);
            g.fillRoundedRectangle (cap, 7.0f);
            g.setColour (look.dark ? juce::Colour (0xff16181b) : juce::Colours::white);
            g.drawRoundedRectangle (cap.reduced (1.0f), 6.0f, 2.0f);

            //--- Text oben links ------------------------------------------------------------
            pro::drawText (g, readout (pos), { 14.0f, 12.0f, 420.0f, pro::lineHeight (14.0f) }, pro::font (14.0f, pro::Weight::bold, 0.0f, true), T.text,
                           juce::Justification::centredLeft);
            pro::drawText (g, pro::upper (pb::tr (value ("mode") > 0.5f ? "pad.mode.speakers" : "pad.mode.headphones")),
                           { 14.0f, 12.0f + pro::lineHeight (14.0f) + 2.0f, 420.0f, pro::lineHeight (10.5f) }, pro::font (10.5f, pro::Weight::bold, 0.13f),
                           T.muted, juce::Justification::centredLeft);

            //--- rechte Box -------------------------------------------------------------------
            const auto box = juce::Rectangle<float> (486.0f, 14.0f, 460.0f, 342.0f);
            g.setColour (look.dark ? juce::Colour (12, 14, 16).withAlpha (0.55f) : juce::Colours::white.withAlpha (0.7f));
            g.fillRoundedRectangle (box, 12.0f);
            g.setColour (T.line2);
            g.drawRoundedRectangle (box.reduced (0.5f), 12.0f, 1.0f);

            const auto miniBg = look.dark ? juce::Colours::white.withAlpha (0.03f) : juce::Colours::black.withAlpha (0.035f);
            // Delay: Echos nach Zeit (2 s = volle Breite) und Feedback
            g.setColour (miniBg);
            g.fillRoundedRectangle ({ 504.0f, 188.0f, 132.0f, 54.0f }, 7.0f);
            g.setColour (T.grid2);
            g.fillRect (juce::Rectangle<float> (504.0f, 235.5f, 132.0f, 1.0f));
            const float dt = value ("dly_time"), fb = value ("dly_fb");
            for (int n = 1; n < 9; ++n)
            {
                const float x = 504.0f + 6.0f + dt * (float) n / 2000.0f * 120.0f;
                if (x > 630.0f)
                    break;
                const float h = 42.0f * std::pow (juce::jmax (0.05f, fb), (float) (n - 1));
                g.setColour (acc.withAlpha (0.95f - (float) n * 0.08f));
                g.fillRoundedRectangle ({ x, 236.0f - h, 5.0f, h }, juce::jmin (2.5f, h * 0.5f));
            }

            // LFO: Form und Punkt, der mitläuft
            g.setColour (miniBg);
            g.fillRoundedRectangle (lfoBox(), 7.0f);
            g.setColour (T.grid2);
            g.fillRect (juce::Rectangle<float> (lfoBox().getX() + 4.0f, 312.5f, lfoBox().getWidth() - 8.0f, 1.0f));
            const float amp = 20.0f * (target != 0 ? depth : 0.15f), w = lfoBox().getWidth() - 8.0f, x0 = lfoBox().getX() + 4.0f;
            juce::Path wave;
            for (int i = 0; i <= 60; ++i)
            {
                const float u = (float) i / 60.0f;
                const float y = 313.0f - std::sin (u * juce::MathConstants<float>::pi * 4.0f) * amp;
                if (i == 0) wave.startNewSubPath (x0 + u * w, y); else wave.lineTo (x0 + u * w, y);
            }
            const auto waveC = target != 0 ? acc : T.faint;
            g.setColour (waveC);
            g.strokePath (wave, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            const float ph = std::fmod (lfoPhase, 1.0f);
            g.fillEllipse (juce::Rectangle<float> (8.0f, 8.0f).withCentre ({ x0 + ph * w, 313.0f - std::sin (ph * juce::MathConstants<float>::pi * 4.0f) * amp }));
        }

        static juce::Rectangle<float> lfoBox()   { return { 504.0f, 288.0f, 112.0f, 50.0f }; }

        //--- Maus ---------------------------------------------------------------------
        void mouseMove (const juce::MouseEvent& e) override
        {
            const auto h = hit (e.position);
            if (h != hover)
            {
                hover = h;
                setMouseCursor (h == Drag::height ? juce::MouseCursor::UpDownResizeCursor
                                : h == Drag::source ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
                repaint();
            }
        }

        void mouseExit (const juce::MouseEvent&) override   { hover = Drag::none; repaint(); }

        void mouseDown (const juce::MouseEvent& e) override
        {
            dragging = hit (e.position);
            if (dragging == Drag::none && juce::Point<float> (cx, cy).getDistanceFrom (e.position) < rm + 14.0f)
                dragging = Drag::source;
            if (dragging == Drag::none)
                return;
            startPos = e.position;
            startAz = azimuth.plain();
            startDist = distance.plain();
            startEl = elevation.plain();
            if (dragging == Drag::source) { azimuth.begin(); distance.begin(); }
            else                          elevation.begin();
            if (! e.mods.isShiftDown())
                apply (e);
        }

        void mouseDrag (const juce::MouseEvent& e) override   { apply (e); }

        void mouseUp (const juce::MouseEvent&) override
        {
            if (dragging == Drag::source) { azimuth.end(); distance.end(); }
            else if (dragging == Drag::height) elevation.end();
            dragging = Drag::none;
            repaint();
        }

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            const auto h = hit (e.position);
            if (h == Drag::height)
                elevation.setOncePlain (0.0f);
            else if (juce::Point<float> (cx, cy).getDistanceFrom (e.position) < rm + 14.0f)
            {
                azimuth.reset();
                distance.reset();
            }
        }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            elevation.setOnce01 (elevation.value01() + pro::interact::wheelDelta (w, e.mods.isShiftDown()) * 4.0f);
        }

        juce::String getTooltip() override
        {
            const auto p = getMouseXYRelative().toFloat();
            if (p.x < 420.0f)   return pb::tr ("tip.pad");
            if (p.x < 486.0f)   return pb::tr ("tip.height");
            return {};
        }

    private:
        static constexpr float cx = 250.0f, cy = 180.0f, rm = 138.0f;
        enum class Drag { none, source, height };

        static juce::Point<float> centre()     { return { cx, cy }; }
        static float rOf (float m)             { return std::log (juce::jlimit (SpaceDsp::minDistance, SpaceDsp::maxDistance, m) / SpaceDsp::minDistance)
                                                        / std::log (SpaceDsp::maxDistance / SpaceDsp::minDistance) * rm; }
        static float metresFor (float r)       { return SpaceDsp::minDistance * std::pow (SpaceDsp::maxDistance / SpaceDsp::minDistance, juce::jlimit (0.0f, 1.0f, r / rm)); }
        static juce::Point<float> pointFor (float azDeg, float m)
        {
            const float a = juce::degreesToRadians (azDeg), r = rOf (m);
            return { cx + r * std::sin (a), cy - r * std::cos (a) };
        }
        static float hy (float deg)            { return 40.0f + (90.0f - deg) / 135.0f * 300.0f; }

        static juce::String readout (const SpaceDsp::Shown& p)
        {
            const int a = juce::roundToInt (p.azimuth);
            const auto dir = a == 0 ? pb::tr ("pad.dir.front") : std::abs (a) == 180 ? pb::tr ("pad.dir.back")
                                                                                      : pb::tr (a < 0 ? "pad.dir.left" : "pad.dir.right", std::abs (a));
            return pb::tr ("pad.readout2", dir, pro::fmt::number (p.distance, p.distance < 10.0f ? 1 : 0),
                           pro::fmt::realMinus (juce::String (juce::roundToInt (p.elevation))));
        }

        Drag hit (juce::Point<float> p) const
        {
            if (juce::Rectangle<float> (446.0f, 30.0f, 32.0f, 320.0f).contains (p))
                return Drag::height;
            const auto pos = position();
            if (pointFor (pos.azimuth, pos.distance).getDistanceFrom (p) < 16.0f)
                return Drag::source;
            return Drag::none;
        }

        void apply (const juce::MouseEvent& e)
        {
            const bool fine = e.mods.isShiftDown();
            if (dragging == Drag::height)
            {
                const float v = fine ? startEl + (startPos.y - e.position.y) * pro::interact::fineFactor * 135.0f / 300.0f
                                     : 90.0f - (e.position.y - 40.0f) / 300.0f * 135.0f;
                elevation.setPlain (juce::jlimit (SpaceDsp::minElevation, SpaceDsp::maxElevation, v));
            }
            else if (dragging == Drag::source)
            {
                auto p = e.position;
                if (fine)
                    p = pointFor (startAz, startDist) + (e.position - startPos) * pro::interact::fineFactor;
                const auto d = p - centre();
                azimuth.setPlain ((float) juce::roundToInt (juce::radiansToDegrees (std::atan2 (d.x, -d.y))));
                distance.setPlain (metresFor (d.getDistanceFromOrigin()));
            }
            repaint();
        }

        juce::AudioProcessorValueTreeState& params;
        std::function<SpaceDsp::Shown()> shown;
        pro::ParamRef azimuth, distance, elevation;
        Drag hover = Drag::none, dragging = Drag::none;
        juce::Point<float> startPos;
        float startAz = 0.0f, startDist = 1.0f, startEl = 0.0f;
    };

    //==============================================================================
    class Editor : public pro::Editor
    {
    public:
        Editor (pb::Processor& p, std::function<SpaceDsp::Shown()> shownPosition)
            : pro::Editor (p, pro::accentFor ("Reverb 3D")), params (p.params), display (p.params, std::move (shownPosition)),
              gPosition ("section.position"), gRoom ("section.room"), gDelay ("section.delay"), gLfo ("section.lfo"), modeCaption ("param.mode"),
              air (p.params, "air", 150, 46), travel (p.params, "travel", "param.travel", true),
              size (p.params, "size", 40), damping (p.params, "damping", 40), dlyTime (p.params, "dly_time", 40), dlyFb (p.params, "dly_fb", 40),
              duck (p.params, "duck", 74), echo (p.params, "dly_level", 62), toReverb (p.params, "dly_room", 62),
              rate (p.params, "lfo_rate", 52), depth (p.params, "lfo_depth", 48),
              target (p.params, "lfo_target", "label.target", 66.0f), sync (p.params, "lfo_sync", "label.sync", 66.0f),
              mode (p.params, "mode", 22, 10, 11.0f),
              distance (p.params, "distance"), direction (p.params, "azimuth", 62), room (p.params, "room", 62), width (p.params, "width", 58),
              tilt (p.params, "tilt", 58), mix (p.params, "mix", 58), output (p.params, "output", 50)
        {
            auto& c = content();
            c.addAndMakeVisible (display);
            c.addAndMakeVisible (shade);
            for (auto* comp : std::initializer_list<juce::Component*> { &gPosition, &gRoom, &gDelay, &gLfo, &air, &travel, &size, &damping, &dlyTime,
                                                                        &dlyFb, &duck, &echo, &toReverb, &rate, &depth, &target, &sync, &modeCaption,
                                                                        &mode, &distance, &direction, &room, &width, &tilt, &mix, &output })
                c.addAndMakeVisible (comp);

            air.setTooltipKey ("tip.air");
            travel.setTooltipKey ("tip.travel");
            duck.setTooltipKey ("tip.duck");
            echo.setTooltipKey ("tip.dly_level");
            toReverb.setTooltipKey ("tip.dly_room");
            target.setTooltipKey ("tip.lfo_target");
            sync.setTooltipKey ("tip.lfo_sync");
            depth.setTooltipKey ("tip.lfo_depth");
            dlyTime.setCaptionKey ("label.time");
            toReverb.setCaptionKey ("label.toReverb");   // kurz: steht am rechten Rand der Box
            rate.setCaptionKey ("label.rate");
            depth.setCaptionKey ("label.depth");
            rate.setFormatter ([] (float v) { return pro::fmt::number (v, v < 0.1f ? 3 : 2) + " Hz"; });
            direction.setFormatter ([] (float v) { return pro::fmt::realMinus (juce::String (juce::roundToInt (v))) + juce::String::fromUTF8 ("°"); });
            distance.setFormatter ([] (float v) { return pro::fmt::number (v, v < 10.0f ? 1 : 0) + " m"; });

            setHintKey ("hint.space");
            layoutContent();
            tick();
        }

    protected:
        void layoutContent() override
        {
            // Konsole: 150 hoch am unteren Rand des Inhalts (Oberkante 370), Maße aus Reverb3D.dc.html
            constexpr int top = contentH - 150;
            display.setBounds (0, 0, designW, contentH);
            shade.setBounds (0, top, designW, 150);

            gPosition.setBounds (504, 22, 200, 14);
            gRoom.setBounds (504, 70, 200, 14);
            gDelay.setBounds (504, 170, 200, 14);
            gLfo.setBounds (504, 270, 200, 14);
            air.setTopLeftPosition (504, 38);
            air.setSize (air.preferredSize().x, air.preferredSize().y);
            travel.setTopCentre (870, 38);
            size.setTopCentre (560, 84);
            damping.setTopCentre (670, 84);
            dlyTime.setTopCentre (692, 180);
            dlyFb.setTopCentre (776, 180);
            duck.setTopCentre (820, 100);
            echo.setTopCentre (846, 192);
            toReverb.setTopCentre (914, 192);
            rate.setTopCentre (868, 290);
            depth.setTopCentre (922, 290);
            layoutLfoFields();

            modeCaption.setBounds (24, top + 30, 200, 14);
            mode.setBounds (24, top + 30 + 14 + 6, mode.preferredSize().x, 22);
            distance.setTopCentre (250, top + 2);
            const int knobX[] = { 394, 508, 614, 716, 818, 910 };
            int i = 0;
            for (auto* k : { &direction, &room, &width, &tilt, &mix, &output })
            {
                k->setTopCentre (knobX[i], top + 60 - (k->getKnobSize() + 12) / 2);
                ++i;
            }
        }

        void tick() override
        {
            display.wavePhase = std::fmod (display.wavePhase + 0.035f / 0.08f / 30.0f, 1.0f);   // Mockup: 0,035 je 80 ms
            const float hz = display.value ("lfo_rate");
            display.lfoPhase = std::fmod (display.lfoPhase + juce::jmax (0.3f, hz) * 0.04f * 12.5f / 30.0f, 1.0f);
            display.repaint (0, 0, designW, 370);
            const bool lfoOn = juce::roundToInt (display.value ("lfo_target")) != 0;
            rate.setAlpha (lfoOn ? 1.0f : 0.4f);
            depth.setAlpha (lfoOn ? 1.0f : 0.4f);
            if (target.getWidth() != target.preferredSize().x || sync.getWidth() != sync.preferredSize().x)
                layoutLfoFields();
        }

    private:
        /** TARGET und SYNC rechts neben der LFO-Anzeige (Breite folgt dem längsten Eintrag). */
        void layoutLfoFields()
        {
            const int x = (int) Display::lfoBox().getRight() + 6;
            target.setBounds (x, 292, target.preferredSize().x, target.preferredSize().y);
            sync.setBounds (target.getRight() + 4, 292, sync.preferredSize().x, sync.preferredSize().y);
        }

        juce::AudioProcessorValueTreeState& params;
        Display display;
        pro::ConsoleShade shade;
        GroupLabel gPosition, gRoom, gDelay, gLfo;
        Caption modeCaption;
        pro::Rail air;
        Tag travel;
        pro::Knob size, damping, dlyTime, dlyFb;
        Arc duck, echo, toReverb, rate, depth;
        ColumnField target, sync;
        pro::Pills mode;
        pro::RingKnob distance;
        pro::Knob direction, room, width, tilt, mix, output;
    };
}
