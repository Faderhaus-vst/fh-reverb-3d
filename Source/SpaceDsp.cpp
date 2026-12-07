#include "SpaceDsp.h"

namespace
{
    constexpr float pi = 3.14159265f;
    constexpr float twoPi = 6.28318531f;
    constexpr float degToRad = pi / 180.0f;
    constexpr float headRadius = 0.0875f;     // Meter
    constexpr float frontShadow = 0.7564f;    // Kopfschatten-Kennwert bei Schall von vorn (darauf normiert)
    constexpr float echoSpread = 70.0f;       // Grad: die beiden Echo-Punkte links und rechts der Quelle

    // Leitungen der Hallfahne in ms bei mittlerer Raumgröße (teilerfremd verteilt)
    constexpr float lineMs[8] = { 29.7f, 37.1f, 41.1f, 43.7f, 53.3f, 59.9f, 67.7f, 73.1f };
    constexpr float lateSignL[8] = { 1, -1, 1, -1, 1, -1, 1, -1 };
    constexpr float lateSignR[8] = { 1, 1, -1, -1, 1, 1, -1, -1 };

    float dbToGain (float db) { return std::pow (10.0f, db / 20.0f); }
    float clampf (float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
    float onePole (float hz, float fs) { return 1.0f - std::exp (-twoPi * hz / fs); }

    float smoothstep (float e0, float e1, float x)
    {
        const float t = clampf ((x - e0) / (e1 - e0), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    /** Hadamard-Matrix 8x8, normiert (verlustfrei). */
    void hadamard8 (float* x)
    {
        for (int len = 1; len < 8; len <<= 1)
            for (int i = 0; i < 8; i += len << 1)
                for (int j = i; j < i + len; ++j)
                {
                    const float a = x[j], b = x[j + len];
                    x[j] = a + b;
                    x[j + len] = a - b;
                }
        for (int i = 0; i < 8; ++i)
            x[i] *= 0.35355339f;
    }

    int nextPow2 (int n)
    {
        int p = 1;
        while (p < n)
            p <<= 1;
        return p;
    }
}

//==============================================================================
void SpaceDsp::Biquad::setPeak (float hz, float q, float gainDb, float sr)
{
    const float A = std::pow (10.0f, gainDb / 40.0f);
    const float w = twoPi * hz / sr, alpha = std::sin (w) / (2.0f * q), c = std::cos (w);
    const float a0 = 1.0f + alpha / A;
    b0 = (1.0f + alpha * A) / a0;
    b1 = -2.0f * c / a0;
    b2 = (1.0f - alpha * A) / a0;
    a1 = b1;
    a2 = (1.0f - alpha / A) / a0;
}

void SpaceDsp::Biquad::setHighShelf (float hz, float gainDb, float sr)
{
    const float A = std::pow (10.0f, gainDb / 40.0f);
    const float w = twoPi * hz / sr, c = std::cos (w);
    const float beta = 2.0f * std::sqrt (A) * std::sin (w) * 0.70710678f;
    const float a0 = (A + 1.0f) - (A - 1.0f) * c + beta;
    b0 = A * ((A + 1.0f) + (A - 1.0f) * c + beta) / a0;
    b1 = -2.0f * A * ((A - 1.0f) + (A + 1.0f) * c) / a0;
    b2 = A * ((A + 1.0f) + (A - 1.0f) * c - beta) / a0;
    a1 = 2.0f * ((A - 1.0f) - (A + 1.0f) * c) / a0;
    a2 = ((A + 1.0f) - (A - 1.0f) * c - beta) / a0;
}

//==============================================================================
void SpaceDsp::roomDimensions (float size, float& w, float& d, float& h)
{
    size = clampf (size, 0.0f, 1.0f);
    w = 3.0f + 17.0f * size;
    d = 4.0f + 21.0f * size;
    h = 2.6f + 5.4f * size;
}

float SpaceDsp::reverbTime (float size, float damping)
{
    size = clampf (size, 0.0f, 1.0f);
    return (0.3f + 3.4f * std::pow (size, 1.5f)) * (1.15f - 0.3f * clampf (damping, 0.0f, 1.0f));
}

float SpaceDsp::airLossDb (float distance, float air)
{
    // 3 dB Hochtonverlust je Verdopplung der Entfernung ab 1 m (bewusst hörbarer als echte Luft)
    return clampf (air, 0.0f, 1.0f) * juce::jmin (20.0f, 3.0f * std::log2 (juce::jmax (1.0f, distance)));
}

double SpaceDsp::tailSeconds (const Settings& s)
{
    double t = 0.0;
    if (s.room > 0.0f)
        t = reverbTime (s.size, s.damping) * 1.3 + 0.3;
    if (s.delayLevel > 0.0f)
    {
        const double fb = juce::jlimit (0.01, 0.95, (double) s.delayFeedback);
        t = juce::jmax (t, s.delayMs * 0.001 * (1.0 + std::log (0.001) / std::log (fb)));
    }
    if (s.travel)
        t += s.distance / speedOfSound;
    return juce::jmin (t, 30.0);
}

//==============================================================================
void SpaceDsp::prepare (double sr, int, int numChannels)
{
    sampleRate = sr;
    fs = (float) sr;
    channels = juce::jlimit (1, 2, numChannels);

    // Quelle: Laufzeit bis 50 m (146 ms), Spiegelquellen 2. Ordnung bis etwa 200 ms, Pre-Delay
    ringSize = nextPow2 ((int) (sr * 0.5) + 16);
    ringMask = ringSize - 1;
    maxRingDelay = (float) (ringSize - 8);
    for (auto& r : rings)
        r.assign ((size_t) ringSize, 0.0f);

    lineSize = nextPow2 ((int) (sr * 0.16) + 8);
    lineMask = lineSize - 1;
    lineData.assign ((size_t) (lineSize * numLines), 0.0f);

    echoSize = nextPow2 ((int) (sr * (maxDelayMs * 0.001 + 0.01)) + 8);
    echoMask = echoSize - 1;
    for (auto& e : echo)
        e.assign ((size_t) echoSize, 0.0f);

    tiltCoef = onePole (800.0f, fs);
    shadowCoef = onePole (1248.0f, fs);      // Kopfschatten: Pol bei 2c/a
    airCoef = onePole (3000.0f, fs);
    echoLpCoef = onePole (6000.0f, fs);
    echoHpCoef = onePole (120.0f, fs);
    lateHpCoef = onePole (60.0f, fs);
    envAttack = onePole (1.0f / (twoPi * 0.005f), fs);
    envRelease = onePole (1.0f / (twoPi * 0.3f), fs);

    reset();
}

void SpaceDsp::reset()
{
    clearState();
    first = true;
    lfoPhase = 0.0;
}

void SpaceDsp::clearState()
{
    for (auto& r : rings)
        std::fill (r.begin(), r.end(), 0.0f);
    std::fill (lineData.begin(), lineData.end(), 0.0f);
    for (auto& e : echo)
        std::fill (e.begin(), e.end(), 0.0f);
    writePos = linePos = echoPos = 0;

    tiltLp[0] = tiltLp[1] = airLp[0] = airLp[1] = 0.0f;
    for (auto& e : ears)
    {
        e.lp = 0.0f;
        e.notch.clear();
        e.shelf.clear();
    }
    earlyLp[0] = earlyLp[1] = 0.0f;
    for (auto& l : lineLp) l = 0.0f;
    lateHp[0] = lateHp[1] = 0.0f;
    for (int i = 0; i < 2; ++i)
    {
        echoLp[i] = echoHp[i] = 0.0f;
        for (int e = 0; e < 2; ++e)
            echoShadowLp[i][e] = 0.0f;
    }
    envelope = 0.0f;
}

//==============================================================================
float SpaceDsp::readRing (const float* ring, int mask, int pos, float d) const noexcept
{
    // d < 1: linear zwischen dem neuesten und dem vorigen Sample (keine Zukunft nötig, Latenz 0)
    const int i = (int) d;
    const float f = d - (float) i;
    const float y0 = ring[(pos - i) & mask];
    const float y1 = ring[(pos - i - 1) & mask];
    if (i < 1)
        return y0 + f * (y1 - y0);

    // sonst kubisch (Hermite): Höhen bleiben auch bei gebrochener Laufzeit erhalten
    const float ym1 = ring[(pos - i + 1) & mask];
    const float y2 = ring[(pos - i - 2) & mask];
    const float c1 = 0.5f * (y1 - ym1);
    const float c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
    const float c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
    return ((c3 * f + c2) * f + c1) * f + y0;
}

float SpaceDsp::readLinear (const float* ring, int mask, int pos, float d) const noexcept
{
    const int i = (int) d;
    const float f = d - (float) i;
    const float y0 = ring[(pos - i) & mask];
    return y0 + f * (ring[(pos - i - 1) & mask] - y0);
}

//==============================================================================
/** Ohr-Werte für eine Richtung. Kopfhörer: Laufzeit nach Woodworth, Kopfschatten nach Brown/Duda,
    Ohrmuschel-Kerbe (Höhe) und Höhen-Kuhschwanz (hinten/oben/unten) - wie PB Reverb 3D.
    Lautsprecher: Panorama mit gleicher Leistung, keine Laufzeit (mono-kompatibel). */
void SpaceDsp::computeEars (float az, float el, int m, EarTarget out[2]) const
{
    const float uf = std::cos (az) * std::cos (el);
    float ur = std::sin (az) * std::cos (el);
    if (std::abs (ur) < 1.0e-5f) ur = 0.0f;     // genau vorn/hinten: beide Ohren gleich (Rundung von sin)
    const float uz = std::sin (el);
    const float rear = juce::jmax (0.0f, -uf), above = juce::jmax (0.0f, uz), below = juce::jmax (0.0f, -uz);

    if (m == speakers)
    {
        const float angle = (clampf (ur, -1.0f, 1.0f) + 1.0f) * 0.25f * pi;
        out[0] = {};
        out[1] = {};
        out[0].gain = std::cos (angle) * 1.41421356f;
        out[1].gain = std::sin (angle) * 1.41421356f;
        for (int ch = 0; ch < 2; ++ch)
        {
            out[ch].notchDb = 0.0f;
            out[ch].shelfDb = -4.0f * rear + 1.5f * above - 2.0f * below;
        }
        return;
    }

    const float lateral = std::asin (clampf (ur, -1.0f, 1.0f));
    const float itd = headRadius / speedOfSound * (std::abs (lateral) + std::sin (std::abs (lateral))) * fs;
    const float horizontal = std::hypot (uf, ur);
    const float frontness = horizontal > 1.0e-3f ? juce::jmax (0.0f, uf / horizontal) : 1.0f;
    const float overhead = smoothstep (0.87f, 1.5f, el);

    for (int ch = 0; ch < 2; ++ch)
    {
        const float side = ch == 0 ? -1.0f : 1.0f;
        const float toEar = side * lateral;             // > 0: Schall kommt von der Seite dieses Ohrs
        auto& e = out[ch];
        e.delay = toEar >= 0.0f ? 0.0f : itd;
        e.gain = 1.0f;
        const float incidence = std::acos (clampf (side * ur, -1.0f, 1.0f));
        e.shadow = juce::jmin (2.0f, (1.05f + 0.95f * std::cos (1.2f * incidence)) / frontShadow);
        e.notchHz = 8000.0f * std::exp (0.6585f * el / (0.5f * pi));
        // Auf "vorn" entzerrt (wie ein Panner fürs Mischen): vorn auf Ohrhöhe keine Kerbe, sie kommt mit der Höhe
        // (wandert 6 -> 12 kHz) und nach hinten dazu - so bleibt die Grundstellung klanglich neutral
        const float lift = juce::jmax (smoothstep (0.0f, 0.6f, std::abs (el)), 0.6f * rear);
        e.notchDb = -11.0f * lift * (0.35f + 0.65f * frontness) * (1.0f - 0.8f * overhead);
        e.shelfDb = -6.0f * rear + 2.5f * above - 3.5f * below;
    }
}

//==============================================================================
void SpaceDsp::updateControl (const Settings& s, int blockLength)
{
    const float inv = 1.0f / (float) blockLength;
    const bool snap = first;
    const float kPos = snap ? 1.0f : onePole (1.0f / (twoPi * 0.025f), fs / (float) blockLength);
    const float kPar = snap ? 1.0f : onePole (1.0f / (twoPi * 0.02f), fs / (float) blockLength);
    const float kSlow = snap ? 1.0f : onePole (1.0f / (twoPi * 0.12f), fs / (float) blockLength);

    //--- LFO ---------------------------------------------------------------------------
    double phase = lfoPhase;
    if (s.lfoBeats > 0.0 && s.ppq >= 0.0)
    {
        phase = std::fmod (s.ppq / s.lfoBeats, 1.0);
        if (phase < 0.0) phase += 1.0;
    }
    const double rate = s.lfoBeats > 0.0 ? s.bpm / 60.0 / s.lfoBeats : (double) s.lfoHz;
    lfoPhase = std::fmod (phase + rate * blockLength / sampleRate, 1.0);
    const float sine = std::sin (twoPi * (float) phase);
    lfoDepth.step (clampf (s.lfoDepth, 0.0f, 1.0f), kPar);
    const float depth = lfoDepth.value;

    float az = s.azimuth, el = s.elevation, dist = s.distance, roomLfo = 1.0f;
    switch (s.lfoTarget)
    {
        case lfoCircle:   az += 360.0f * (float) phase; break;
        case lfoSway:     az += 90.0f * depth * sine; break;
        case lfoDistance: dist *= std::pow (4.0f, depth * sine); break;
        case lfoHeight:   el += 45.0f * depth * sine; break;
        case lfoRoom:     roomLfo = 1.0f - depth * 0.5f * (1.0f - std::cos (twoPi * (float) phase)); break;
        default: break;
    }
    el = clampf (el, minElevation, maxElevation);
    dist = clampf (dist, minDistance, maxDistance);

    //--- Position glätten: Richtung als Einheitsvektor, Entfernung logarithmisch ----------
    const float azr = az * degToRad, elr = el * degToRad;
    const float tx = std::sin (azr) * std::cos (elr), ty = std::cos (azr) * std::cos (elr), tz = std::sin (elr);
    logDist.step (std::log (dist), kPos);

    // Richtung auf der Kugel drehen (Slerp), nicht linear gleiten: sonst läuft ein Sprung nach hinten durch den
    // Kopf und die Richtung kippt in wenigen Samples. Höchstens 4000 °/s (Kreisen mit 10 Hz geht noch mit).
    if (snap)
    {
        dirX.value = tx; dirY.value = ty; dirZ.value = tz;
    }
    else
    {
        float cx = dirX.value, cy = dirY.value, cz = dirZ.value;
        const float dot = clampf (cx * tx + cy * ty + cz * tz, -1.0f, 1.0f);
        const float angle = std::acos (dot);
        const float maxStep = 4000.0f * degToRad * (float) blockLength / fs;
        const float step = juce::jmin (angle * kPos, maxStep);
        if (angle > 1.0e-6f)
        {
            if (angle > pi - 1.0e-3f)
            {
                // genau gegenüber: um die senkrechte Achse drehen (rechts herum)
                const float c = std::cos (step), sn = std::sin (step);
                const float nx = cx * c + cy * sn, ny = -cx * sn + cy * c;
                cx = nx; cy = ny;
            }
            else
            {
                const float t = step / angle, sinA = std::sin (angle);
                const float a = std::sin ((1.0f - t) * angle) / sinA, b = std::sin (t * angle) / sinA;
                cx = a * cx + b * tx; cy = a * cy + b * ty; cz = a * cz + b * tz;
            }
            const float n = 1.0f / juce::jmax (1.0e-6f, std::sqrt (cx * cx + cy * cy + cz * cz));
            dirX.value = cx * n; dirY.value = cy * n; dirZ.value = cz * n;
        }
    }
    const float ux = dirX.value, uy = dirY.value, uz = dirZ.value;
    const float curEl = std::asin (clampf (uz, -1.0f, 1.0f));
    const float curAz = std::atan2 (ux, uy);
    const float d = std::exp (logDist.value);

    shownAz.store (curAz / degToRad, std::memory_order_relaxed);
    shownEl.store (curEl / degToRad, std::memory_order_relaxed);
    shownDist.store (d, std::memory_order_relaxed);

    //--- übrige Einstellungen ----------------------------------------------------------
    width.step (clampf (s.width, 0.0f, 1.0f), kPar);
    tilt.step (clampf (s.tiltDb, -12.0f, 12.0f), kPar);
    room.step (clampf (s.room, 0.0f, 1.0f), kPar);
    size.step (clampf (s.size, 0.0f, 1.0f), kSlow);
    damping.step (clampf (s.damping, 0.0f, 1.0f), kPar);
    duck.step (clampf (s.duck, 0.0f, 1.0f), kPar);
    air.step (clampf (s.air, 0.0f, 1.0f), kPar);
    travelOn.step (s.travel ? 1.0f : 0.0f, kSlow);
    delayFb.step (clampf (s.delayFeedback, 0.0f, 0.95f), kPar);
    delayLevel.step (clampf (s.delayLevel, 0.0f, 1.0f), kPar);
    delayToRoom.step (clampf (s.delayToRoom, 0.0f, 1.0f), kPar);
    delayTime.step (clampf (s.delayMs, 1.0f, maxDelayMs), snap ? 1.0f : onePole (1.0f / (twoPi * 0.06f), fs / (float) blockLength));
    mix.step (clampf (s.mix, 0.0f, 1.0f), kPar);
    outLevel.step (dbToGain (clampf (s.outputDb, -60.0f, 24.0f)), kPar);

    //--- Moduswechsel: Raumanteil und Direktschall kurz aus- und einblenden ---------------
    const int wanted = s.mode == speakers ? speakers : headphones;
    bool snapEars = snap;
    if (snap)
    {
        mode = wanted;
        wetFadeValue = 1.0f;
    }
    else if (wanted != mode)
    {
        if (wetFadeValue > 0.0f)
        {
            wetFadeValue = juce::jmax (0.0f, wetFadeValue - 0.25f);
        }
        else
        {   // erst umschalten, wenn der vorige Block schon ganz ausgeblendet endete
            mode = wanted;
            snapEars = true;
            for (auto& e : ears) { e.lp = 0.0f; e.notch.clear(); e.shelf.clear(); }
            for (int i = 0; i < 2; ++i) for (int e = 0; e < 2; ++e) echoShadowLp[i][e] = 0.0f;
        }
    }
    else
    {
        wetFadeValue = juce::jmin (1.0f, wetFadeValue + 0.25f);
    }
    wetFade.to (wetFadeValue, inv, snap);
    mixRamp.to (mix.value, inv, snap);
    outRamp.to (outLevel.value, inv, snap);

    //--- Direktschall ------------------------------------------------------------------
    const float distGain = 1.0f / juce::jmax (minDistance, d);
    const float base = travelOn.value * d / speedOfSound * fs;
    distGainRamp.to (distGain, inv, snap);
    EarTarget target[2];
    computeEars (curAz, curEl, mode, target);
    for (int ch = 0; ch < 2; ++ch)
    {
        auto& e = ears[ch];
        e.delay.to (juce::jmin (maxRingDelay - 4.0f, base + target[ch].delay), inv, snapEars);
        e.gain.to (distGain * target[ch].gain, inv, snapEars);
        e.shadow.to (mode == headphones ? target[ch].shadow : 1.0f, inv, snapEars);
        e.filtered = mode == headphones || std::abs (target[ch].shelfDb) > 0.01f;
        e.notch.setPeak (juce::jmin (target[ch].notchHz, 0.42f * fs), 4.5f, target[ch].notchDb, fs);
        e.shelf.setHighShelf (juce::jmin (5000.0f, 0.3f * fs), target[ch].shelfDb, fs);
    }

    // Seitenanteil einer Stereo-Spur: bleibt Stereo (mono-kompatibel), wird mit der Quelle leiser und dunkler
    const float lateral = std::abs (ux);
    sideGain.to (distGain * width.value * (1.0f - 0.5f * lateral), inv, snap);
    sideDelay.to (juce::jmin (maxRingDelay - 4.0f, base), inv, snap);

    airGain.to (dbToGain (-airLossDb (d, air.value)), inv, snap);
    tiltLow.to (dbToGain (-0.5f * tilt.value), inv, snap);
    tiltHigh.to (dbToGain (0.5f * tilt.value), inv, snap);

    //--- Ducking und Raumanteil --------------------------------------------------------
    const float duckGain = 1.0f / (1.0f + duck.value * 12.0f * envelope);
    roomGain.to (room.value * roomLfo * duckGain, inv, snap);
    echoLevel.to (delayLevel.value * duckGain, inv, snap);

    //--- frühe Reflexionen: Spiegelquellen im Schuhkarton (Hörer in der Mitte, Ohren 1,5 m hoch) ----
    float rw, rd, rh;
    roomDimensions (size.value, rw, rd, rh);
    const float floorZ = -1.5f, ceilZ = rh - 1.5f;
    const float sx = clampf (ux * d, -0.5f * rw + 0.3f, 0.5f * rw - 0.3f);
    const float sy = clampf (uy * d, -0.5f * rd + 0.3f, 0.5f * rd - 0.3f);
    const float sz = clampf (uz * d, floorZ + 0.3f, ceilZ - 0.3f);
    const float directInRoom = std::sqrt (sx * sx + sy * sy + sz * sz);
    const float reflect = 0.86f - 0.36f * damping.value;
    const float zm = 0.5f * (floorZ + ceilZ);

    int n = 0;
    for (int nx = -2; nx <= 2; ++nx)
        for (int ny = -2; ny <= 2; ++ny)
            for (int nz = -2; nz <= 2; ++nz)
            {
                const int order = std::abs (nx) + std::abs (ny) + std::abs (nz);
                if (order < 1 || order > 2 || n >= maxImages)
                    continue;
                const float ix = (float) nx * rw + ((nx & 1) ? -sx : sx);
                const float iy = (float) ny * rd + ((ny & 1) ? -sy : sy);
                const float iz = zm + (float) nz * rh + ((nz & 1) ? -(sz - zm) : (sz - zm));
                const float r = juce::jmax (0.3f, std::sqrt (ix * ix + iy * iy + iz * iz));
                const float g = std::pow (reflect, (float) order) / juce::jmax (minDistance, r);
                const float dl = base + juce::jmax (0.0f, r - directInRoom) / speedOfSound * fs;
                const float lat = ix / r;

                float gl, gr, dlL = 0.0f, dlR = 0.0f;
                if (mode == speakers)
                {
                    const float angle = (clampf (lat, -1.0f, 1.0f) + 1.0f) * 0.25f * pi;
                    gl = std::cos (angle) * 1.41421356f;
                    gr = std::sin (angle) * 1.41421356f;
                }
                else
                {
                    const float a = std::asin (clampf (lat, -1.0f, 1.0f));
                    const float itd = headRadius / speedOfSound * (std::abs (a) + std::sin (std::abs (a))) * fs;
                    const float far = 1.0f - 0.45f * std::abs (lat);
                    gl = lat > 0.0f ? far : 1.0f;
                    gr = lat < 0.0f ? far : 1.0f;
                    dlL = lat > 0.0f ? itd : 0.0f;
                    dlR = lat < 0.0f ? itd : 0.0f;
                }
                auto& t = taps[n++];
                t.delay[0].to (juce::jmin (maxRingDelay - 2.0f, dl + dlL), inv, snapEars);
                t.delay[1].to (juce::jmin (maxRingDelay - 2.0f, dl + dlR), inv, snapEars);
                t.gain[0].to (g * gl, inv, snapEars);
                t.gain[1].to (g * gr, inv, snapEars);
            }
    numImages = n;
    earlyLpCoef = onePole (16000.0f - 12500.0f * damping.value, fs);

    //--- späte Hallfahne ----------------------------------------------------------------
    const float rt = reverbTime (size.value, damping.value);
    const float scale = 0.45f + 1.5f * size.value;
    float gsum = 0.0f;
    for (int i = 0; i < numLines; ++i)
    {
        const float lineTarget = juce::jmin ((float) lineSize - 4.0f, lineMs[i] * scale * 0.001f * fs);
        lineDelay[i] = snap ? lineTarget : lineDelay[i] + kSlow * (lineTarget - lineDelay[i]);
        lineFeedback[i] = std::pow (10.0f, -3.0f * lineDelay[i] / fs / rt);
        gsum += lineFeedback[i] * lineFeedback[i];
    }
    lineDamp = onePole (juce::jmax (1500.0f, 14000.0f - 11000.0f * damping.value), fs);
    const float gavg = gsum / (float) numLines;
    lateIn.to (0.9f * std::pow (juce::jmax (0.02f, 1.0f - gavg), 0.25f), inv, snap);
    const float pre = (0.008f + 0.035f * size.value) * fs + base;
    preDelay.to (juce::jmin (maxRingDelay - 4.0f, pre), inv, snap);

    //--- binaurales Delay: Ping-Pong zwischen zwei Punkten links und rechts der Quelle ----
    echoTime.to (delayTime.value * 0.001f * fs, inv, snap);
    echoFb.to (delayFb.value, inv, snap);
    echoRoom.to (delayToRoom.value, inv, snap);
    for (int p = 0; p < 2; ++p)
    {
        EarTarget et[2];
        computeEars (curAz + (p == 0 ? 1.0f : -1.0f) * echoSpread * degToRad, 0.0f, mode, et);
        for (int ch = 0; ch < 2; ++ch)
        {
            echoEarDelay[p][ch].to (et[ch].delay, inv, snapEars);
            echoEarGain[p][ch].to (et[ch].gain, inv, snapEars);
            echoEarShadow[p][ch].to (mode == headphones ? et[ch].shadow : 1.0f, inv, snapEars);
        }
    }

    first = false;
}

//==============================================================================
void SpaceDsp::process (juce::AudioBuffer<float>& buffer, const Settings& settings)
{
    const int numSamples = buffer.getNumSamples();
    const int numCh = juce::jmin (buffer.getNumChannels(), channels);
    if (numSamples <= 0 || numCh <= 0 || ringSize == 0)
        return;

    float* outL = buffer.getWritePointer (0);
    float* outR = numCh > 1 ? buffer.getWritePointer (1) : nullptr;

    float* mid = rings[0].data();
    float* side = rings[1].data();
    float* roomRing = rings[2].data();
    float* echoA = echo[0].data();
    float* echoB = echo[1].data();

    Settings s = settings;
    double ppq = s.ppq;
    int pos = 0;
    while (pos < numSamples)
    {
        const int count = juce::jmin (controlInterval, numSamples - pos);
        s.ppq = ppq;
        updateControl (s, count);
        if (ppq >= 0.0)
            ppq += count / sampleRate * s.bpm / 60.0;

        for (int i = pos; i < pos + count; ++i)
        {
            const float inL = outL[i];
            const float inR = outR != nullptr ? outR[i] : inL;

            // Eingang: Mitte/Seite, Tilt (einpolige Weiche bei 800 Hz)
            float m = 0.5f * (inL + inR), sd = 0.5f * (inL - inR);
            const float tl = tiltLow.next(), th = tiltHigh.next();
            tiltLp[0] += tiltCoef * (m - tiltLp[0]);
            tiltLp[1] += tiltCoef * (sd - tiltLp[1]);
            m = tl * tiltLp[0] + th * (m - tiltLp[0]);
            sd = tl * tiltLp[1] + th * (sd - tiltLp[1]);

            const float level = std::abs (m) + std::abs (sd);
            envelope += (level > envelope ? envAttack : envRelease) * (level - envelope);

            // Luftdämpfung: Höhen-Shelf über 3 kHz
            writePos = (writePos + 1) & ringMask;
            roomRing[writePos] = m;
            const float ag = airGain.next();
            airLp[0] += airCoef * (m - airLp[0]);
            airLp[1] += airCoef * (sd - airLp[1]);
            mid[writePos] = airLp[0] + ag * (m - airLp[0]);
            side[writePos] = airLp[1] + ag * (sd - airLp[1]);

            // Direktschall je Ohr
            float y[2];
            for (int ch = 0; ch < 2; ++ch)
            {
                auto& e = ears[ch];
                float x = readRing (mid, ringMask, writePos, e.delay.next());
                const float sh = e.shadow.next();
                e.lp += shadowCoef * (x - e.lp);
                x = e.lp + sh * (x - e.lp);
                if (e.filtered)
                    x = e.shelf.tick (e.notch.tick (x));
                y[ch] = x * e.gain.next();
            }
            const float sOut = readRing (side, ringMask, writePos, sideDelay.next()) * sideGain.next();
            float wetL = y[0] + sOut, wetR = y[1] - sOut;

            // frühe Reflexionen
            float eL = 0.0f, eR = 0.0f;
            for (int t = 0; t < numImages; ++t)
            {
                auto& tap = taps[t];
                eL += readLinear (roomRing, ringMask, writePos, tap.delay[0].next()) * tap.gain[0].next();
                eR += readLinear (roomRing, ringMask, writePos, tap.delay[1].next()) * tap.gain[1].next();
            }
            earlyLp[0] += earlyLpCoef * (eL - earlyLp[0]);
            earlyLp[1] += earlyLpCoef * (eR - earlyLp[1]);

            // binaurales Delay
            const float T = echoTime.next();
            const float fb = echoFb.next();
            float echoOut[2] = { 0.0f, 0.0f };
            float raw[2];
            for (int p = 0; p < 2; ++p)
            {
                const float* line = p == 0 ? echoA : echoB;
                raw[p] = readLinear (line, echoMask, echoPos, T);
                for (int ch = 0; ch < 2; ++ch)
                {
                    float x = readLinear (line, echoMask, echoPos, T + echoEarDelay[p][ch].next());
                    const float sh = echoEarShadow[p][ch].next();
                    echoShadowLp[p][ch] += shadowCoef * (x - echoShadowLp[p][ch]);
                    x = echoShadowLp[p][ch] + sh * (x - echoShadowLp[p][ch]);
                    echoOut[ch] += x * echoEarGain[p][ch].next();
                }
                // Rückkopplung gefiltert: Höhen und Tiefen nehmen mit jedem Echo ab
                echoLp[p] += echoLpCoef * (raw[p] - echoLp[p]);
                echoHp[p] += echoHpCoef * (echoLp[p] - echoHp[p]);
                raw[p] = echoLp[p] - echoHp[p];
            }
            const float echoIn = mid[writePos] * distGainRamp.next();   // Quelle mit Entfernungspegel
            echoPos = (echoPos + 1) & echoMask;
            echoA[echoPos] = echoIn + fb * raw[1];
            echoB[echoPos] = fb * raw[0];
            const float el = echoLevel.next();

            // späte Hallfahne (FDN, 8 Leitungen, Hadamard)
            const float toRoom = echoRoom.next() * el;
            const float lateInput = (readRing (roomRing, ringMask, writePos, preDelay.next())
                                     + toRoom * (echoOut[0] + echoOut[1])) * lateIn.next();
            float lines[numLines];
            float lateL = 0.0f, lateR = 0.0f;
            for (int k = 0; k < numLines; ++k)
            {
                const float v = readLinear (lineData.data() + k * lineSize, lineMask, linePos, lineDelay[k]);
                lateL += lateSignL[k] * v;
                lateR += lateSignR[k] * v;
                lineLp[k] += lineDamp * (v - lineLp[k]);
                lines[k] = lineLp[k] * lineFeedback[k];
            }
            hadamard8 (lines);
            linePos = (linePos + 1) & lineMask;
            for (int k = 0; k < numLines; ++k)
                lineData[(size_t) (k * lineSize + linePos)] = lines[k] + lateInput * ((k & 1) ? -0.35355339f : 0.35355339f);
            lateL *= 0.35355339f;
            lateR *= 0.35355339f;
            // Tiefen unter 60 Hz aus der Fahne (kein Dröhnen)
            lateHp[0] += lateHpCoef * (lateL - lateHp[0]);
            lateHp[1] += lateHpCoef * (lateR - lateHp[1]);
            lateL -= lateHp[0];
            lateR -= lateHp[1];

            const float rg = roomGain.next();
            wetL += rg * (earlyLp[0] + lateL) + el * echoOut[0];
            wetR += rg * (earlyLp[1] + lateR) + el * echoOut[1];

            const float wf = wetFade.next(), mx = mixRamp.next(), og = outRamp.next();
            const float a = (1.0f - mx) * og, b = mx * og * wf;
            if (outR != nullptr)
            {
                outL[i] = a * inL + b * wetL;
                outR[i] = a * inR + b * wetR;
            }
            else
            {
                outL[i] = a * inL + b * 0.5f * (wetL + wetR);
            }
        }
        pos += count;
    }
}
