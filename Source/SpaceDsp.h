#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <atomic>
#include <vector>

/** DSP von FH Reverb 3D - ohne JUCE-Processor, damit der Test ihn direkt messen kann.

    Eine Spur im Raum platzieren: Richtung (Azimut, Höhe) und Entfernung um einen Hörer.
    Kopfhörer-Modus binaural (Laufzeit zwischen den Ohren, Kopfschatten, Ohrmuschel - Modell wie FH Reverb 3D),
    Lautsprecher-Modus als Panorama ohne Laufzeit (mono-kompatibel). Entfernung: Pegel (1/r), Luftdämpfung
    (Höhen), Verhältnis direkt zu Raum (der Raumanteil bleibt, der Direktschall wird leiser) und auf Wunsch Laufzeit.
    Raum: frühe Reflexionen aus einem Schuhkarton-Raum (Spiegelquellen 1. und 2. Ordnung) und eine späte
    Hallfahne (FDN mit 8 Leitungen). Dazu Width (Seitenanteil einer Stereo-Spur), Tilt, ein binaurales
    Ping-Pong-Delay mit Einspeisung in den Hall, ein LFO (Kreisen, Pendeln, Entfernung, Höhe, Hall pumpen)
    und Ducking des Raumanteils. Latenz 0. */
class SpaceDsp
{
public:
    enum Mode { headphones = 0, speakers = 1 };
    enum LfoTarget { lfoOff = 0, lfoCircle, lfoSway, lfoDistance, lfoHeight, lfoRoom };

    static constexpr float minDistance = 0.5f, maxDistance = 50.0f;   // Meter; 1 m = Bezugspegel (0 dB)
    static constexpr float minElevation = -45.0f, maxElevation = 90.0f;
    static constexpr float maxDelayMs = 2000.0f;
    static constexpr float speedOfSound = 343.0f;

    struct Settings
    {
        float azimuth = 0.0f;       // Grad, 0 = vorn, +90 = rechts, ±180 = hinten
        float elevation = 0.0f;     // Grad
        float distance = 1.0f;      // Meter
        bool travel = false;        // Laufzeit über die Entfernung (2,9 ms je Meter)
        float air = 1.0f;           // 0..1: Luftdämpfung der Höhen mit der Entfernung

        float room = 0.3f;          // 0..1 Raumanteil (früh + spät)
        float size = 0.4f;          // 0..1 Raumgröße (Maße, Nachhallzeit)
        float damping = 0.5f;       // 0..1 Höhendämpfung der Wände
        float duck = 0.0f;          // 0..1 Raumanteil und Delay weichen dem Eingang aus

        float width = 1.0f;         // 0..1 Seitenanteil einer Stereo-Spur (0 = mono an einem Punkt)
        float tiltDb = 0.0f;        // dunkler / heller (Drehpunkt 800 Hz)

        float delayMs = 250.0f;
        float delayFeedback = 0.35f;   // 0..0,95
        float delayLevel = 0.0f;       // 0..1
        float delayToRoom = 0.5f;      // 0..1: wie viel des Delays in den Hall läuft

        int lfoTarget = lfoOff;
        float lfoHz = 0.25f;
        float lfoDepth = 0.5f;         // 0..1
        double lfoBeats = 0.0;         // > 0: LFO im Takt, Länge einer Periode in Vierteln
        double ppq = -1.0;             // Song-Position in Vierteln (>= 0 nur, wenn der Host läuft)
        double bpm = 120.0;

        int mode = headphones;
        float mix = 1.0f;
        float outputDb = 0.0f;
    };

    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset();

    /** Verarbeitet den Block an Ort und Stelle (1 oder 2 Kanäle). Einstellungen werden geglättet übernommen. */
    void process (juce::AudioBuffer<float>&, const Settings&);

    /** Aktuelle (geglättete, mit dem LFO bewegte) Position, für die Anzeige. */
    struct Shown { float azimuth = 0.0f, elevation = 0.0f, distance = 1.0f; };
    Shown getShownPosition() const noexcept
    {
        return { shownAz.load (std::memory_order_relaxed), shownEl.load (std::memory_order_relaxed),
                 shownDist.load (std::memory_order_relaxed) };
    }

    /** Raummaße in Metern (Breite, Tiefe, Höhe) zur Raumgröße - auch für die Anzeige. */
    static void roomDimensions (float size, float& width, float& depth, float& height);

    /** Nachhallzeit RT60 in Sekunden. */
    static float reverbTime (float size, float damping);

    /** Ausklingzeit in Sekunden (für den Host). */
    static double tailSeconds (const Settings&);

    /** Hochtonverlust der Luft in dB (Shelf über 3 kHz) zur Entfernung. */
    static float airLossDb (float distance, float air);

private:
    static constexpr int controlInterval = 32;
    static constexpr int numLines = 8;
    static constexpr int maxImages = 24;   // 6 Spiegelquellen 1. Ordnung + 18 zweiter Ordnung

    struct Biquad
    {
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f, z1 = 0.0f, z2 = 0.0f;
        void setPeak (float hz, float q, float gainDb, float fs);
        void setHighShelf (float hz, float gainDb, float fs);
        void clear() { z1 = z2 = 0.0f; }
        float tick (float x) noexcept
        {
            const float y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    /** Linear über einen Steuerblock gleitender Wert. */
    struct Ramp
    {
        float value = 0.0f, inc = 0.0f;
        void to (float target, float invCount, bool snap)
        {
            if (snap) { value = target; inc = 0.0f; }
            else      { inc = (target - value) * invCount; }
        }
        float next() noexcept { const float v = value; value += inc; return v; }
    };

    struct Smooth { float value = 0.0f; void step (float target, float k) { value += k * (target - value); } };

    /** Ein Ohr: Laufzeit, Pegel, Kopfschatten (einpolige Weiche) und Ohrmuschel/Klangfarbe. */
    struct Ear
    {
        Ramp delay, gain, shadow;
        float lp = 0.0f;
        Biquad notch, shelf;
        bool filtered = false;
    };

    struct EarTarget { float delay = 0.0f, gain = 1.0f, shadow = 1.0f, notchHz = 8000.0f, notchDb = 0.0f, shelfDb = 0.0f; };

    struct Tap { Ramp delay[2], gain[2]; };

    void updateControl (const Settings&, int blockLength);
    void computeEars (float azRad, float elRad, int mode, EarTarget out[2]) const;
    void clearState();
    float readRing (const float* ring, int mask, int pos, float delay) const noexcept;
    float readLinear (const float* ring, int mask, int pos, float delay) const noexcept;

    double sampleRate = 48000.0;
    float fs = 48000.0f;
    int channels = 2;

    // Quelle: Mitte (mit Luft), Seite (mit Luft), Raum (ohne Luft, für Reflexionen und Fahne)
    std::vector<float> rings[3];
    int ringSize = 0, ringMask = 0, writePos = 0;
    float maxRingDelay = 0.0f;

    float tiltLp[2] {}, airLp[2] {};
    Ramp tiltLow, tiltHigh, airGain, sideGain, sideDelay, distGainRamp;
    Ear ears[2];
    float tiltCoef = 0.0f, shadowCoef = 0.0f, airCoef = 0.0f, envAttack = 0.0f, envRelease = 0.0f;

    // geglättete Einstellungen (Steuerrate)
    Smooth dirX, dirY, dirZ, logDist, width, tilt, room, size, damping, duck, air, travelOn,
           delayTime, delayFb, delayLevel, delayToRoom, lfoDepth, mix, outLevel;
    int mode = headphones;
    float wetFadeValue = 1.0f;      // Moduswechsel: kurz aus- und wieder einblenden
    Ramp wetFade, mixRamp, outRamp;
    bool first = true;
    double lfoPhase = 0.0;

    // frühe Reflexionen
    Tap taps[maxImages];
    int numImages = 0;
    float earlyLp[2] {}, earlyLpCoef = 0.5f;

    // späte Hallfahne
    std::vector<float> lineData;
    int lineSize = 0, lineMask = 0, linePos = 0;
    float lineDelay[numLines] {}, lineFeedback[numLines] {}, lineLp[numLines] {}, lineDamp = 0.5f;
    Ramp lateIn, preDelay;
    float lateHp[2] {}, lateHpCoef = 0.0f;

    // binaurales Delay (Ping-Pong zwischen zwei Punkten)
    std::vector<float> echo[2];
    int echoSize = 0, echoMask = 0, echoPos = 0;
    float echoLp[2] {}, echoHp[2] {}, echoShadowLp[2][2] {}, echoLpCoef = 0.5f, echoHpCoef = 0.0f;
    Ramp echoTime, echoFb, echoLevel, echoRoom;
    Ramp echoEarGain[2][2], echoEarDelay[2][2], echoEarShadow[2][2];

    // Pegel
    float envelope = 0.0f;
    Ramp roomGain;

    std::atomic<float> shownAz { 0.0f }, shownEl { 0.0f }, shownDist { 1.0f };
};
