// Stecki Room - Hall-Engine (reines C++17, ohne JUCE-Abhaengigkeit)
//
// Resonanzbasierter Raum ohne jede Modulation:
//   Eingang -> Low Cut -+-> eine einzelne erste Reflexion
//                       +-> Pre-Delay -> Diffusoren -> 32-Kanal-Feedback-Delay-Netzwerk
//   Summe -> High Cut -> Stereobreite -> Mix
//
// Ohne Modulation darf sich der Hall nicht auf wenige Resonanzen stuetzen. Deshalb:
// viele lange Leitungen mit Primzahl-Laengen und ein verlustfreier Allpass in jeder Schleife.
#pragma once

#include <algorithm>
#include <cmath>
#include <iterator>
#include <vector>

namespace stecki
{

struct Params
{
    float volume     = 1000.0f; // m^3 (1..1000000)
    float decayS     = 2.0f;    // RT60 im Mittenbereich in Sekunden (0.1..100)
    float preDelay   = 10.0f;   // ms (0..200)
    float lowMult    = 1.1f;    // RT60-Faktor unterhalb ca. 250 Hz (0.1..10)
    float highMult   = 0.5f;    // RT60-Faktor oberhalb ca. 4 kHz (0.1..2.5)
    float diffusion  = 0.75f;   // 0..1
    float firstDelay = 20.0f;   // ms (1..200)
    float firstDb    = -12.0f;
    float lateDb     = -3.0f;
    float lowCut     = 40.0f;   // Hz
    float highCut    = 9000.0f; // Hz
    float width      = 1.0f;    // 0..1.5
    float mix        = 0.3f;    // 0..1
    bool  freeze     = false;
};

class DelayLine
{
public:
    void allocate (int maxSamples)
    {
        int n = 1;
        while (n < maxSamples + 4) n <<= 1;
        buf.assign ((size_t) n, 0.0f);
        mask = n - 1;
        w = 0;
    }
    void  clear()            { std::fill (buf.begin(), buf.end(), 0.0f); }
    void  push (float x)     { w = (w + 1) & mask; buf[(size_t) w] = x; }
    // d = 0 liefert das zuletzt geschriebene Sample
    float at (int d) const   { return buf[(size_t) ((w - d) & mask)]; }

private:
    std::vector<float> buf;
    int mask = 0, w = 0;
};

// Verzoegerung, die beim Verstellen ueberblendet statt gleitet: keine Tonhoehenschwankung
struct FadedTap
{
    int a = 0, b = 0;
    float read (const DelayLine& d, float fade) const
    {
        const float y = d.at (b);
        return fade >= 1.0f ? y : y * fade + d.at (a) * (1.0f - fade);
    }
};

class RoomReverb
{
public:
    static constexpr int kLines = 32;
    static constexpr int kBlock = 32;     // Raster fuer Parameter-Updates

    void prepare (double sampleRate)
    {
        fs = (float) sampleRate;
        for (auto& p : pre) p.allocate ((int) (0.21f * fs) + 16);
        for (auto& l : lines) l.allocate ((int) (0.26f * fs) + 4096);
        for (auto& ch : diff)
            for (auto& d : ch) d.allocate ((int) (0.02f * fs) + 16);
        for (int i = 0; i < kLines; ++i)
        {
            // 1.3 bis 6 ms, in anderer Reihenfolge als die Leitungen
            const int k = (i * 13 + 5) % kLines;
            apLen[i] = nextPrime ((int) (fs * 0.0013f * std::pow (4.6f, (float) k / (kLines - 1))));
            loopAp[i].allocate (apLen[i]);
        }
        smooth = 1.0f - std::exp (-(float) kBlock / (0.05f * fs));
        fadeStep = 1.0f / (0.05f * fs);
        reset();
    }

    void reset()
    {
        for (auto& p : pre) p.clear();
        for (auto& l : lines) l.clear();
        for (auto& l : loopAp) l.clear();
        for (auto& ch : diff) for (auto& d : ch) d.clear();
        for (auto* s : { lowState, highState }) std::fill (s, s + kLines, 0.0f);
        std::fill (std::begin (hp), std::end (hp), 0.0f);
        std::fill (std::begin (lp), std::end (lp), 0.0f);
        cur = target;
        gridPos = 0;
        fade = 1.0f;
        setDelays();
        for (int i = 0; i < kLines; ++i) tap[i].a = tap[i].b;
        preTap.a = preTap.b;
        firstTap.a = firstTap.b;
        updateCoefficients (true);
    }

    void setParams (const Params& p) { target = p; }

    // Resonanzen pro Hertz: Summe aller Schleifenlaengen in Sekunden
    float modesPerHz() const
    {
        int n = 0;
        for (int i = 0; i < kLines; ++i) n += tap[i].b + apLen[i];
        return (float) n / fs;
    }

    // In-place, Stereo
    void process (float* left, float* right, int n)
    {
        while (n > 0)
        {
            // Festes Raster, unabhaengig von der Puffergroesse des Hosts
            if (gridPos == 0)
            {
                moveParams();
                updateCoefficients (false);
            }
            const int m = std::min (n, kBlock - gridPos);
            gridPos = (gridPos + m) % kBlock;
            float check = 0.0f;
            for (int i = 0; i < m; ++i)
            {
                tick (left[i], right[i]);
                check += left[i] + right[i];
            }
            // Ein einziges NaN/Inf vom Host wuerde sonst dauerhaft im Feedback kreisen
            if (! std::isfinite (check))
            {
                std::fill (left, left + m, 0.0f);
                std::fill (right, right + m, 0.0f);
                reset();
            }
            left += m; right += m; n -= m;
        }
    }

private:
    static constexpr float kTwoPi = 6.28318530718f;

    static float db (float x) { return std::pow (10.0f, x * 0.05f); }
    float onePole (float hz) const { return 1.0f - std::exp (-kTwoPi * hz / fs); }

    static int nextPrime (int n)
    {
        n = std::max (3, n | 1);
        for (;; n += 2)
        {
            bool prime = true;
            for (int k = 3; k * k <= n && prime; k += 2) prime = n % k != 0;
            if (prime) return n;
        }
    }

    // Setzt neue Ziele; die alten Laengen bleiben als Startpunkt der Ueberblendung erhalten
    void setDelays()
    {
        const float length = std::cbrt (std::clamp (cur.volume, 1.0f, 1.0e6f));
        const float mean   = 0.010f * std::pow (length, 0.56f);
        int last = 0;
        for (int i = 0; i < kLines; ++i)
        {
            const float ratio = 0.5f * std::pow (3.4f, (float) i / (kLines - 1));
            tap[i].a = tap[i].b;
            tap[i].b = last = nextPrime (std::max (last + 2, (int) (mean * ratio * fs)));
        }
        preTap.a   = preTap.b;
        preTap.b   = (int) (cur.preDelay * 0.001f * fs);
        firstTap.a = firstTap.b;
        firstTap.b = (int) (cur.firstDelay * 0.001f * fs);
    }

    void moveParams()
    {
        auto s = [this] (float& c, float t) { c += smooth * (t - c); };
        s (cur.decayS, target.decayS);     s (cur.lowMult, target.lowMult);
        s (cur.highMult, target.highMult); s (cur.diffusion, target.diffusion);
        s (cur.firstDb, target.firstDb);   s (cur.lateDb, target.lateDb);
        s (cur.lowCut, target.lowCut);     s (cur.highCut, target.highCut);
        s (cur.width, target.width);       s (cur.mix, target.mix);
        cur.freeze = target.freeze;

        if (fade >= 1.0f && (std::abs (cur.volume - target.volume) > 0.0f
                             || std::abs (cur.preDelay - target.preDelay) > 0.0f
                             || std::abs (cur.firstDelay - target.firstDelay) > 0.0f))
        {
            cur.volume = target.volume;
            cur.preDelay = target.preDelay;
            cur.firstDelay = target.firstDelay;
            setDelays();
            fade = 0.0f;
        }
    }

    struct Ramp
    {
        float v = 0, step = 0;
        void  set (float t, bool force) { if (force) v = t; step = (t - v) / (float) kBlock; }
        float next() { return v += step; }
    };

    void updateCoefficients (bool force)
    {
        float meanG2 = 0.0f, energy = 0.0f;
        auto stored = [] (float g) { return g * g / std::max (1.0e-3f, 1.0f - g * g); };
        for (int i = 0; i < kLines; ++i)
        {
            const float sec = (float) (tap[i].b + apLen[i]) / fs;
            const float gm  = std::pow (10.0f, -3.0f * sec / cur.decayS);
            const float gl  = std::pow (10.0f, -3.0f * sec / (cur.decayS * cur.lowMult));
            const float gh  = std::pow (10.0f, -3.0f * sec / (cur.decayS * cur.highMult));
            gain[i]  = gm;
            shLow[i] = gl / std::max (gm, 1.0e-9f) - 1.0f;
            shHi[i]  = gh / std::max (gm, 1.0e-9f) - 1.0f;
            meanG2  += gm * gm;
            energy  += 0.3f * stored (gl) + 0.45f * stored (gm) + 0.25f * stored (gh);
        }
        meanG2 /= (float) kLines;
        energy /= (float) kLines;
        meanG2 = std::max (0.05f, meanG2 / (float) kLines);
        // Haelt die Hallenergie ueber den Decay-Bereich etwa konstant. Der Teil fuer die
        // Aufschaukelung wirkt am Eingang, der fuer die Schleifendaempfung am Ausgang:
        // So wird bereits gespeicherter Hall beim Verstellen nicht ploetzlich lauter.
        feed.set (kLevel * std::sqrt (meanG2 / std::max (energy, 0.05f)), force);
        late.set (db (cur.lateDb) / std::sqrt (meanG2), force);
        first.set (db (cur.firstDb), force);
        dry.set (std::cos (cur.mix * kTwoPi * 0.25f), force);
        wet.set (std::sin (cur.mix * kTwoPi * 0.25f), force);
        frz += force ? (cur.freeze ? 1.0f : 0.0f) - frz : 0.0f;
        frzStep = (cur.freeze ? 1.0f : -1.0f) / (0.03f * fs);

        cLow  = onePole (250.0f);
        cHigh = onePole (4000.0f);
        cHp   = onePole (cur.lowCut);
        cLp   = onePole (std::min (cur.highCut, 0.49f * fs));
        apG   = 0.72f * cur.diffusion;
        loopG = 0.62f * cur.diffusion;
        side  = cur.width;
    }

    static void hadamard (float* x)
    {
        for (int h = 1; h < kLines; h *= 2)
            for (int i = 0; i < kLines; i += 2 * h)
                for (int j = i; j < i + h; ++j)
                {
                    const float a = x[j], b = x[j + h];
                    x[j] = a + b;
                    x[j + h] = a - b;
                }
    }

    static float allpass (DelayLine& d, int len, float g, float x)
    {
        const float z = d.at (len - 1);
        const float v = x - g * z;
        d.push (v);
        return z + g * v;
    }

    static float sign (int bits)
    {
        bits ^= bits >> 4; bits ^= bits >> 2; bits ^= bits >> 1;
        return (bits & 1) ? -1.0f : 1.0f;
    }

    void tick (float& l, float& r)
    {
        static constexpr float ms[2][4] = { { 4.71f, 7.93f, 11.37f, 16.61f }, { 5.03f, 7.41f, 12.19f, 15.87f } };
        static constexpr float inj = 0.25f;            // 1 / sqrt (16)
        static constexpr float mixG = 0.17677669f;     // 1 / sqrt (32)

        const float in[2] = { l, r };
        float x[2], er[2];
        const float gIn = feed.next() * inj * (1.0f - frz);
        for (int c = 0; c < 2; ++c)
        {
            hp[c] += cHp * (in[c] - hp[c]);
            pre[c].push (in[c] - hp[c]);
            x[c]  = preTap.read (pre[c], fade);
            er[c] = firstTap.read (pre[c], fade);
            for (int k = 0; k < 4; ++k)
                x[c] = allpass (diff[c][k], (int) (ms[c][k] * 0.001f * fs), apG, x[c]);
            x[c] *= gIn;                               // Freeze: der Raum nimmt nichts Neues auf
        }

        float s[kLines], oL = 0.0f, oR = 0.0f;
        for (int i = 0; i < kLines; ++i)
        {
            const float raw = allpass (loopAp[i], apLen[i], loopG, tap[i].read (lines[i], fade));
            float v = raw * gain[i];
            lowState[i] += cLow * (v - lowState[i]);
            v += shLow[i] * lowState[i];
            highState[i] += cHigh * (v - highState[i]);
            v += shHi[i] * (v - highState[i]);
            s[i] = v + frz * (raw - v);                // Freeze: verlustfreie Schleife
            oL += outL[i] * s[i];
            oR += outR[i] * s[i];
        }
        hadamard (s);
        for (int i = 0; i < kLines; ++i)
            lines[i].push (s[i] * mixG + x[i & 1] * outIn[i]);

        const float gF = first.next(), gL = late.next() * mixG;
        const float w[2] = { gF * er[0] + gL * oL, gF * er[1] + gL * oR };
        for (int c = 0; c < 2; ++c)
        {
            lp[c]     += cLp * (w[c] - lp[c]);
            lp[c + 2] += cLp * (lp[c] - lp[c + 2]);
        }
        const float mid = 0.5f * (lp[2] + lp[3]);
        const float sid = 0.5f * (lp[2] - lp[3]) * side;
        const float gd = dry.next(), gw = wet.next();
        l = gd * in[0] + gw * (mid + sid);
        r = gd * in[1] + gw * (mid - sid);

        if (fade < 1.0f) fade = std::min (1.0f, fade + fadeStep);
        frz = std::clamp (frz + frzStep, 0.0f, 1.0f);
    }

    struct Signs
    {
        float v[kLines];
        explicit Signs (int mask) { for (int i = 0; i < kLines; ++i) v[i] = sign (i & mask); }
        float operator[] (int i) const { return v[i]; }
    };
    // Zueinander orthogonale Vorzeichen: L und R bleiben unkorreliert
    const Signs outL { 0b01110 }, outR { 0b10111 }, outIn { 0b11010 };

    static constexpr float kLevel = 7.1f;  // eingemessen: Rauschen rein = Rauschen raus bei 0 dB

    float fs = 48000.0f, smooth = 1;
    Params target, cur;
    DelayLine pre[2], lines[kLines], loopAp[kLines], diff[2][4];
    FadedTap tap[kLines], preTap, firstTap;
    int apLen[kLines] {}, gridPos = 0;
    float fade = 1, fadeStep = 0, frz = 0, frzStep = 0;
    float gain[kLines] {}, shLow[kLines] {}, shHi[kLines] {};
    float lowState[kLines] {}, highState[kLines] {}, hp[2] {}, lp[4] {};
    Ramp feed, late, first, dry, wet;
    float cLow = 0, cHigh = 0, cHp = 0, cLp = 0, apG = 0, loopG = 0, side = 1;
};

} // namespace stecki
