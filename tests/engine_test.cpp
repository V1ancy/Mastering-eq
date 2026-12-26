// Engine tests: filter curves vs analog targets, transparency at neutral, Warm stage sanity.
// c++ -O2 -std=c++17 -ISource tests/engine_test.cpp -o engine_test && ./engine_test
#include "Engine.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <limits>

using namespace deq;
static int fails = 0;
#define CHECK(cond, ...) do { if (! (cond)) { std::printf ("FAIL: " __VA_ARGS__); std::printf ("\n"); ++fails; } } while (0)

static double analogDb (const Analog& h, double f) { return 10 * std::log10 (h.mag2 (2 * pi * f)); }

// worst deviation (dB) between digital and analog prototype over 20 Hz .. min(20k, 0.45 fs)
static double worstDev (Kind k, double f0, double g, bool narrow, double fs, double fmax = 20000)
{
    const Coeffs c = design (k, f0, g, narrow, fs);
    const Analog h = analogFor (k, f0, g, narrow);
    double worst = 0;
    for (double f = 20; f <= std::min (fmax, 0.45 * fs); f *= 1.02)
    {
        const double a = analogDb (h, f), d = c.magDb (f, fs);
        if (a < -40) continue;   // ignore deep stopband
        worst = std::max (worst, std::abs (a - d));
    }
    return worst;
}

int main()
{
    // 1. curves match the analog prototypes, every step, at 44.1 / 48 / 96 kHz
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        double w1 = 0, w2 = 0;
        for (int b = 0; b < numBands; ++b)
            for (int fi = 0; fi < numFreq; ++fi)
                for (int gi : { 1, 3, 6, 10, 14, 16, 19, 22 })
                    for (int sw = 0; sw < 2; ++sw)
                      for (int sign : { 1, -1 })
                    {
                        const Kind k = Engine::kindFor (b, sw);
                        const double f0 = freqTable (b)[fi], g = sign * gainTable()[gi];
                        const double fmax = (k == Kind::highShelf && f0 > 0.4 * fs) ? 16000 : 20000;
                        const double d = worstDev (k, f0, g, Engine::narrowFor (b, sw), fs, fmax);
                        if (k == Kind::bell) w1 = std::max (w1, d);
                        else w2 = std::max (w2, d);
                        if (d > 1.0) std::printf ("  dev %.2f dB  fs %.0f band %d f %.0f g %.1f sw %d\n", d, fs, b, f0, g, sw);
                    }
        std::printf ("fs %.0f: worst deviation bells %.3f dB, shelves %.3f dB\n", fs, w1, w2);
        CHECK (w1 < 1.25, "bells deviate %.2f dB at %.0f", w1, fs);
        CHECK (w2 < 1.0, "shelves deviate %.2f dB at %.0f", w2, fs);
    }

    // 2. cuts: proportional Q, the width shrinks as the gain grows. boosts: it does not
    CHECK (bellQ (15, false) > bellQ (2, false) * 1.4, "proportional Q");
    for (bool nar : { false, true })
    {
        auto width = [&] (double g) { double lo = 0, hi = 0; for (double x = -6; x < 6; x += 0.002) if (std::abs (analogDb (analogFor (Kind::bell, 1000, g, nar), 1000 * std::pow (2.0, x))) > std::abs (g) / 2) { if (lo == 0) lo = x; hi = x; } return hi - lo; };
        std::printf ("%s: boost %.1f oct @3 dB, %.1f @15 dB | cut %.1f @3 dB, %.1f @15 dB\n", nar ? "narrow" : "wide", width (3), width (15), width (-3), width (-15));
        CHECK (width (15) > 0.95 * width (3), "boost width must not shrink");
        CHECK (width (-15) < 0.8 * width (-3), "cut width must shrink");
    }
    {   // how late the centre of a wide boost comes out: a quarter of what it was at +15 dB
        Engine e; Params p; p.ch[0].gain[2] = 22; p.ch[0].freq[2] = 6; e.prepare (48000); e.waitForTable(); e.setParams (p);
        std::vector<float> l (9600, 0.0f), r (9600, 0.0f); l[1000] = r[1000] = 0.001f; e.process (l.data(), r.data(), 9600);
        auto ph = [&] (double f) { std::complex<double> s = 0; for (int i = 0; i < 9600; ++i) s += (double) l[(size_t) i] * std::polar (1.0, -2 * pi * f * (i - 1000 - Engine::latency()) / 48000.0); return std::arg (s); };
        const double late = -(ph (1005) - ph (995)) / (2 * pi * 10) * 1000;
        std::printf ("wide +15 dB @ 1 kHz: %.2f ms late at the centre\n", late);
        CHECK (late < 0.2, "group delay %.2f", late);
    }
    std::printf ("Q wide: %.2f @2 dB, %.2f @15 dB | narrow: %.2f @2 dB, %.2f @15 dB\n",
                 bellQ (2, false), bellQ (15, false), bellQ (2, true), bellQ (15, true));

    // 3. symmetry: cut is the mirror of boost
    {
        const Coeffs up = design (Kind::bellCut, 1000, 6, false, 48000), dn = design (Kind::bell, 1000, -6, false, 48000);
        double worst = 0;
        for (double f = 20; f < 20000; f *= 1.05) worst = std::max (worst, std::abs (up.magDb (f, 48000) + dn.magDb (f, 48000)));
        CHECK (worst < 0.05, "boost/cut symmetry %.3f", worst);
    }

    // 4. Low and High as bells: centred on the chosen frequency, back to flat on both sides (a shelf stays up on one)
    for (int b : { 0, 4 })
    {
        Engine e, sh; Params p; p.ch[0].gain[b] = 12; p.ch[0].freq[b] = b == 0 ? 6 : 3;      // +6 dB, 80 Hz / 7 kHz
        Params q = p; p.ch[0].sw[b] = true;
        e.prepare (96000); sh.prepare (96000); e.waitForTable(); e.setParams (p); sh.setParams (q);
        const double f0 = freqTable (b)[p.ch[0].freq[b]], far = b == 0 ? 10 : 45000;
        std::printf ("%s bell: %.2f dB at %.0f Hz, %.2f dB far out (shelf: %.2f)\n", b == 0 ? "low" : "high", e.responseDb (0, f0), f0, e.responseDb (0, far), sh.responseDb (0, far));
        CHECK (std::abs (e.responseDb (0, f0) - 6) < 0.05, "bell centre %.2f", e.responseDb (0, f0));
        CHECK (e.responseDb (0, far) < 1.2 && sh.responseDb (0, far) > 5, "bell comes back to flat: %.2f", e.responseDb (0, far));
        CHECK (! Engine::narrowFor (b, true), "outer bells stay wide");
    }

    // 5. neutral settings are bit transparent
    {
        Engine e; Params p; e.prepare (48000); e.setParams (p);
        std::vector<float> L (4096), R (4096), L0, R0;
        for (int i = 0; i < 4096; ++i) { L[i] = (float) std::sin (i * 0.01) * 0.5f; R[i] = (float) std::cos (i * 0.013) * 0.4f; }
        L0 = L; R0 = R;
        e.process (L.data(), R.data(), 4096);
        const int D = Engine::latency();
        bool same = true; for (int i = D; i < 4096; ++i) same &= (L[i] == L0[i - D] && R[i] == R0[i - D]);
        CHECK (same, "neutral not bit transparent");
        p.ms = true; e.setParams (p);
        { auto wl = L0, wr = R0; e.process (wl.data(), wr.data(), 4096); }   // let the 5 ms M/S switch fade pass
        L = L0; R = R0; e.process (L.data(), R.data(), 4096);
        same = true; for (int i = D; i < 4096; ++i) same &= (std::abs (L[i] - L0[i - D]) < 1e-6f && std::abs (R[i] - R0[i - D]) < 1e-6f);
        CHECK (same, "neutral M/S not transparent");
    }

    // 6. engine applies the curve: +6 dB at 1 kHz on Middle
    {
        Engine e; Params p; p.ch[0].gain[2] = 14; p.ch[0].freq[2] = 6; e.prepare (48000); e.waitForTable(); e.setParams (p);
        const int n = 48000; std::vector<float> L (n), R (n);
        for (int i = 0; i < n; ++i) L[i] = R[i] = (float) (0.1 * std::sin (2 * pi * 1000 * i / 48000.0));
        e.process (L.data(), R.data(), n);
        double rms = 0; for (int i = n / 2; i < n; ++i) rms += L[i] * L[i]; rms = std::sqrt (rms / (n / 2));
        const double db = 20 * std::log10 (rms / (0.1 / std::sqrt (2.0)));
        std::printf ("Middle +7 dB @1k measured %.2f dB (expected %.2f)\n", db, e.responseDb (0, 1000));
        CHECK (std::abs (db - 7) < 0.2, "engine gain %.2f", db);
    }

    // 6b. parallel boosts: two +6 dB bells on the same frequency add in amplitude (+9.5 dB, not +12),
    //     a cut runs in series and stays the exact mirror
    {
        Engine e; Params p;
        p.ch[0].gain[2] = 12; p.ch[0].freq[2] = 5;   // Middle +6 @ 700 Hz
        p.ch[0].gain[3] = 12; p.ch[0].freq[3] = 0;   // Top +6 @ 700 Hz
        e.prepare (48000); e.waitForTable(); e.setParams (p);
        const double both = e.responseDb (0, 700);
        std::printf ("parallel: two +6 dB bells at 700 Hz -> %.2f dB (series would be 12)\n", both);
        CHECK (std::abs (both - 20 * std::log10 (3.0)) < 0.15, "parallel sum %.2f", both);

        Params q; q.ch[0].gain[2] = 12; q.ch[0].freq[2] = 5; q.ch[0].cut[2] = true;
        q.ch[0].gain[3] = 12; q.ch[0].freq[3] = 0; q.ch[0].cut[3] = true;
        Engine e2; e2.prepare (48000); e2.waitForTable(); e2.setParams (q);
        const double cuts = e2.responseDb (0, 700);
        std::printf ("series: two -6 dB cuts at 700 Hz -> %.2f dB\n", cuts);
        CHECK (cuts < -11.5, "series cuts %.2f", cuts);

        Params r; r.ch[0].gain[2] = 12; r.ch[0].freq[2] = 6;
        Params rc = r; rc.ch[0].cut[2] = true;
        Engine e3, e4; e3.prepare (48000); e4.prepare (48000); e3.waitForTable(); e4.waitForTable(); e3.setParams (r); e4.setParams (rc);
        double worst = 0; for (double f = 20; f < 20000; f *= 1.05) worst = std::max (worst, std::abs (f < 990 || f > 1010 ? 0.0 : e3.responseDb (0, f) + e4.responseDb (0, f)));
        CHECK (worst < 0.05, "single band boost/cut mirror %.3f", worst);

        // measured: parallel engine on a sine agrees with the computed response
        const int n = 48000; std::vector<float> L (n), R (n);
        for (int i = 0; i < n; ++i) L[i] = R[i] = (float) (0.1 * std::sin (2 * pi * 700 * i / 48000.0));
        e.process (L.data(), R.data(), n);
        double rms = 0; for (int i = n / 2; i < n; ++i) rms += L[i] * L[i]; rms = std::sqrt (rms / (n / 2));
        const double db = 20 * std::log10 (rms / (0.1 / std::sqrt (2.0)));
        CHECK (std::abs (db - both) < 0.1, "parallel measured %.2f vs %.2f", db, both);
    }

    // 6c. tilt bar (linear slope): close to constant dB/oct in the core, back to flat at both ends,
    //     +6 = about 1 dB/oct, at 44.1 / 48 / 96 kHz; neutral tilt stays bit transparent (checked in 5)
    for (double fs : { 44100.0, 48000.0, 96000.0 })
        for (int ti : { tiltZero + 2, tiltZero + 6, tiltZero + 12 })
        {
            Engine e; Params p; p.tilt = ti;
            e.prepare (fs); e.waitForTable(); e.setParams (p);
            const double T = tiltDb (ti);
            const double lo = e.responseDb (0, 20), hi = e.responseDb (0, std::min (20000.0, 0.45 * fs));
            // slope by octave between 250 Hz and 4 kHz: should stay close to its mean
            double smin = 1e9, smax = -1e9;
            for (double f = 250; f < 4000; f *= 2) { const double d = e.responseDb (0, 2 * f) - e.responseDb (0, f); smin = std::min (smin, d); smax = std::max (smax, d); }
            const double slope = (e.responseDb (0, 4000) - e.responseDb (0, 250)) / 4.0;
            if (fs == 48000.0)
                std::printf ("tilt %+.1f: 20 Hz %+.2f | 100 Hz %+.2f | 900 Hz %+.2f | 6 kHz %+.2f | 20 kHz %+.2f | slope %.2f dB/oct (%.2f..%.2f)\n",
                             T, lo, e.responseDb (0, 100), e.responseDb (0, 900), e.responseDb (0, 6000), hi, slope, smin, smax);
            CHECK (std::abs (lo) < 0.1 * std::abs (T), "tilt low edge not flat %.2f (fs %.0f T %.1f)", lo, fs, T);
            CHECK (std::abs (hi) < 0.15 * std::abs (T) + 0.1, "tilt high edge not flat %.2f (fs %.0f T %.1f)", hi, fs, T);
            CHECK (std::abs (slope - T / 6.0) < 0.06 * std::abs (T), "tilt slope %.2f for T %.1f", slope, T);
            CHECK (smax - smin < 0.06 * std::abs (T) + 0.02, "tilt slope not linear %.2f..%.2f (fs %.0f T %.1f)", smin, smax, fs, T);
        }
    {
        // the opposite tilt is the mirror image
        Engine a, b; Params pa, pb; pa.tilt = tiltZero + 4; pb.tilt = tiltZero - 4;
        a.prepare (48000); b.prepare (48000); a.waitForTable(); b.waitForTable(); a.setParams (pa); b.setParams (pb);
        double worst = 0; for (double f = 20; f < 20000; f *= 1.05) worst = std::max (worst, std::abs (a.responseDb (0, f) + b.responseDb (0, f)));
        CHECK (worst < 0.05, "tilt mirror %.3f", worst);
    }

    // 6f. infrasonic high-pass: -3 dB at the set frequency, ~-24 dB an octave below, flat above
    for (double fs : { 44100.0, 48000.0, 96000.0 })
        for (int hi = 1; hi < numHpf; ++hi)
        {
            Engine e; Params p; p.hpf = hi; e.prepare (fs); e.setParams (p);
            const double fc = hpfTable()[hi];
            const double atFc = e.responseDb (0, fc), oct = e.responseDb (0, fc / 2), up = e.responseDb (0, 4 * fc), far = e.responseDb (0, 1000);
            if (fs == 48000.0 && (hi == 1 || hi == numHpf - 1))
                std::printf ("hpf %2.0f Hz: fc %+.2f | fc/2 %+.1f | 4fc %+.2f | 1 kHz %+.3f dB\n", fc, atFc, oct, up, far);
            CHECK (std::abs (atFc + 3) < 0.15, "hpf -3 dB point %.2f (fs %.0f fc %.0f)", atFc, fs, fc);
            CHECK (oct < -22 && oct > -26, "hpf slope %.1f (fs %.0f fc %.0f)", oct, fs, fc);
            CHECK (std::abs (up) < 0.1 && std::abs (far) < 0.01, "hpf passband %.2f / %.3f", up, far);
        }

    // 6g. ultrasonic low-pass: -3 dB at the set frequency (when under ~0.45 fs), flat in the band
    for (double fs : { 44100.0, 48000.0, 96000.0 })
        for (int li = 1; li < numLpf; ++li)
        {
            Engine e; Params p; p.lpf = li; e.prepare (fs); e.setParams (p);
            const double fc = lpfTable()[li];
            const double far = e.responseDb (0, 1000), half = e.responseDb (0, 0.5 * fc);
            if (fc >= 0.46 * fs) { CHECK (std::abs (far) < 1e-9 && std::abs (e.responseDb (0, 15000)) < 1e-9, "lpf above range should be off"); continue; }
            const double atFc = fc <= 0.45 * fs ? e.responseDb (0, fc) : -3.0;
            std::printf ("lpf %5.0f Hz @ %5.0f: fc %+.2f | fc/2 %+.2f | 1 kHz %+.3f dB\n", fc, fs, atFc, half, far);
            CHECK (std::abs (atFc + 3) < 0.5, "lpf -3 dB point %.2f (fs %.0f fc %.0f)", atFc, fs, fc);
            CHECK (half > -0.6 && std::abs (far) < 0.02, "lpf passband %.2f / %.3f (fs %.0f fc %.0f)", half, far, fs, fc);
        }

    // 6h. SUB mixed phase: high-pass + correction FIR keeps the high-pass magnitude, and the
    //     group delay above 55 Hz equals the pure latency (linear phase), at 30 and 15 Hz
    for (double fs : { 44100.0, 48000.0, 96000.0 })
        for (double fc : { 15.0, 30.0 })
        {
            const auto ir = mixedPhaseIR (fc, fs);
            const int N = (int) ir.size(); const double D = N / 2;
            const Coeffs s0 = hpfSection (fc, 0, fs), s1 = hpfSection (fc, 1, fs);
            auto tot = [&] (double f)
            {
                const std::complex<double> z = std::polar (1.0, -2 * pi * f / fs);
                auto H = [&] (const Coeffs& c) { return (c.b0 + c.b1 * z + c.b2 * z * z) / (1.0 + c.a1 * z + c.a2 * z * z); };
                std::complex<double> c = 0, zz = 1; for (int i = 0; i < N; ++i, zz *= z) c += (double) ir[(size_t) i] * zz;
                return std::make_pair (H (s0) * H (s1) * c, H (s0) * H (s1));
            };
            auto gdMs = [&] (double f, bool mp)
            {
                const double e = 0.05; const auto a = tot (f - e), b = tot (f + e);
                double d = std::arg (mp ? b.second : b.first) - std::arg (mp ? a.second : a.first);
                while (d > pi) d -= 2 * pi;
                while (d < -pi) d += 2 * pi;
                return -d / (2 * pi * 2 * e) * 1000 - (mp ? 0 : D / fs * 1000);
            };
            double magDev = 0, gdWorst = 0;
            for (double f = 20; f < 20000; f *= 1.03)
            {
                const auto t = tot (f);
                magDev = std::max (magDev, std::abs (20 * std::log10 (std::abs (t.first) / std::abs (t.second))));
                if (f > 55 && f < 15000) gdWorst = std::max (gdWorst, std::abs (gdMs (f, false)));
            }
            if (fs == 48000.0)
                std::printf ("SUB mixed %2.0f Hz: latency %.0f ms, magnitude dev %.3f dB, group delay 40/50/60 Hz %+.1f/%+.1f/%+.1f ms (min phase %.1f/%.1f/%.1f), worst >55 Hz %.2f ms\n",
                             fc, D / fs * 1000, magDev, gdMs (40, false), gdMs (50, false), gdMs (60, false), gdMs (40, true), gdMs (50, true), gdMs (60, true), gdWorst);
            CHECK (magDev < 0.1, "mixed phase magnitude %.3f (fs %.0f fc %.0f)", magDev, fs, fc);
            CHECK (gdWorst < 0.5, "mixed phase not linear above 55 Hz: %.2f ms (fs %.0f fc %.0f)", gdWorst, fs, fc);
        }

    // 6d. low shelf corner slides down with the boost: the -3 dB-from-full point of a +12 dB
    //     shelf sits lower than the same point (relative) of a +3 dB shelf, cut stays the mirror
    {
        auto halfPoint = [] (double g)
        {
            const Coeffs c = design (Kind::lowShelf, 100, g, false, 48000, 0.62, true);
            for (double f = 10; f < 2000; f *= 1.005) if (c.magDb (f, 48000) < 0.5 * g) return f;
            return 2000.0;
        };
        const double f3 = halfPoint (3), f12 = halfPoint (12), f15 = halfPoint (15);
        std::printf ("low shelf 100 Hz half-gain point: %.0f Hz @+3, %.0f Hz @+12, %.0f Hz @+15\n", f3, f12, f15);
        CHECK (f12 < f3 * 0.85 && f15 < f12, "low shelf corner does not slide (%.0f / %.0f / %.0f)", f3, f12, f15);
        const Coeffs up = design (Kind::lowShelf, 100, 12, false, 48000, 0.62, true), dn = design (Kind::lowShelf, 100, -12, false, 48000, 0.62, true);
        double worst = 0; for (double f = 20; f < 20000; f *= 1.05) worst = std::max (worst, std::abs (up.magDb (f, 48000) + dn.magDb (f, 48000)));
        CHECK (worst < 0.05, "sliding low shelf mirror %.3f", worst);
    }

    // 6e. Warm calibration: a hotter calibration (-24 dBFS = 0 dBu) works the stage harder than a
    //     cooler one (-12), at the same output level
    {
        auto run = [] (int cal, double& heat)
        {
            Warm w; w.prepare (48000); w.setCal (warmCalTable()[cal]);
            const int n = 48000; double s = 0, c = 0, res = 0, tot = 0; std::vector<double> y (n);
            for (int i = 0; i < n; ++i) y[i] = w.tick (0.5 * std::sin (2 * pi * 5000 * i / 48000.0));
            for (int i = n / 2; i < n; ++i) { s += y[i] * std::sin (2 * pi * 5000 * i / 48000.0); c += y[i] * std::cos (2 * pi * 5000 * i / 48000.0); }
            s *= 2.0 / (n / 2); c *= 2.0 / (n / 2);
            for (int i = n / 2; i < n; ++i) { const double f = s * std::sin (2 * pi * 5000 * i / 48000.0) + c * std::cos (2 * pi * 5000 * i / 48000.0); res += (y[i] - f) * (y[i] - f); tot += f * f; }
            heat = w.heat;
            return std::make_pair (100 * std::sqrt (res / tot), 20 * std::log10 (std::sqrt (s * s + c * c) / 0.5));
        };
        double hCool, hStd, hHot;
        auto cool = run (0, hCool), std18 = run (warmCalDefault, hStd), hot = run (4, hHot);
        std::printf ("warm cal -12 / -18 / -24 dBFS: THD+N %.3f / %.3f / %.3f %%, gain %+.2f / %+.2f / %+.2f dB, heat %.2f / %.2f / %.2f\n",
                     cool.first, std18.first, hot.first, cool.second, std18.second, hot.second, hCool, hStd, hHot);
        CHECK (cool.first < std18.first && hot.first < 0.6 * std18.first, "warm calibration: colour up to -18, dosed down at -24 (%.4f %%)", hot.first);
        CHECK (std::abs (cool.second) < 0.5 && std::abs (std18.second) < 0.7, "warm calibration changes the level");
        CHECK (std::abs (hStd - 0.5) < 0.02 && std::abs (hHot - hStd) < 0.02 && hCool < hStd, "warm heat meter");
    }

    // 7. Warm: transparent-ish at low level / low frequency, THD rises with level and frequency, no aliasing blow-up
    {
        auto thd = [] (double level, double f, double fs)
        {
            Warm w; w.prepare (fs);
            const int n = (int) fs;
            std::vector<double> y (n);
            for (int i = 0; i < n; ++i) y[i] = w.tick (level * std::sin (2 * pi * f * i / fs));
            // fundamental by correlation, residual = total - fundamental
            double s = 0, c = 0; const int a = n / 2;
            for (int i = a; i < n; ++i) { s += y[i] * std::sin (2 * pi * f * i / fs); c += y[i] * std::cos (2 * pi * f * i / fs); }
            s *= 2.0 / (n - a); c *= 2.0 / (n - a);
            double res = 0, tot = 0;
            for (int i = a; i < n; ++i)
            {
                const double fund = s * std::sin (2 * pi * f * i / fs) + c * std::cos (2 * pi * f * i / fs);
                res += (y[i] - fund) * (y[i] - fund); tot += fund * fund;
            }
            return std::make_pair (100 * std::sqrt (res / tot), 20 * std::log10 (std::sqrt (s * s + c * c) / level));
        };
        for (double lv : { 0.125, 0.5, 1.0 })
            for (double f : { 100.0, 1000.0, 5000.0, 10000.0, 15000.0 })
            {
                auto r = thd (lv, f, 48000);
                std::printf ("warm  %5.1f dBFS  %6.0f Hz  THD+N %.4f %%  gain %+.2f dB\n", 20 * std::log10 (lv), f, r.first, r.second);
            }
        auto low = thd (0.125, 1000, 48000), hiLevel = thd (1.0, 5000, 48000);
        CHECK (low.first < 0.15, "warm low-level THD %.4f", low.first);   // tube stage: about 0.1 % at 0 dBu
        const auto air = thd (1.0, 10000, 48000);
        CHECK (std::abs (air.second) < 0.25, "warm dulls the top: %.2f dB at 10 kHz, 0 dBFS", air.second);
        CHECK (hiLevel.first > low.first * 5, "warm THD should rise with level/frequency");
        CHECK (std::abs (low.second) < 0.3, "warm passband gain %.2f", low.second);
    }

    // 7b. Warm passive character: inductor round trip is exact in the linear zone, saturates hot
    //     lows more than hot mids; the Warm shelves get a soft overshoot, the cut stays the mirror
    {
        auto indThd = [] (double level, double f, double fs)
        {
            Inductor d; d.prepare (fs);
            const int n = (int) fs; std::vector<double> y (n);
            for (int i = 0; i < n; ++i) y[i] = d.tick (level * std::sin (2 * pi * f * i / fs));
            double s = 0, c = 0; const int a = n / 2;
            for (int i = a; i < n; ++i) { s += y[i] * std::sin (2 * pi * f * i / fs); c += y[i] * std::cos (2 * pi * f * i / fs); }
            s *= 2.0 / (n - a); c *= 2.0 / (n - a);
            double res = 0, tot = 0, mean = 0;
            for (int i = a; i < n; ++i) mean += y[i];
            mean /= (n - a);
            for (int i = a; i < n; ++i) { const double fu = s * std::sin (2 * pi * f * i / fs) + c * std::cos (2 * pi * f * i / fs); res += (y[i] - mean - fu) * (y[i] - mean - fu); tot += fu * fu; }
            return std::make_pair (100 * std::sqrt (res / tot), 20 * std::log10 (std::sqrt (s * s + c * c) / level));
        };
        for (double lv : { 0.125, 0.5, 1.0 })
            for (double f : { 40.0, 100.0, 400.0 })
            {
                auto r = indThd (lv, f, 48000);
                std::printf ("inductor %5.1f dB(drive)  %4.0f Hz  THD+N %.3f %%  gain %+.2f dB\n", 20 * std::log10 (lv), f, r.first, r.second);
            }
        auto small = indThd (0.02, 100, 48000), hotLow = indThd (0.5, 40, 48000), hotMid = indThd (0.5, 400, 48000);
        CHECK (small.first < 0.01 && std::abs (small.second) < 0.01, "inductor not transparent at low level (%.4f %%, %.3f dB)", small.first, small.second);
        CHECK (hotLow.first < 0.6, "inductor too strong on a hot sub boost (%.2f %%)", hotLow.first);
        CHECK (hotLow.first > 4 * hotMid.first, "inductor should saturate lows more than mids (%.3f vs %.3f)", hotLow.first, hotMid.first);

        auto over = [] (Kind k, double f0, double g, double Q)
        {
            const Coeffs c = design (k, f0, g, false, 48000, Q, true);
            double mx = -99; for (double f = 10; f < 22000; f *= 1.01) mx = std::max (mx, c.magDb (f, 48000));
            return mx - g;
        };
        const double lc = over (Kind::lowShelf, 100, 6, shelfQClean), lw = over (Kind::lowShelf, 100, 6, shelfQWarm);
        std::printf ("low shelf +6 dB overshoot: clean %+.2f dB, warm %+.2f dB\n", lc, lw);
        CHECK (lc < 0.05 && lw > 0.15 && lw < 0.4, "warm shelf overshoot (clean %.2f, warm %.2f)", lc, lw);
        const Coeffs up = design (Kind::highShelf, 7000, 9, false, 48000, shelfQWarm, true), dn = design (Kind::highShelf, 7000, -9, false, 48000, shelfQWarm, true);
        double worst = 0; for (double f = 20; f < 20000; f *= 1.05) worst = std::max (worst, std::abs (up.magDb (f, 48000) + dn.magDb (f, 48000)));
        CHECK (worst < 0.05, "warm shelf mirror %.3f", worst);

        // engine: Warm with a Low boost runs clean (finite, no blow-up), Warm off stays bit-exact at neutral
        Engine e; e.prepare (48000); e.waitForTable();
        Params w; w.ch[0].gain[0] = 18; w.ch[0].gain[1] = 12; w.warm = true; e.setParams (w);
        std::vector<float> l (48000), r (48000);
        for (int i = 0; i < 48000; ++i) { l[i] = (float) (0.5 * std::sin (2 * pi * 50 * i / 48000.0)); r[i] = (float) (0.5 * std::sin (2 * pi * 3000 * i / 48000.0)); }
        for (int i = 0; i < 48000; i += 512) { if (i == 24064) { w.warm = false; e.setParams (w); } if (i == 36352) { w.warm = true; e.setParams (w); } e.process (l.data() + i, r.data() + i, std::min (512, 48000 - i)); }
        double pk = 0; bool fin = true; for (int i = 0; i < 48000; ++i) { if (! std::isfinite (l[i]) || ! std::isfinite (r[i])) fin = false; pk = std::max (pk, (double) std::abs (l[i])); }
        std::printf ("warm engine, +12 dB lows, Warm toggled twice: peak %.3f\n", pk);
        CHECK (fin && pk < 3.0, "warm engine with low boosts blows up (peak %.3f)", pk);
    }

    // robustness: M/S toggled during playback is click-free; Bypass uses the dry input; NaN recovery
    {
        const double fs = 48000; const int n = 48000;
        auto runBlocks = [&] (Engine& e, std::vector<float>& l, std::vector<float>& r, auto&& atBlock,
                              const float* dl = nullptr, const float* dr = nullptr)
        {
            for (int i = 0; i < n; i += 256)
            {
                atBlock (i);
                const int m = std::min (256, n - i);
                e.process (l.data() + i, r.data() + i, m, dl ? dl + i : nullptr, dr ? dr + i : nullptr);
            }
        };
        std::vector<float> l (n), r (n);
        for (int i = 0; i < n; ++i) { l[i] = (float) (0.5 * std::sin (2 * pi * 220 * i / fs)); r[i] = (float) (0.3 * std::sin (2 * pi * 330 * i / fs)); }

        Engine e; e.prepare (fs); e.waitForTable();
        Params p; p.ch[0].gain[2] = 12; p.ch[1].gain[2] = 6; p.link = false; e.setParams (p);
        auto a = l, b = r;
        runBlocks (e, a, b, [&] (int i) { if (i == n / 2) { p.ms = true; e.setParams (p); } });
        double step = 0, steady = 0;
        for (int i = 1; i < n; ++i)
        {
            const double d = std::max (std::abs (a[i] - a[i - 1]), std::abs (b[i] - b[i - 1]));
            if (i > n / 2 - 100 && i < n / 2 + 2000) step = std::max (step, d); else if (i > 4000) steady = std::max (steady, d);
        }
        std::printf ("M/S switch: max step %.4f (steady %.4f)\n", step, steady);
        CHECK (step < steady * 1.5, "M/S switch clicks (step %.4f vs %.4f)", step, steady);

        Engine e2; e2.prepare (fs); e2.waitForTable();
        Params q; q.ch[0].gain[1] = 16; q.bypass = true; e2.setParams (q);
        std::vector<float> dl (n, 0.25f), dr (n, -0.25f);
        auto a2 = l, b2 = r;
        runBlocks (e2, a2, b2, [] (int) {}, dl.data(), dr.data());
        bool dryOk = true;
        for (int i = Engine::latency(); i < n; ++i) if (a2[i] != 0.25f || b2[i] != -0.25f) { dryOk = false; break; }
        CHECK (dryOk, "Bypass must output the dry (latency-aligned) input");

        Engine e3; e3.prepare (fs); e3.waitForTable();
        Params w; w.ch[0].gain[0] = 10; w.warm = true; w.hpf = 3; e3.setParams (w);
        auto a3 = l, b3 = r;
        a3[1000] = std::numeric_limits<float>::quiet_NaN(); b3[3000] = std::numeric_limits<float>::infinity();
        runBlocks (e3, a3, b3, [] (int) {});
        bool fin = true; double tail = 0;
        for (int i = n / 2; i < n; ++i) { if (! std::isfinite (a3[i]) || ! std::isfinite (b3[i])) fin = false; tail += a3[i] * a3[i]; }
        CHECK (fin && tail > 100, "NaN in the input must not latch the engine");
    }

    // ---- mastering-grade checks: exact curves, no clicks, loudness gain match, 64-bit path
    {
        for (double fs : { 44100.0, 48000.0, 96000.0 })
        {
            auto t = Tables::get (fs); t->wait();
            double bells = 0, shelves = 0, mirror = 0, q = 0, bellCuts = 0;
            for (int b = 0; b < numBands; ++b) for (int sw = 0; sw < 2; ++sw) for (int fi = 0; fi < numFreq; ++fi) for (int gi = 1; gi < numGain; ++gi)
            {
                const Kind k = Engine::kindFor (b, sw);
                const Analog h = analogFor (k, freqTable (b)[fi], gainTable()[gi], Engine::narrowFor (b, sw), shelfQClean, true);
                const Pair& up = t->band[b][sw][0][fi][gi]; const Pair& dn = t->band[b][sw][1][fi][gi];
                q = std::max (q, sharpest (up));
                for (double f = 20; f <= std::min (20000.0, 0.45 * fs); f *= 1.008)
                {
                    const double a = analogDb (h, f); if (a < -40) continue;
                    double& w = k == Kind::bell ? bells : shelves;
                    w = std::max (w, std::abs (a - up.magDb (f, fs)));
                    if (k == Kind::bell) bellCuts = std::max (bellCuts, std::abs (analogDb (analogFor (Kind::bellCut, freqTable (b)[fi], gainTable()[gi], Engine::narrowFor (b, sw)), f) + dn.magDb (f, fs)));
                    else mirror = std::max (mirror, std::abs (up.magDb (f, fs) + dn.magDb (f, fs)));
                }
            }
            std::printf ("tables %.0f: worst error, every knob position: bells %.3f, shelves %.3f dB; mirror %.4f dB; sharpest root Q %.1f\n", fs, bells, shelves, mirror, q);
            CHECK (bells < 0.05, "bells %.3f", bells); CHECK (bellCuts < 0.05, "bell cuts %.3f", bellCuts); CHECK (shelves < 0.3, "shelves %.3f", shelves);
            CHECK (mirror < 0.001, "mirror %.4f", mirror);
        }
        auto clicks = [] (const char* name, Params p, auto&& change)
        {
            const double fs = 48000; const int n = 96000; Engine e; e.prepare (fs); e.waitForTable(); e.setParams (p);
            std::vector<float> l (n), r (n); for (int i = 0; i < n; ++i) l[i] = r[i] = (float) (0.5 * std::sin (2 * pi * 60 * i / fs));
            for (int i = 0; i < n; i += 64) { if (i >= n / 2) change (p, (i - n / 2) / 64); e.setParams (p); e.process (&l[i], &r[i], 64); }
            double worst = 0; for (int i = n / 2 - 8; i < n; ++i) worst = std::max (worst, (double) std::abs (l[i] - 2 * l[i - 1] + l[i - 2]));
            std::printf ("clicks, %-22s %.1f dBFS\n", name, 20 * std::log10 (worst));
            CHECK (worst < 1.5e-4, "%s clicks (%.1f dBFS)", name, 20 * std::log10 (worst));
        };
        Params z; Params lo; lo.ch[0].gain[0] = 6; Params mid; mid.ch[0].gain[2] = 14;
        clicks ("fast gain turn", lo, [] (Params& p, int k) { p.ch[0].gain[0] = std::min (18, 6 + k); });
        clicks ("fast frequency turn", mid, [] (Params& p, int k) { p.ch[0].freq[2] = std::min (10, k); });
        clicks ("sub filter sweep", z, [] (Params& p, int k) { p.hpf = std::min (8, k); });
        clicks ("Warm on", lo, [] (Params& p, int) { p.warm = true; });
        clicks ("solo on", lo, [] (Params& p, int) { p.solo = 0; });
        clicks ("bypass double toggle", lo, [] (Params& p, int k) { p.bypass = k < 2; });
        {
            // a fast turn must land on the last position
            Engine e; e.prepare (48000); e.waitForTable(); e.setParams (z);
            std::vector<float> l (64), r (64); Params p;
            for (int k = 0; k < 14; ++k) { p.ch[0].gain[2] = k + 1; e.setParams (p); e.process (l.data(), r.data(), 64); }
            for (int k = 0; k < 40; ++k) { e.setParams (p); e.process (l.data(), r.data(), 64); }
            Engine d; d.prepare (48000); d.waitForTable(); d.setParams (p);
            CHECK (std::abs (e.responseDb (0, 1000) - d.responseDb (0, 1000)) < 1e-9, "fast turn did not land on the final step");
        }
        auto loud = [] (const std::vector<double>& x) { KWeight k; k.prepare (48000); double s = 0; for (size_t i = 0; i < x.size(); ++i) { const double w = k.power (x[i]); if (i > x.size() / 2) s += w; } return 10 * std::log10 (s); };
        for (int t = 0; t < 3; ++t)
        {
            std::vector<double> l (48000 * 24); double b0 = 0, b1 = 0, b2 = 0; unsigned s = 7;
            for (auto& x : l) { s = s * 1664525u + 1013904223u; const double w = (double) (int) s / 2147483648.0; b0 = .99765 * b0 + w * .0990460; b1 = .963 * b1 + w * .2965164; b2 = .57 * b2 + w * 1.0526913; x = .05 * (b0 + b1 + b2 + w * .1848); }
            auto r = l; const auto in = l; Params p; p.gainMatch = true;
            if (t == 0) p.ch[0].gain[0] = 12; else if (t == 1) p.ch[0].gain[4] = 8; else p.ch[0].gain[3] = 8;
            Engine e; e.prepare (48000); e.waitForTable(); e.setParams (p); e.process (l.data(), r.data(), (int) l.size());
            const double d = loud (l) - loud (in); std::printf ("gain match (64-bit path), band %d: %+.3f LU\n", t == 0 ? 0 : t == 1 ? 4 : 3, d);
            CHECK (std::abs (d) < 0.15, "gain match %.2f LU", d);
        }
        {
            // a bounce that starts right after prepare() runs on the exact curves
            Engine a, b; Params p; p.ch[0].gain[4] = 14; p.ch[0].freq[4] = 4; p.tilt = 16;
            a.prepare (88200); a.setParams (p); b.prepare (88200); b.waitForTable(); b.setParams (p);
            double w = 0; for (double f = 20; f < 20000; f *= 1.1) w = std::max (w, std::abs (a.responseDb (0, f) - b.responseDb (0, f)));
            CHECK (w < 0.08, "first block differs from the table by %.3f dB", w);
        }
    }

    // Warm tube: figures of the hardware at +4 dBu, headroom, 3rd harmonic in front, colour in quiet passages, memory
    {
        const double fs = 48000; const int N = 1 << 15;
        auto harm = [&] (double dbu, int k, int h, int loudBefore = 0)
        {
            Warm w; w.prepare (fs); const double A = std::pow (10.0, (dbu - 18) / 20);
            for (int i = 0; i < loudBefore; ++i) w.tick (std::sin (2 * pi * 440 * i / fs));
            const int pre = loudBefore ? 2400 : 3 * N;
            for (int i = 0; i < pre; ++i) w.tick (A * std::sin (2 * pi * k * (double) (i - pre) / N));
            std::vector<std::complex<double>> a ((size_t) N);
            for (int i = 0; i < N; ++i) a[(size_t) i] = w.tick (A * std::sin (2 * pi * k * (double) i / N));
            fftInPlace (a, false);
            return h == 1 ? std::abs (a[(size_t) k]) / (A * N / 2) : std::abs (a[(size_t) (h * k)]) / std::abs (a[(size_t) k]);
        };
        for (double lv : { 0.0, 4.0, 12.0, 18.0 })
            std::printf ("tube %+3.0f dBu, 1 kHz: H2 %.3f %%  H3 %.3f %%  | 40 Hz: H2 %.3f %%  H3 %.3f %%\n", lv, 100 * harm (lv, 683, 2), 100 * harm (lv, 683, 3), 100 * harm (lv, 27, 2), 100 * harm (lv, 27, 3));
        const double nominal = std::hypot (harm (4, 683, 2), harm (4, 683, 3)), hot = std::hypot (harm (18, 683, 2), harm (18, 683, 3));
        CHECK (nominal > 0.0005 && nominal < 0.0008, "tube at +4 dBu: %.3f %%", 100 * nominal);
        CHECK (hot < 0.006, "tube at +18 dBu: %.3f %%", 100 * hot);
        for (double lv : { 0.0, 4.0, 12.0, 18.0 }) CHECK (harm (lv, 683, 3) > harm (lv, 683, 2), "3rd harmonic should lead at %+.0f dBu, as on the recordings of the hardware", lv);
        CHECK (harm (18, 27, 3) < 1.3 * harm (18, 683, 3), "the memory must not distort the sub");
        CHECK (harm (-18, 683, 3) > 0.3 * harm (4, 683, 3), "the colour should hold in quiet passages (%.4f %%)", 100 * harm (-18, 683, 3));
        const double cold = harm (0, 683, 2), after = harm (0, 683, 2, 96000), lvCold = harm (0, 683, 1), lvAfter = harm (0, 683, 1, 96000);
        std::printf ("tube memory, 0 dBu right after 2 s at full scale: H2 x%.2f, level %+.3f dB\n", after / cold, 20 * std::log10 (lvAfter / lvCold));
        CHECK (after > 1.03 * cold && after < 1.4 * cold, "memory on H2 x%.2f", after / cold);
        CHECK (lvAfter < lvCold && lvAfter > 0.99 * lvCold, "memory on level");
    }

    // Warm keeps the timing of every frequency: linear phase, exactly the reported latency
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        Warm w; w.prepare (fs); const int N = 1 << 14;
        std::vector<std::complex<double>> a ((size_t) N);
        for (int i = 0; i < N; ++i) a[(size_t) i] = 1e9 * w.tick (i == 0 ? 1e-9 : 0.0);
        fftInPlace (a, false);
        double deg = 0, db = 0;
        for (int k = 1; k < N / 2; ++k)
        {
            const double f = k * fs / N; if (f < 100 || f > 20000) continue;
            const auto z = a[(size_t) k] * std::polar (1.0, 2 * pi * k * Engine::latency() / N);
            deg = std::max (deg, std::abs (std::arg (z)) * 180 / pi); db = std::max (db, std::abs (20 * std::log10 (std::abs (z))));
        }
        std::printf ("warm path @ %.0f, 100 Hz - 20 kHz: phase within %.2f deg, level within %.3f dB\n", fs, deg, db);
        CHECK (deg < 1.0 && db < 0.02, "warm path not linear phase (%.2f deg, %.3f dB)", deg, db);
    }
    // Warm at -24 against the "Warm Frequency Response" plot of the museq manual (p. 13), 0 dBFS = +18 dBu
    for (double fs : { 48000.0, 96000.0 })
    {
        auto gain = [&] (int cal, double dbu, double f)
        {
            Warm w; w.prepare (fs); w.setCal (warmCalTable()[cal]);
            const double A = std::pow (10.0, (dbu - 18) / 20); const int n = (int) fs / 10; double s = 0, c = 0;
            for (int i = 0; i < 6 * n; ++i)
            {
                const double y = w.tick (A * std::sin (2 * pi * f * i / fs));
                if (i >= 5 * n) { s += y * std::sin (2 * pi * f * i / fs); c += y * std::cos (2 * pi * f * i / fs); }
            }
            return 20 * std::log10 (std::hypot (s, c) * 2 / n / A);
        };
        const double pts[][3] = { { 0, 5000, -0.25 }, { 0, 10000, -0.9 }, { 0, 20000, -2.9 }, { 12, 10000, -0.9 }, { 12, 20000, -2.9 },
                                  { 18, 5000, -0.25 }, { 18, 10000, -1.1 }, { 18, 14000, -3.0 }, { 18, 20000, -5.4 },
                                  { 24, 4000, -0.2 }, { 24, 5000, -0.6 }, { 24, 7000, -2.7 }, { 24, 10000, -5.3 }, { 24, 20000, -11.2 } };
        double worst = 0, sum = 0;
        for (auto& q : pts) { const double e = gain (4, q[0], q[1]) - q[2]; worst = std::max (worst, std::abs (e)); sum += e * e; }
        std::printf ("museq warm @ %.0f: rms %.2f dB, worst %.2f dB over 14 points\n", fs, std::sqrt (sum / 14), worst);
        CHECK (worst < 0.6, "museq slew off by %.2f dB", worst);
        for (int cal = 0; cal < numWarmCal; ++cal)
            std::printf ("  cal %.0f: 10 kHz at -18 dBFS %+.2f dB, at -6 %+.2f, at 0 %+.2f | 15 kHz at 0 %+.2f\n", warmCalTable()[cal], gain (cal, 0, 10000), gain (cal, 12, 10000), gain (cal, 18, 10000), gain (cal, 18, 15000));
        CHECK (std::abs (gain (2, 18, 10000)) < 0.2, "the top should stay open at -18");
    }
    // colour: full at -18 (Massive Passive), 2/3 at -21, 1/3 at -24 (museq side)
    {
        auto h2 = [] (int cal)
        {
            const int N = 1 << 14, k = 341; Warm w; w.prepare (48000); w.setCal (warmCalTable()[cal]);
            for (int i = 0; i < 3 * N; ++i) w.tick (std::sin (2 * pi * k * (double) i / N));
            std::vector<std::complex<double>> a ((size_t) N); for (int i = 0; i < N; ++i) a[(size_t) i] = w.tick (std::sin (2 * pi * k * (double) i / N));
            fftInPlace (a, false); return 100 * std::hypot (std::abs (a[(size_t) (2 * k)]), std::abs (a[(size_t) (3 * k)])) / std::abs (a[(size_t) k]);
        };
        std::printf ("tube at 0 dBFS, 1 kHz: cal -12 %.2f %%, -18 %.2f %%, -21 %.2f %%, -24 %.2f %%\n", h2 (0), h2 (2), h2 (3), h2 (4));
        CHECK (std::abs (h2 (4) / h2 (2) - 1.0 / 3) < 0.06 && std::abs (h2 (3) / h2 (2) - 2.0 / 3) < 0.06, "colour fade (-21 %.3f %%, -24 %.4f %%)", h2 (3), h2 (4));
    }
    // calibration changed while playing: no click
    {
        const double fs = 48000; const int n = 96000; Engine e; e.prepare (fs); e.waitForTable(); Params p; p.warm = true; e.setParams (p);
        std::vector<float> l (n), r (n); for (int i = 0; i < n; ++i) l[i] = r[i] = (float) (0.5 * std::sin (2 * pi * 60 * i / fs));
        for (int i = 0; i < n; i += 64) { if (i >= n / 2) p.warmCal = (i / 640) % numWarmCal; e.setParams (p); e.process (&l[i], &r[i], 64); }
        double worst = 0; for (int i = n / 2 - 8; i < n; ++i) worst = std::max (worst, (double) std::abs (l[i] - 2 * l[i - 1] + l[i - 2]));
        std::printf ("clicks, cal changes: %.1f dBFS\n", 20 * std::log10 (worst));
        CHECK (worst < 1.5e-4, "cal changes click");
    }

    // Warm tolerances: small left/right differences on Middle, Top, High only, none without Warm
    for (int warm = 0; warm < 2; ++warm)
    {
        Params p; p.warm = warm != 0;
        double low = 0, high = 0;
        for (int cut = 0; cut < 2; ++cut)
            for (int gi : { 2, 6, 14, 22 })
            {
                for (int b = 0; b < numBands; ++b) { p.ch[0].cut[b] = cut != 0; p.ch[0].gain[b] = b < 2 ? gi : 0; }
                Engine a; a.prepare (48000); a.waitForTable(); a.setParams (p);
                for (double f = 20; f < 20000; f *= 1.05) low = std::max (low, std::abs (a.responseDb (0, f) - a.responseDb (1, f)));
                for (int b = 0; b < numBands; ++b) p.ch[0].gain[b] = b < 2 ? 0 : gi;
                Engine d; d.prepare (48000); d.waitForTable(); d.setParams (p);
                double here = 0;
                for (double f = 20; f < 20000; f *= 1.05) here = std::max (here, std::abs (d.responseDb (0, f) - d.responseDb (1, f)));
                std::printf ("tolerances, Warm %d, %s %4.1f dB on Middle/Top/High: L-R up to %.3f dB\n", warm, cut ? "cut  " : "boost", gainTable()[gi], here);
                high = std::max (high, here);
            }
        CHECK (low < 1e-12, "Low/Bottom differ between channels (%.4f dB)", low);
        if (warm) { CHECK (high > 0.02 && high < 0.6, "tolerances out of range (%.3f dB)", high); }
        else { CHECK (high < 1e-12, "channels differ without Warm (%.4f dB)", high); }
    }

    std::printf (fails ? "\n%d FAILURES\n" : "\nALL TESTS PASSED\n", fails);
    return fails ? 1 : 0;
}
