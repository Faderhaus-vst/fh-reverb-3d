// Messprogramm für FH Reverb 3D - läuft im Release-CI, Release nur wenn alles grün ist.
#include "SpaceDsp.h"
#include "PbTest.h"

namespace
{
    using S = SpaceDsp::Settings;

    /** Trocken gemessen: kein Raum, kein Delay, keine Luft - nur Richtung und Entfernung. */
    S dry()
    {
        S s;
        s.room = 0.0f;
        s.delayLevel = 0.0f;
        s.air = 0.0f;
        return s;
    }

    pbtest::Buffer run (const S& s, pbtest::Buffer in, double sr = 48000.0, int block = 256)
    {
        SpaceDsp dsp;
        dsp.prepare (sr, block, in.getNumChannels());
        for (int pos = 0; pos < in.getNumSamples(); pos += block)
        {
            const int n = juce::jmin (block, in.getNumSamples() - pos);
            juce::AudioBuffer<float> view (in.getArrayOfWritePointers(), in.getNumChannels(), pos, n);
            dsp.process (view, s);
        }
        return in;
    }

    float maxDiff (const pbtest::Buffer& b, int start = 0)
    {
        float m = 0.0f;
        for (int i = start; i < b.getNumSamples(); ++i)
            m = juce::jmax (m, std::abs (b.getSample (0, i) - b.getSample (1, i)));
        return m;
    }

    /** Verzögerung von L gegenüber R in Samples (> 0: links später), über Kreuzkorrelation. */
    int lagLeftBehindRight (const pbtest::Buffer& b, int start, int length, int maxLag = 80)
    {
        int best = 0;
        double bestC = -1.0e30;
        for (int lag = -maxLag; lag <= maxLag; ++lag)
        {
            double c = 0.0;
            for (int i = start; i < start + length; ++i)
                c += (double) b.getSample (1, i) * b.getSample (0, i + lag);
            if (c > bestC) { bestC = c; best = lag; }
        }
        return best;
    }

    pbtest::Buffer twoTone (double f1, double f2, double seconds, double sr)
    {
        auto a = pbtest::sine (f1, seconds, sr, 0.25f);
        auto b = pbtest::sine (f2, seconds, sr, 0.25f);
        for (int ch = 0; ch < 2; ++ch)
            a.addFrom (ch, 0, b, ch, 0, a.getNumSamples());
        return a;
    }

    /** Verhältnis hoch/tief in dB (Goertzel), Kanal ch, im eingeschwungenen Teil. */
    float tilt (const pbtest::Buffer& b, double lo, double hi, double sr, int ch = 0)
    {
        const int start = b.getNumSamples() / 2, len = b.getNumSamples() / 2;
        return pbtest::toDb (pbtest::magnitudeAt (b, hi, sr, ch, start, len))
             - pbtest::toDb (pbtest::magnitudeAt (b, lo, sr, ch, start, len));
    }

    float bandDb (const pbtest::Buffer& b, double hz, double sr, int ch)
    {
        const int start = b.getNumSamples() / 2, len = b.getNumSamples() / 2;
        return pbtest::toDb (pbtest::magnitudeAt (b, hz, sr, ch, start, len));
    }

    float energyDb (const pbtest::Buffer& b, int start, int length)
    {
        double e = 0.0;
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
            for (int i = start; i < juce::jmin (b.getNumSamples(), start + length); ++i)
                e += (double) b.getSample (ch, i) * b.getSample (ch, i);
        return 10.0f * (float) std::log10 (e + 1.0e-30);
    }

    /** Größter Sprung im Verhältnis zum größten Sprung, den ein Sinus dieser Frequenz und Spitze haben darf. */
    float clickRatio (const pbtest::Buffer& b, double hz, double sr)
    {
        float worst = 0.0f;
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
        {
            const float pk = juce::jmax (1.0e-6f, pbtest::peak (b, 0, -1, ch));
            const float allowed = pk * (float) (juce::MathConstants<double>::twoPi * hz / sr);
            worst = juce::jmax (worst, pbtest::maxStep (b, ch) / allowed);
        }
        return worst;
    }
}

int main()
{
    pbtest::Report r ("FH Reverb 3D");
    constexpr double sr = 48000.0;
    const auto monoNoise = [] (double seconds, double rate, float amp = 0.5f)
    {
        auto n = pbtest::noise (seconds, rate, amp, 2, 7);
        n.copyFrom (1, 0, n, 0, 0, n.getNumSamples());
        return n;
    };

    //--- Grundsätzliches ------------------------------------------------------------------
    {
        S s;
        s.room = 0.6f;
        s.delayLevel = 0.5f;
        auto x = run (s, pbtest::silence (1.0, sr));
        r.check (pbtest::peak (x) < 1.0e-6f, "Stille bleibt still (mit Raum und Delay)");
    }
    {
        auto x = run (dry(), pbtest::impulse (512, 0));
        auto t = run (dry(), pbtest::sine (300.0, 0.5, sr));
        const float lvl = bandDb (t, 300.0, sr, 0) - pbtest::toDb (0.5f);
        r.check (pbtest::indexOfPeak (x, 0) == 0 && pbtest::indexOfPeak (x, 1) == 0 && std::abs (lvl) < 0.05f,
                 "Latenz 0: vorn, 1 m, ohne Laufzeit kommt der Impuls sofort, Pegel " + juce::String (lvl, 2) + " dB");
    }

    {
        // Grundstellung (vorn, 1 m, Ohrhöhe) klanglich neutral: Frequenzgang flach
        float worst = 0.0f;
        for (double hz : { 100.0, 1000.0, 4000.0, 8000.0, 12000.0, 16000.0 })
        {
            auto x = run (dry(), pbtest::sine (hz, 0.3, sr, 0.5f));
            worst = juce::jmax (worst, std::abs (bandDb (x, hz, sr, 0) - pbtest::toDb (0.5f)));
        }
        r.check (worst < 0.3f, "Grundstellung neutral: 100 Hz bis 16 kHz flach (größte Abweichung " + juce::String (worst, 2) + " dB)");
        auto s = dry();
        s.elevation = 45.0f;
        auto up = run (s, pbtest::sine (11100.0, 0.3, sr, 0.5f));
        r.check (bandDb (up, 11100.0, sr, 0) - pbtest::toDb (0.5f) < -4.0f, "Höhe 45°: Ohrmuschel-Kerbe wandert nach oben (rund 11 kHz gedämpft)");
    }

    //--- Mitte: links und rechts gleich ------------------------------------------------------
    for (int mode : { 0, 1 })
    {
        auto s = dry();
        s.mode = mode;
        for (float el : { 0.0f, 40.0f })
        {
            s.elevation = el;
            auto x = run (s, monoNoise (0.5, sr));
            r.check (maxDiff (x) < 1.0e-6f, juce::String ("Mitte (") + (mode == 0 ? "Kopfhörer" : "Lautsprecher")
                                               + ", Höhe " + juce::String ((int) el) + "°): L = R, Abweichung "
                                               + juce::String (maxDiff (x), 8));
        }
    }
    {
        auto s = dry();
        s.azimuth = 180.0f;
        auto x = run (s, monoNoise (0.5, sr));
        r.check (maxDiff (x) < 1.0e-6f, "hinten: L = R");
    }
    {
        S s;            // mit Raum, frühen Reflexionen und Fahne
        s.room = 0.6f;
        auto x = run (s, monoNoise (3.0, sr));
        const int start = (int) sr;
        const float dl = pbtest::rmsDb (x, start, -1, 0), dr = pbtest::rmsDb (x, start, -1, 1);
        r.check (std::abs (dl - dr) < 0.5f, "Mitte mit Raum: L/R-Pegel gleich (" + juce::String (dl - dr, 2) + " dB)");
    }
    {
        auto s = dry();
        auto in = pbtest::noise (0.5, sr, 0.5f, 2, 3);          // echtes Stereo
        s.width = 0.0f;
        auto x = run (s, in);
        r.check (maxDiff (x, 64) < 1.0e-6f, "Width 0: Stereo-Spur wird zu einem Punkt (L = R)");
        s.width = 1.0f;
        auto w = run (s, in);
        r.check (maxDiff (w) > 0.1f, "Width 100 %: Seitenanteil bleibt erhalten");
    }

    //--- Seitlich: Laufzeit- und Pegelunterschied ------------------------------------------
    for (float az : { 90.0f, -90.0f, 45.0f })
    {
        auto s = dry();
        s.azimuth = az;
        auto x = run (s, monoNoise (1.0, sr));
        const int lag = lagLeftBehindRight (x, 4800, 24000);
        const float a = std::abs (az) * juce::MathConstants<float>::pi / 180.0f;
        const float expected = 0.0875f / 343.0f * (a + std::sin (a)) * (float) sr * (az > 0 ? 1.0f : -1.0f);
        const float ild = pbtest::rmsDb (x, 4800, -1, 1) - pbtest::rmsDb (x, 4800, -1, 0);
        r.check (std::abs ((float) lag - expected) <= 1.5f,
                 "Azimut " + juce::String ((int) az) + "°: Laufzeitunterschied " + juce::String (lag) + " Samples (erwartet "
                     + juce::String (expected, 1) + " = " + juce::String (expected / sr * 1000.0, 2) + " ms)");
        r.check ((az > 0 ? ild : -ild) > (std::abs (az) > 60 ? 4.0f : 2.0f),
                 "Azimut " + juce::String ((int) az) + "°: Pegelunterschied " + juce::String (ild, 1) + " dB (zugewandtes Ohr lauter)");
    }
    {
        auto s = dry();
        s.azimuth = 90.0f;
        auto hi = run (s, twoTone (300.0, 8000.0, 0.5, sr));
        r.check (bandDb (hi, 8000.0, sr, 1) - bandDb (hi, 8000.0, sr, 0) > 10.0f,
                 "Kopfschatten: 8 kHz am abgewandten Ohr mehr als 10 dB leiser ("
                     + juce::String (bandDb (hi, 8000.0, sr, 1) - bandDb (hi, 8000.0, sr, 0), 1) + " dB)");
    }
    {
        auto s = dry();
        s.mode = SpaceDsp::speakers;
        s.azimuth = 40.0f;
        auto x = run (s, monoNoise (1.0, sr));
        const int lag = lagLeftBehindRight (x, 4800, 24000);
        const float ild = pbtest::rmsDb (x, 4800, -1, 1) - pbtest::rmsDb (x, 4800, -1, 0);
        s.azimuth = 90.0f;
        auto hard = run (s, monoNoise (1.0, sr));
        r.check (lag == 0 && ild > 6.0f && pbtest::rms (hard, 4800, -1, 0) < 1.0e-4f,
                 "Lautsprecher: keine Laufzeit, nur Pegel (40°: " + juce::String (ild, 1) + " dB, 90°: ganz rechts)");
    }

    //--- Mono-Kompatibilität ----------------------------------------------------------------
    {
        float spreadSpk = 0.0f, spreadHp = 0.0f;
        for (int mode : { 1, 0 })
        {
            auto s = dry();
            s.mode = mode;
            s.azimuth = 60.0f;
            float lo = 1000.0f, hi = -1000.0f;
            for (double hz : { 150.0, 400.0, 700.0, 1100.0, 1800.0, 3000.0, 5000.0, 9000.0 })
            {
                auto x = run (s, pbtest::sine (hz, 0.3, sr, 0.5f));
                x.addFrom (0, 0, x, 1, 0, x.getNumSamples());      // Mono-Summe
                const float db = pbtest::toDb (pbtest::magnitudeAt (x, hz, sr, 0, x.getNumSamples() / 2, x.getNumSamples() / 2));
                lo = juce::jmin (lo, db);
                hi = juce::jmax (hi, db);
            }
            (mode == 1 ? spreadSpk : spreadHp) = hi - lo;
        }
        r.check (spreadSpk < 0.5f, "Lautsprecher-Modus mono-kompatibel: Mono-Summe bei 60° flach (Schwankung "
                                       + juce::String (spreadSpk, 2) + " dB)");
        std::printf ("         (zum Vergleich Kopfhörer-Modus: Mono-Summe schwankt %.1f dB)\n", spreadHp);
    }

    //--- Entfernung: Pegel, Höhen, Laufzeit, Raumanteil -------------------------------------
    {
        auto s = dry();
        auto near = run (s, pbtest::sine (300.0, 0.5, sr));
        s.distance = 4.0f;
        auto far = run (s, pbtest::sine (300.0, 0.5, sr));
        const float drop = bandDb (far, 300.0, sr, 0) - bandDb (near, 300.0, sr, 0);
        r.check (pbtest::near (drop, -12.04f, 0.2f), "Entfernung 1 m -> 4 m: Pegel " + juce::String (drop, 2) + " dB (1/r: -12,04)");
    }
    {
        auto s = dry();
        s.air = 1.0f;
        const float t1 = tilt (run (s, twoTone (300.0, 10000.0, 0.5, sr)), 300.0, 10000.0, sr);
        s.distance = 8.0f;
        const float t8 = tilt (run (s, twoTone (300.0, 10000.0, 0.5, sr)), 300.0, 10000.0, sr);
        r.check (t8 - t1 < -4.0f, "Entfernung 1 m -> 8 m senkt die Höhen: 10 kHz gegen 300 Hz " + juce::String (t8 - t1, 1) + " dB");
        s.air = 0.0f;
        const float t8dry = tilt (run (s, twoTone (300.0, 10000.0, 0.5, sr)), 300.0, 10000.0, sr);
        r.check (std::abs (t8dry - t1) < 0.2f, "Luft 0 %: Klangfarbe bleibt in jeder Entfernung");
    }
    {
        auto s = dry();
        s.travel = true;
        s.distance = 10.0f;
        auto x = run (s, pbtest::impulse (4000, 0));
        const float expected = 10.0f / 343.0f * (float) sr;
        r.check (std::abs (pbtest::indexOfPeak (x, 0) - expected) <= 1.0f,
                 "Laufzeit an, 10 m: Impuls nach " + juce::String (pbtest::indexOfPeak (x, 0)) + " Samples (erwartet "
                     + juce::String (expected, 1) + ")");
    }
    {
        // Verhältnis direkt zu Raum: Direktschall fällt mit 1/r, der Raum bleibt
        S s;
        s.room = 0.5f;
        s.air = 0.0f;
        const auto ratio = [&] (float d)
        {
            auto t = s;
            t.distance = d;
            auto x = run (t, pbtest::impulse ((int) sr * 2, 0));
            return energyDb (x, 0, 48) - energyDb (x, 480, (int) sr);
        };
        const float r1 = ratio (1.0f), r10 = ratio (10.0f);
        r.check (r1 - r10 > 10.0f, "Entfernung 1 m -> 10 m: direkt/Raum sinkt um " + juce::String (r1 - r10, 1) + " dB");
    }

    //--- Tilt, Delay, LFO, Ducking -------------------------------------------------------------
    {
        auto s = dry();
        s.mode = SpaceDsp::speakers;   // ohne Ohrmuschel-Kerbe, nur der Tilt
        s.tiltDb = 6.0f;
        auto x = run (s, twoTone (60.0, 12000.0, 0.5, sr));
        const float lo = bandDb (x, 60.0, sr, 0) - pbtest::toDb (0.25f), hi = bandDb (x, 12000.0, sr, 0) - pbtest::toDb (0.25f);
        r.check (lo < -2.5f && hi > 2.5f, "Tilt +6 dB: Tiefen " + juce::String (lo, 1) + " dB, Höhen +" + juce::String (hi, 1) + " dB");
    }
    {
        auto s = dry();
        s.delayLevel = 1.0f;
        s.delayMs = 100.0f;
        s.delayFeedback = 0.5f;
        auto x = run (s, pbtest::impulse ((int) sr / 2, 0));
        const int t = 4800;
        float e1L = pbtest::peak (x, t - 40, 120, 0), e1R = pbtest::peak (x, t - 40, 120, 1);
        float e2L = pbtest::peak (x, 2 * t - 40, 120, 0), e2R = pbtest::peak (x, 2 * t - 40, 120, 1);
        r.check (juce::jmax (e1L, e1R) > 0.2f && pbtest::peak (x, 200, t - 300) < 1.0e-4f,
                 "Delay 100 ms: erstes Echo nach 100 ms, vorher Ruhe");
        r.check (e1R > e1L * 1.5f && e2L > e2R * 1.5f, "Delay wechselt die Seite (Ping-Pong binaural)");
    }
    {
        // Einspeisung: Differenz mit/ohne Einspeisung = Hall aus den Echos; mit dem Hall der Quelle allein vergleichen
        S s = dry();
        s.room = 0.4f;
        s.delayLevel = 0.8f;
        s.delayFeedback = 0.6f;
        s.delayToRoom = 1.0f;
        auto withFeed = run (s, pbtest::impulse ((int) sr * 2, 0));
        s.delayToRoom = 0.0f;
        auto noFeed = run (s, pbtest::impulse ((int) sr * 2, 0));
        withFeed.addFrom (0, 0, noFeed, 0, 0, noFeed.getNumSamples(), -1.0f);
        withFeed.addFrom (1, 0, noFeed, 1, 0, noFeed.getNumSamples(), -1.0f);
        auto roomOnly = s;
        roomOnly.delayLevel = 0.0f;
        auto plain = run (roomOnly, pbtest::impulse ((int) sr * 2, 0));
        const float rel = energyDb (withFeed, (int) sr / 4, (int) sr) - energyDb (plain, (int) sr / 4, (int) sr);
        r.check (rel > -3.0f, "Delay speist den Hall (Hall aus den Echos " + juce::String (rel, 1) + " dB gegen den Hall der Quelle)");
    }
    {
        S s = dry();
        s.lfoTarget = SpaceDsp::lfoCircle;
        s.lfoHz = 1.0f;
        SpaceDsp dsp;
        dsp.prepare (sr, 480, 2);
        float minAz = 1000.0f, maxAz = -1000.0f;
        auto x = pbtest::sine (300.0, 2.0, sr, 0.5f);
        for (int pos = 0; pos < x.getNumSamples(); pos += 480)
        {
            juce::AudioBuffer<float> view (x.getArrayOfWritePointers(), 2, pos, 480);
            dsp.process (view, s);
            minAz = juce::jmin (minAz, dsp.getShownPosition().azimuth);
            maxAz = juce::jmax (maxAz, dsp.getShownPosition().azimuth);
        }
        r.check (minAz < -150.0f && maxAz > 150.0f, "LFO Kreisen: Quelle läuft einmal um den Kopf");
        r.check (clickRatio (x, 300.0, sr) < 1.6f, "Kreisen ohne Knackser (Sprung " + juce::String (clickRatio (x, 300.0, sr), 2) + " x Sinus)");
    }
    {
        // harte Sprünge während der Wiedergabe: Richtung, Entfernung, Modus - je einzeln
        const auto jumps = [&] (int what)
        {
            S s = dry();
            s.room = 0.3f;
            SpaceDsp dsp;
            dsp.prepare (sr, 256, 2);
            auto x = pbtest::sine (300.0, 2.0, sr, 0.5f);
            const float azs[] = { 0.0f, 170.0f, -120.0f, 90.0f, -90.0f, 30.0f, 180.0f, 0.0f };
            for (int pos = 0, k = 0; pos < x.getNumSamples(); pos += 256, ++k)
            {
                if (what == 0) s.azimuth = azs[(k / 24) % 8];
                if (what == 1) s.distance = (k / 24) % 2 ? 6.0f : 0.7f;
                if (what == 2) { s.mode = (k / 40) % 2; s.azimuth = 40.0f; }
                juce::AudioBuffer<float> view (x.getArrayOfWritePointers(), 2, pos, juce::jmin (256, x.getNumSamples() - pos));
                dsp.process (view, s);
            }
            return pbtest::allFinite (x) ? clickRatio (x, 300.0, sr) : 1.0e9f;
        };
        const char* names[] = { "Richtung", "Entfernung", "Moduswechsel" };
        for (int w = 0; w < 3; ++w)
        {
            const float c = jumps (w);
            r.check (c < 2.0f, juce::String ("Sprünge: ") + names[w] + " ohne Knackser (" + juce::String (c, 2) + " x Sinus)");
        }
    }
    {
        S s;
        s.room = 0.8f;
        s.distance = 8.0f;
        auto loud = monoNoise (2.0, sr, 0.5f);
        auto a = run (s, loud);
        s.duck = 1.0f;
        auto b = run (s, loud);
        const float diff = pbtest::rmsDb (b, (int) sr) - pbtest::rmsDb (a, (int) sr);
        r.check (diff < -3.0f, "Ducking: Raumanteil weicht dem Eingang aus (" + juce::String (diff, 1) + " dB)");
    }
    {
        // Hall klingt aus
        S s;
        s.room = 1.0f;
        s.size = 1.0f;
        s.delayLevel = 0.5f;
        auto x = pbtest::silence (SpaceDsp::tailSeconds (s) + 1.0, sr);
        auto burst = monoNoise (0.3, sr);
        for (int ch = 0; ch < 2; ++ch)
            x.copyFrom (ch, 0, burst, ch, 0, burst.getNumSamples());
        x = run (s, x);
        const int tailStart = (int) (SpaceDsp::tailSeconds (s) * sr);
        r.check (pbtest::peakDb (x, tailStart) < -60.0f, "Ausklingzeit stimmt: nach " + juce::String (SpaceDsp::tailSeconds (s), 1)
                                                             + " s unter -60 dB (" + juce::String (pbtest::peakDb (x, tailStart), 1) + " dB)");
    }

    //--- keine NaN / Inf ---------------------------------------------------------------------
    for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        S s;
        s.room = 1.0f;
        s.size = 1.0f;
        s.damping = 0.0f;
        s.delayLevel = 1.0f;
        s.delayFeedback = 0.95f;
        s.delayToRoom = 1.0f;
        s.distance = 0.5f;
        s.elevation = 90.0f;
        s.travel = true;
        s.tiltDb = 6.0f;
        s.lfoTarget = SpaceDsp::lfoDistance;
        s.lfoDepth = 1.0f;
        s.lfoHz = 8.0f;
        auto x = run (s, pbtest::noise (3.0, rate, 1.0f), rate);
        r.check (pbtest::allFinite (x) && pbtest::peak (x) < 40.0f,
                 "Extremwerte bei " + juce::String (rate / 1000.0, 1) + " kHz: keine NaN, Spitze " + juce::String (pbtest::peakDb (x), 1) + " dB");
    }
    {
        S s;
        s.room = 0.5f;
        s.delayLevel = 0.5f;
        s.azimuth = 70.0f;
        auto x = run (s, pbtest::noise (1.0, sr, 0.5f, 1), sr);
        r.check (pbtest::allFinite (x) && pbtest::peak (x) > 0.01f, "Mono-Bus: läuft, keine NaN");
    }
    {
        S s;
        s.lfoTarget = SpaceDsp::lfoCircle;
        s.lfoBeats = 4.0;
        s.ppq = 2.0;
        s.bpm = 128.0;
        auto x = run (s, pbtest::noise (1.0, sr), sr, 17);
        r.check (pbtest::allFinite (x), "LFO im Takt, krumme Blockgröße: keine NaN");
    }

    return r.finish();
}
