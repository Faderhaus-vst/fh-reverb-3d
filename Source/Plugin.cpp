#include "PbPlugin.h"
#include "SpaceDsp.h"
#include "ProEditor.h"

using namespace juce;

namespace
{
    const String degreeSign { CharPointer_UTF8 ("\xc2\xb0") };

    // Grad ganzzahlig mit echtem Minus (String (v, 0) gäbe in JUCE volle Genauigkeit aus); Name über das Wörterbuch
    std::unique_ptr<AudioParameterFloat> degParam (const String& id, const String& nameKey, float min, float max, float def)
    {
        return std::make_unique<pb::Translated<AudioParameterFloat>> (ParameterID { id, 1 }, nameKey, NormalisableRange<float> (min, max, 1.0f), def,
            AudioParameterFloatAttributes().withLabel (degreeSign).withStringFromValueFunction ([] (float v, int)
            {
                return ds::alu::withRealMinus (String (roundToInt (v))) + degreeSign;
            }));
    }

    // LFO-Rate 0,02 … 10 Hz logarithmisch, mit Nachkommastellen
    std::unique_ptr<AudioParameterFloat> rateParam (const String& id, const String& nameKey, float min, float max, float def)
    {
        NormalisableRange<float> range (min, max);
        range.setSkewForCentre (std::sqrt (min * max));
        return std::make_unique<pb::Translated<AudioParameterFloat>> (ParameterID { id, 1 }, nameKey, range, def,
            AudioParameterFloatAttributes().withLabel ("Hz").withStringFromValueFunction ([] (float v, int)
            {
                return String (v, v < 0.1f ? 3 : (v < 1.0f ? 2 : 1)) + " Hz";
            }));
    }
}

/** FH Reverb 3D: eine Spur im Raum platzieren - Richtung, Höhe und Entfernung um den Hörer, binaural oder für
    Lautsprecher, mit Raumanteil, Delay und LFO. */
class SpaceProcessor : public pb::Processor
{
public:
    SpaceProcessor() : pb::Processor (createLayout()) {}

    // IDs, Reihenfolge, Bereiche und Auswahl-Reihenfolgen nie ändern - nur die Namen sind Wörterbuch-Schlüssel
    static pb::Layout createLayout()
    {
        pb::Layout layout;
        // Reglerzeile
        layout.add (pb::choiceParam ("mode", "param.mode", { "choice.mode.headphones", "choice.mode.speakers" }, 0));
        layout.add (degParam ("azimuth", "param.azimuth", -180.0f, 180.0f, 0.0f));
        layout.add (pb::floatParam ("distance", "param.distance", SpaceDsp::minDistance, SpaceDsp::maxDistance, 1.0f, "m", 4.0f, 1));
        layout.add (pb::percentParam ("room", "param.room", 0.3f));
        layout.add (pb::percentParam ("width", "param.width", 1.0f));
        layout.add (pb::floatParam ("tilt", "param.tilt", -6.0f, 6.0f, 0.0f, "dB", 0.0f, 1));
        layout.add (pb::percentParam ("mix", "param.mix", 1.0f));
        layout.add (pb::dbParam ("output", "param.output", -24.0f, 12.0f, 0.0f));
        // Seitenleiste
        layout.add (degParam ("elevation", "param.elevation", SpaceDsp::minElevation, SpaceDsp::maxElevation, 0.0f));
        layout.add (pb::percentParam ("air", "param.air", 1.0f));
        layout.add (pb::boolParam ("travel", "param.travel", false));
        layout.add (pb::percentParam ("size", "param.size", 0.4f));
        layout.add (pb::percentParam ("damping", "param.damping", 0.5f));
        layout.add (pb::percentParam ("duck", "param.duck", 0.0f));
        layout.add (pb::msParam ("dly_time", "param.dly_time", 20.0f, SpaceDsp::maxDelayMs, 250.0f));
        layout.add (pb::percentParam ("dly_fb", "param.dly_fb", 0.35f));
        layout.add (pb::percentParam ("dly_level", "param.dly_level", 0.0f));
        layout.add (pb::percentParam ("dly_room", "param.dly_room", 0.5f));
        layout.add (pb::choiceParam ("lfo_target", "param.lfo_target", { "choice.lfo_target.off", "choice.lfo_target.circle", "choice.lfo_target.sway",
                                                                         "choice.lfo_target.distance", "choice.lfo_target.height", "choice.lfo_target.room" }, 0));
        layout.add (pb::choiceParam ("lfo_sync", "param.lfo_sync", { "choice.lfo_sync.free", "choice.lfo_sync.bars4", "choice.lfo_sync.bars2",
                                                                     "choice.lfo_sync.bar1", "1/2", "1/4", "1/8" }, 0));
        layout.add (rateParam ("lfo_rate", "param.lfo_rate", 0.02f, 10.0f, 0.25f));
        layout.add (pb::percentParam ("lfo_depth", "param.lfo_depth", 0.5f));
        return layout;
    }

    StringArray getEditorParameters() const override { return {}; }   // eigener Editor (createEditor)
    // Akzent der Profi-Linie (palette.json): FH Reverb 3D
    Colour getPluginColour() const override { return pb::pro::accentFor ("Reverb 3D").dark; }

    // Editor der FH Profi-Linie (Source/ProEditor.h); die Karte zeigt die vom DSP gemeldete (bewegte) Position
    AudioProcessorEditor* createEditor() override
    {
        // Editor-Bild ohne Host (PB_DEMO=1): Quelle wie im Mockup vorn links, 3 m, 15° hoch
        if (SystemStats::getEnvironmentVariable ("PB_DEMO", {}).isNotEmpty())
            for (auto [id, v] : { std::pair<const char*, float> { "azimuth", -35.0f }, { "distance", 3.0f }, { "elevation", 15.0f } })
                if (auto* p = params.getParameter (id))
                    p->setValueNotifyingHost (p->convertTo0to1 (v));
        return new s3ui::Editor (*this, [this] { return dsp.getShownPosition(); });
    }

    // Werks-Presets: je Kategorie von zurückhaltend bis extrem. Modus 1 = Lautsprecher. LFO-Ziel: 1 Kreisen,
    // 2 Pendeln, 3 Entfernung, 4 Höhe, 5 Hall pumpen. LFO-Takt: 0 frei, 3 = 1 Takt, 5 = 1/4.
    std::vector<pb::Preset> getFactoryPresets() const override
    {

        return {
            { "Platzierung", "Nah vorn",              { { "distance", 0.7f }, { "room", 12 } } },
            { "Platzierung", "Links vorn",            { { "azimuth", -35 }, { "distance", 2.0f } } },
            { "Platzierung", "Rechts hinten",         { { "azimuth", 135 }, { "distance", 3.0f } } },
            { "Platzierung", "Über dem Kopf",    { { "elevation", 70 }, { "distance", 1.5f } } },
            { "Platzierung", "Ganz weit weg",         { { "distance", 25.0f }, { "room", 45 }, { "travel", 1 } } },

            { "Bühne", "Gesang Mitte",           { { "distance", 1.5f }, { "room", 20 }, { "size", 30 } } },
            { "Bühne", "Gitarre links",          { { "azimuth", -40 }, { "distance", 3.0f }, { "room", 25 }, { "width", 60 } } },
            { "Bühne", "Keys rechts",            { { "azimuth", 45 }, { "distance", 3.5f }, { "room", 25 } } },
            { "Bühne", "Chor breit hinten",      { { "distance", 5.0f }, { "room", 35 }, { "size", 50 } } },
            { "Bühne", "Schlagzeug im Raum",     { { "distance", 6.0f }, { "room", 40 }, { "size", 55 }, { "tilt", -1.5f } } },

            { "Bewegung", "Kreisen langsam",          { { "lfo_target", 1 }, { "lfo_rate", 0.1f }, { "distance", 2.0f } } },
            { "Bewegung", "Kreisen im Takt",          { { "lfo_target", 1 }, { "lfo_sync", 3 }, { "distance", 2.0f } } },
            { "Bewegung", "Pendeln",                  { { "lfo_target", 2 }, { "lfo_rate", 0.3f }, { "lfo_depth", 60 } } },
            { "Bewegung", "Kommen und Gehen",         { { "lfo_target", 3 }, { "lfo_rate", 0.1f }, { "lfo_depth", 70 }, { "distance", 3.0f } } },
            { "Bewegung", "Hall pumpt",               { { "lfo_target", 5 }, { "lfo_sync", 5 }, { "lfo_depth", 80 }, { "room", 50 } } },

            { "Echo", "Ping-Pong kurz",               { { "dly_level", 40 }, { "dly_time", 180.0f }, { "dly_fb", 30 } } },
            { "Echo", "Weites Echo",                  { { "dly_level", 35 }, { "dly_time", 420.0f }, { "dly_fb", 45 }, { "room", 40 }, { "dly_room", 70 } } },
            { "Echo", "Dub im Raum",                  { { "dly_level", 50 }, { "dly_time", 375.0f }, { "dly_fb", 70 }, { "dly_room", 90 }, { "duck", 50 }, { "room", 45 } } },

            { "Räume", "Kleiner Raum",           { { "size", 15 }, { "room", 30 }, { "damping", 60 } } },
            { "Räume", "Studio",                 { { "size", 30 }, { "room", 25 } } },
            { "Räume", "Halle",                  { { "size", 80 }, { "room", 45 }, { "damping", 35 }, { "distance", 4.0f } } },
            { "Räume", "Kathedrale",             { { "size", 100 }, { "room", 60 }, { "damping", 20 }, { "distance", 8.0f } } },

            { "Lautsprecher", "Panorama links",       { { "mode", 1 }, { "azimuth", -50 } } },
            { "Lautsprecher", "Breit und nah",        { { "mode", 1 }, { "room", 15 }, { "distance", 0.8f } } },
            { "Lautsprecher", "Hinten im Raum",       { { "mode", 1 }, { "azimuth", 160 }, { "distance", 3.0f }, { "room", 30 } } },
        };
    }

    //--- DSP -----------------------------------------------------------------------------
    void prepareDsp (double newSampleRate, int maxBlockSize, int numChannels) override
    {
        dsp.prepare (newSampleRate, maxBlockSize, numChannels);
    }

    void resetDsp() override { dsp.reset(); }

    double getTailLengthSeconds() const override { return SpaceDsp::tailSeconds (settings()); }

    void processDsp (AudioBuffer<float>& buffer) override
    {
        auto s = settings();
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
            {
                if (auto bpm = pos->getBpm())
                    s.bpm = jlimit (20.0, 999.0, *bpm);
                if (pos->getIsPlaying())
                    if (auto ppq = pos->getPpqPosition())
                        s.ppq = jmax (0.0, *ppq);
            }
        dsp.process (buffer, s);
    }

private:
    SpaceDsp::Settings settings() const
    {
        static constexpr double syncBeats[] = { 0.0, 16.0, 8.0, 4.0, 2.0, 1.0, 0.5 };
        SpaceDsp::Settings s;
        s.mode = roundToInt (param ("mode"));
        s.azimuth = param ("azimuth");
        s.elevation = param ("elevation");
        s.distance = param ("distance");
        s.travel = param ("travel") > 0.5f;
        s.air = param ("air");
        s.room = param ("room");
        s.size = param ("size");
        s.damping = param ("damping");
        s.duck = param ("duck");
        s.width = param ("width");
        s.tiltDb = param ("tilt");
        s.delayMs = param ("dly_time");
        s.delayFeedback = 0.95f * param ("dly_fb");
        s.delayLevel = param ("dly_level");
        s.delayToRoom = param ("dly_room");
        s.lfoTarget = roundToInt (param ("lfo_target"));
        s.lfoBeats = syncBeats[jlimit (0, 6, roundToInt (param ("lfo_sync")))];
        s.lfoHz = param ("lfo_rate");
        s.lfoDepth = param ("lfo_depth");
        s.mix = param ("mix");
        s.outputDb = param ("output");
        return s;
    }

    SpaceDsp dsp;
};

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SpaceProcessor(); }
