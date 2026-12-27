// Messungen an der Hall-Engine, ohne DAW und ohne JUCE.
#include "../Source/RoomReverb.h"
#include <chrono>
#include <cstdio>
#include <limits>
#include <random>

using stecki::Params;
using stecki::RoomReverb;

static int failures = 0;
static void check (bool ok, const char* what) { std::printf ("%s  %s\n", ok ? "OK    " : "FEHLER", what); failures += ! ok; }

// RT60 aus der Schroeder-Rueckwaertsintegration, Auswertung von -5 bis -35 dB
static double rt60 (const std::vector<float>& h, double fs)
{
    std::vector<double> e (h.size() + 1, 0.0);
    for (size_t i = h.size(); i-- > 0;) e[i] = e[i + 1] + (double) h[i] * h[i];
    double t5 = -1, t35 = -1;
    for (size_t i = 0; i < h.size(); ++i)
    {
        const double d = 10.0 * std::log10 (e[i] / e[0] + 1e-30);
        if (t5 < 0 && d < -5) t5 = i / fs;
        if (d < -35) { t35 = i / fs; break; }
    }
    return t35 < 0 ? -1 : 2.0 * (t35 - t5);
}

static std::vector<float> bandpass (std::vector<float> x, double hz, double fs)
{
    const double w = 2 * 3.14159265358979 * hz / fs, a = std::sin (w) / (2 * 1.4), a0 = 1 + a;
    for (int pass = 0; pass < 2; ++pass)
    {
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        for (auto& v : x)
        {
            const double y = (a * v - a * x2 + 2 * std::cos (w) * y1 - (1 - a) * y2) / a0;
            x2 = x1; x1 = v; y2 = y1; y1 = y; v = (float) y;
        }
    }
    return x;
}

int main()
{
    char msg[200];
    for (double fs : { 44100.0, 96000.0 })
        for (float vol : { 100.0f, 1.0e4f, 1.0e6f })
            for (float dec : { 0.8f, 2.5f, 8.0f })
            {
                Params p; p.mix = 1; p.firstDb = -90; p.volume = vol; p.decayS = dec; p.lowMult = 1.5f; p.highMult = 0.4f; p.lowCut = 20; p.highCut = 20000;
                RoomReverb rv; rv.setParams (p); rv.prepare (fs);
                const int n = (int) (fs * dec * 2.2);
                std::vector<float> l (n, 0.f), r (n, 0.f);
                l[0] = r[0] = 1;
                rv.process (l.data(), r.data(), n);
                const double lo = rt60 (bandpass (l, 80, fs), fs), mid = rt60 (bandpass (l, 1000, fs), fs), hi = rt60 (bandpass (l, 12000, fs), fs);
                std::snprintf (msg, sizeof msg, "fs %.0f %7.0f m3, Decay %.1f s -> RT60 tief %.2f, mittel %.2f, hoch %.2f", fs, vol, dec, lo, mid, hi);
                check (std::abs (mid / dec - 1) < 0.15 && lo > 1.2 * mid && hi < 0.65 * mid, msg);
            }

    {   // Pegel, Mono-Korrelation
        std::mt19937 rng (1); std::normal_distribution<float> nd (0, 0.1f);
        for (float dec : { 0.5f, 2.0f, 10.0f })
        {
            Params p; p.mix = 1; p.decayS = dec; p.firstDb = -90; p.lateDb = 0; p.highMult = 1; p.lowMult = 1;
            RoomReverb rv; rv.setParams (p); rv.prepare (48000);
            const int n = 48000 * 14;
            std::vector<float> l (n), r (n);
            for (int i = 0; i < n; ++i) { l[i] = nd (rng); r[i] = nd (rng); }
            rv.process (l.data(), r.data(), n);
            double e = 0, er = 0, x = 0;
            for (int i = n / 2; i < n; ++i) { e += l[i] * l[i]; er += r[i] * r[i]; x += l[i] * r[i]; }
            const double lev = 10 * std::log10 (e / (n / 2) / 0.01);
            std::snprintf (msg, sizeof msg, "Rauschen, Decay %.1f s: Hallpegel %.1f dB, L/R-Korrelation %.2f", dec, lev, x / std::sqrt (e * er));
            check (std::abs (lev) < 4 && std::abs (x / std::sqrt (e * er)) < 0.25, msg);
        }
    }
    {   // Keine Aussetzer: 10 Minuten Dauersignal, jede 50-ms-Strecke muss Pegel haben
        Params p; p.mix = 1;
        RoomReverb rv; rv.setParams (p); rv.prepare (48000);
        std::mt19937 rng (2); std::normal_distribution<float> nd (0, 0.1f);
        std::vector<float> l (2400), r (2400);
        double lo = 1e9, hi = 0;
        for (int b = 0; b < 12000; ++b)
        {
            for (int i = 0; i < 2400; ++i) { l[i] = nd (rng); r[i] = nd (rng); }
            rv.process (l.data(), r.data(), 2400);
            double e = 0; for (float v : l) e += v * v;
            if (b > 100) { lo = std::min (lo, e); hi = std::max (hi, e); }
        }
        std::snprintf (msg, sizeof msg, "10 Minuten Dauersignal: Pegelschwankung %.1f dB, keine Stille", 10 * std::log10 (hi / lo));
        check (10 * std::log10 (hi / lo) < 6, msg);
    }
    {   // Extremwerte, zufaellige Automation, NaN
        std::mt19937 rng (3); std::uniform_real_distribution<float> u (0, 1);
        RoomReverb rv; rv.prepare (48000);
        float peak = 0; bool finite = true;
        std::vector<float> l (512), r (512);
        for (int b = 0; b < 12000; ++b)
        {
            if (b % 20 == 0)
            {
                Params p; p.volume = std::pow (10.f, 6 * u (rng)); p.decayS = 0.1f * std::pow (1000.f, u (rng)); p.freeze = u (rng) > .8f; p.preDelay = 200 * u (rng);
                p.lowMult = 0.1f * std::pow (100.f, u (rng)); p.highMult = 0.1f + 2.4f * u (rng); p.firstDelay = 1 + 199 * u (rng); p.diffusion = u (rng); 
                p.width = 1.5f * u (rng); p.mix = u (rng); p.lowCut = 20 + 480 * u (rng); p.highCut = 1000 + 19000 * u (rng);
                rv.setParams (p);
            }
            for (int i = 0; i < 512; ++i) { l[i] = u (rng) - .5f; r[i] = u (rng) - .5f; }
            rv.process (l.data(), r.data(), 512);
            for (int i = 0; i < 512; ++i) { finite &= std::isfinite (l[i]) && std::isfinite (r[i]); peak = std::max ({ peak, std::abs (l[i]), std::abs (r[i]) }); }
        }
        std::snprintf (msg, sizeof msg, "Zufalls-Automation: stabil, Spitze %.2f", peak);
        check (finite && peak < 20, msg);
        Params calm; calm.mix = 1; rv.setParams (calm);

        l[5] = std::numeric_limits<float>::quiet_NaN();
        rv.process (l.data(), r.data(), 512);
        double e = 0; finite = true;
        for (int b = 0; b < 100; ++b)
        {
            for (int i = 0; i < 512; ++i) l[i] = r[i] = u (rng) - .5f;
            rv.process (l.data(), r.data(), 512);
            for (float v : l) { finite &= std::isfinite (v); e += v * v; }
        }
        check (finite && e > 1, "Erholt sich nach NaN vom Host");
    }
    {   // Zeitinvarianz: ein Dauerton muss absolut ruhig stehen (keine Modulation)
        Params p; p.mix = 1;
        RoomReverb rv; rv.setParams (p); rv.prepare (48000);
        double lo = 1e9, hi = 0;
        for (int b = 0; b < 300; ++b)
        {
            double e = 0;
            for (int i = 0; i < 4800; ++i)
            {
                float l = 0.5f * (float) std::sin (2 * 3.14159265358979 * 1000 * (i % 48) / 48000.0), r = l;
                rv.process (&l, &r, 1); e += l * l;
            }
            if (b > 150) { lo = std::min (lo, e); hi = std::max (hi, e); }
        }
        std::snprintf (msg, sizeof msg, "Dauerton 1 kHz: Schwankung %.5f dB (keine Modulation)", 10 * std::log10 (hi / lo));
        check (10 * std::log10 (hi / lo) < 0.01, msg);
    }
    {   // Freeze: 60 s halten, nichts Neues aufnehmen, danach normal ausklingen
        Params p; p.mix = 1; p.firstDb = -90; p.decayS = 1;
        RoomReverb rv; rv.setParams (p); rv.prepare (48000);
        std::mt19937 rng (4); std::normal_distribution<float> nd (0, 0.1f);
        auto run = [&] (double sec, bool noise)
        {
            double e = 0; const int n = (int) (sec * 48000);
            for (int i = 0; i < n; ++i) { float l = noise ? nd (rng) : 0.f, r = noise ? nd (rng) : 0.f; rv.process (&l, &r, 1); if (i >= n - 24000) e += l * l; }
            return 10 * std::log10 (e / 24000 + 1e-30);
        };
        run (2, true); p.freeze = true; rv.setParams (p);
        const double a = run (2, true), b = run (58, true);
        p.freeze = false; rv.setParams (p);
        const double c = run (3, false);
        std::snprintf (msg, sizeof msg, "Freeze: %.1f dB nach 2 s, %.1f dB nach 60 s, %.1f dB drei Sekunden nach dem Loesen", a, b, c);
        check (std::abs (a - b) < 1 && c < a - 60, msg);
    }
    {   // Echodichte nach Abel/Huang: 1.0 entspricht gleichmaessigem Rauschen
        for (float vol : { 100.0f, 1000.0f, 1.0e5f })
        {
            Params p; p.mix = 1; p.firstDb = -90; p.volume = vol; p.decayS = 3; p.highMult = 1; p.lowMult = 1; p.highCut = 20000; p.preDelay = 0;
            RoomReverb rv; rv.setParams (p); rv.prepare (48000);
            std::vector<float> l (48000), r (48000); l[0] = r[0] = 1; rv.process (l.data(), r.data(), 48000);
            auto density = [&] (double t)
            {
                const int c = (int) (t * 48000), w = 480; double v = 0; int cnt = 0;
                for (int i = c - w; i < c + w; ++i) v += l[i] * l[i];
                const double sd = std::sqrt (v / (2 * w));
                for (int i = c - w; i < c + w; ++i) cnt += std::abs (l[i]) > sd;
                return cnt / (2.0 * w) / 0.3173;
            };
            std::snprintf (msg, sizeof msg, "%.0f m3: Echodichte %.2f / %.2f / %.2f nach 0.1 / 0.3 / 0.8 s, %.2f Resonanzen pro Hz",
                           vol, density (.1), density (.3), density (.8), rv.modesPerHz());
            check (density (.8) > 0.85, msg);
        }
    }
    {   // Klickfreiheit: Sinus 200 Hz, waehrend Raum/Pre-Delay springen
        Params p; p.mix = 1; p.volume = 100;
        RoomReverb rv; rv.setParams (p); rv.prepare (48000);
        double maxSteady = 0, maxMove = 0; float a = 0, b = 0;
        for (int i = 0; i < 48000 * 6; ++i)
        {
            if (i == 48000 * 3) { p.volume = 1.0e5f; p.preDelay = 120; rv.setParams (p); }
            float l = 0.5f * (float) std::sin (2 * 3.14159265358979 * 200 * i / 48000.0), r = l;
            rv.process (&l, &r, 1);
            const double d2 = std::abs (l - 2 * a + b); b = a; a = l;
            if (i > 48000 && i < 48000 * 3) maxSteady = std::max (maxSteady, d2);
            if (i >= 48000 * 3) maxMove = std::max (maxMove, d2);
        }
        std::snprintf (msg, sizeof msg, "Raumsprung 100->100000 m3: Kruemmung %.5f gegen %.5f in Ruhe", maxMove, maxSteady);
        check (maxMove < 0.02, msg);
    }
    {
        Params p; RoomReverb rv; rv.setParams (p); rv.prepare (48000);
        std::vector<float> l (512, 0.1f), r (512, 0.1f);
        const auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < 1875; ++i) rv.process (l.data(), r.data(), 512);
        const double s = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        std::printf ("Info    CPU: %.1f %% eines Kerns bei 48 kHz\n", s / 20 * 100);
    }
    std::printf ("\n%s\n", failures ? "Es gibt Fehler." : "Alle Tests bestanden.");
    return failures != 0;
}
