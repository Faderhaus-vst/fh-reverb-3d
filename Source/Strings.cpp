// FH Reverb 3D: Wörterbuch Englisch/Deutsch (Schlüssel, Englisch, Deutsch). Anleitung: PB Kit\I18N.md.
// Preset-Kategorien und -Namen sind die bisherigen deutschen Namen (werden im Projekt gespeichert) - nie ändern.
#include "PbI18n.h"

const pb::i18n::Table& pb::i18n::pluginStrings()
{
    static const Table table {
        // Parameter
        { "param.mode",       "Mode",          "Modus" },
        { "param.azimuth",    "Direction",     "Richtung" },
        { "param.distance",   "Distance",      "Entfernung" },
        { "param.room",       "Room",          "Raum" },
        { "param.width",      "Width",         "Width" },
        { "param.tilt",       "Tilt",          "Tilt" },
        { "param.mix",        "Mix",           "Mix" },
        { "param.output",     "Output",        "Output" },
        { "param.elevation",  "Height",        "Höhe" },
        { "param.air",        "Air",           "Luft" },
        { "param.travel",     "Travel Time",   "Laufzeit" },
        { "param.size",       "Size",          "Größe" },
        { "param.damping",    "Damping",       "Dämpfung" },
        { "param.duck",       "Ducking",       "Ducking" },
        { "param.dly_time",   "Delay Time",    "Delay-Zeit" },
        { "param.dly_fb",     "Feedback",      "Feedback" },
        { "param.dly_level",  "Echo",          "Echo" },
        { "param.dly_room",   "To Reverb",     "In den Hall" },
        { "param.lfo_target", "LFO Target",    "LFO-Ziel" },
        { "param.lfo_sync",   "LFO Sync",      "LFO-Takt" },
        { "param.lfo_rate",   "LFO Rate",      "LFO-Rate" },
        { "param.lfo_depth",  "LFO Depth",     "LFO-Tiefe" },

        // Auswahl (Reihenfolge im Parameter nie ändern)
        { "choice.mode.headphones",     "Phones",      "Kopfhörer" },     // Feld der Reglerzeile ist schmal
        { "choice.mode.speakers",       "Speakers",    "Boxen" },         // "Lautsprecher" passt nicht ins Feld
        { "choice.lfo_target.off",      "Off",         "Aus" },
        { "choice.lfo_target.circle",   "Circle",      "Kreisen" },
        { "choice.lfo_target.sway",     "Sway",        "Pendeln" },
        { "choice.lfo_target.distance", "Distance",    "Entfernung" },
        { "choice.lfo_target.height",   "Height",      "Höhe" },
        { "choice.lfo_target.room",     "Room Pump",   "Hall pumpen" },
        { "choice.lfo_sync.free",       "Free",        "Frei" },
        { "choice.lfo_sync.bars4",      "4 Bars",      "4 Takte" },
        { "choice.lfo_sync.bars2",      "2 Bars",      "2 Takte" },
        { "choice.lfo_sync.bar1",       "1 Bar",       "1 Takt" },

        // Seitenleiste
        { "section.position", "Position",  "Position" },
        { "section.room",     "Room",      "Raum" },
        { "section.delay",    "Delay",     "Delay" },
        { "section.lfo",      "LFO",       "LFO" },
        { "label.time",       "Time",      "Zeit" },
        { "label.toReverb",   "To Reverb", "Zum Hall" },
        { "label.target",     "Target",    "Ziel" },
        { "label.sync",       "Sync",      "Takt" },
        { "label.rate",       "Rate",      "Rate" },
        { "label.depth",      "Depth",     "Tiefe" },

        // Tooltips
        { "tip.pad",          "Drag the source: direction and distance. Mouse wheel: height. Double-click: front, 1 m.\n"
                              "Strip on the right: drag the height. Shift: fine.",
                              "Quelle ziehen: Richtung und Entfernung. Mausrad: Höhe. Doppelklick: vorn, 1 m.\n"
                              "Streifen rechts: Höhe ziehen. Shift: fein." },
        { "tip.air",          "How much the air absorbs the highs with distance",
                              "Wie stark die Luft mit der Entfernung die Höhen schluckt" },
        { "tip.travel",       "Sound needs 2.9 ms per metre: far away, the track arrives later (pitch effect while moving)",
                              "Schall braucht 2,9 ms je Meter: weit weg kommt die Spur später an (beim Bewegen mit Tonhöhen-Effekt)" },
        { "tip.duck",         "Room and delay step aside while the track is playing",
                              "Raum und Delay weichen der Spur aus, solange sie spielt" },
        { "tip.dly_level",    "Level of the echoes; they jump binaurally between two points left and right of the source",
                              "Pegel der Echos; sie springen binaural zwischen zwei Punkten links und rechts der Quelle" },
        { "tip.dly_room",     "How much of the echoes runs into the room",
                              "Wie viel der Echos in den Raum läuft" },
        { "tip.lfo_target",   "Circle: once around the head per cycle. Sway: back and forth. Distance, Height: in and out. "
                              "Room Pump: lowers the room level in time.",
                              "Kreisen: einmal um den Kopf je Periode. Pendeln: hin und her. Entfernung, Höhe: vor und zurück. "
                              "Hall pumpen: Raumanteil im Takt absenken." },
        { "tip.lfo_sync",     "Free = rate in Hz, otherwise in song tempo",
                              "Frei = Rate in Hz, sonst im Songtempo" },
        { "tip.lfo_depth",    "Affects Sway, Distance, Height and Room Pump (Circle always goes all the way round)",
                              "Wirkt bei Pendeln, Entfernung, Höhe und Hall pumpen (Kreisen läuft immer ganz herum)" },

        // Positions-Pad
        { "pad.front",           "Front",                   "Vorn" },
        { "pad.back",            "Back",                    "Hinten" },
        { "pad.left",            "L",                       "L" },
        { "pad.right",           "R",                       "R" },
        { "pad.height",          "Height",                  "Höhe" },
        { "pad.readout",         "{0}   {1} m   Height {2}\xc2\xb0", "{0}   {1} m   Höhe {2}\xc2\xb0" },
        { "pad.readout2",        "{0}  {1} m  ·  height {2}°", "{0}  {1} m  ·  Höhe {2}°" },
        { "tip.height",          "Height of the source: drag the bar, double-click = 0°, mouse wheel on the map also changes it",
                                 "Höhe der Quelle: Balken ziehen, Doppelklick = 0°, Mausrad auf der Karte ändert sie auch" },
        { "hint.space",          "Drag the source around the head · drag the height bar · ripples show the reverb travelling",
                                 "Quelle um den Kopf ziehen · Höhenbalken ziehen · Ringe zeigen den Weg des Halls" },
        { "pad.mode.headphones", "Headphones (binaural)",   "Kopfhörer (binaural)" },
        { "pad.mode.speakers",   "Speakers",                "Lautsprecher" },
        { "pad.dir.front",       "front",                   "vorn" },
        { "pad.dir.back",        "back",                    "hinten" },
        { "pad.dir.left",        "{0}\xc2\xb0 left",        "{0}\xc2\xb0 links" },
        { "pad.dir.right",       "{0}\xc2\xb0 right",       "{0}\xc2\xb0 rechts" },

        // Preset-Kategorien (Bewegung kommt aus dem Kit)
        { "Platzierung",  "Placement", "Platzierung" },
        { "Bühne",        "Stage",     "Bühne" },
        { "Echo",         "Echo",      "Echo" },
        { "Räume",        "Rooms",     "Räume" },
        { "Lautsprecher", "Speakers",  "Lautsprecher" },

        // Preset-Namen
        { "Nah vorn",           "Close Front",         "Nah vorn" },
        { "Links vorn",         "Front Left",          "Links vorn" },
        { "Rechts hinten",      "Rear Right",          "Rechts hinten" },
        { "Über dem Kopf",      "Above the Head",      "Über dem Kopf" },
        { "Ganz weit weg",      "Far Far Away",        "Ganz weit weg" },
        { "Gesang Mitte",       "Vocal Centre",        "Gesang Mitte" },
        { "Gitarre links",      "Guitar Left",         "Gitarre links" },
        { "Keys rechts",        "Keys Right",          "Keys rechts" },
        { "Chor breit hinten",  "Wide Choir Behind",   "Chor breit hinten" },
        { "Schlagzeug im Raum", "Drums in the Room",   "Schlagzeug im Raum" },
        { "Kreisen langsam",    "Slow Circle",         "Kreisen langsam" },
        { "Kreisen im Takt",    "Circle in Time",      "Kreisen im Takt" },
        { "Pendeln",            "Sway",                "Pendeln" },
        { "Kommen und Gehen",   "Come and Go",         "Kommen und Gehen" },
        { "Hall pumpt",         "Pumping Room",        "Hall pumpt" },
        { "Ping-Pong kurz",     "Short Ping-Pong",     "Ping-Pong kurz" },
        { "Weites Echo",        "Wide Echo",           "Weites Echo" },
        { "Dub im Raum",        "Dub in the Room",     "Dub im Raum" },
        { "Kleiner Raum",       "Small Room",          "Kleiner Raum" },
        { "Studio",             "Studio",              "Studio" },
        { "Halle",              "Hall",                "Halle" },
        { "Kathedrale",         "Cathedral",           "Kathedrale" },
        { "Panorama links",     "Pan Left",            "Panorama links" },
        { "Breit und nah",      "Wide and Close",      "Breit und nah" },
        { "Hinten im Raum",     "Back of the Room",    "Hinten im Raum" },
    };
    return table;
}
