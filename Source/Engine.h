// Mastering EQ - DSP engine (no JUCE dependency, testable on its own).
//
// Five stepped bands per channel (Low shelf/cut, Bottom, Middle, Top bells, High shelf/cut),
// two channels (L/R or M/S), a linear tilt bar with flat edges, optional Warm mode (passive-EQ character: tube output stage
// + slew limiting, 4x oversampled, inductor saturation in the low bands, a soft overshoot on the shelves), gain match and output.
//
// Filters: analog prototypes turned into digital biquads by magnitude matching
// (poles by matched-z, numerator fitted on |H|^2 at DC, Nyquist and a third point), so the
// curves keep their analog shape up to Nyquist with no cramping (high shelf up to 35 kHz).
// Bells: boosts have a fixed width, cuts a proportional Q (wide at small gains, tighter as the gain grows).
#pragma once

#include <cmath>
#include <complex>
#include <cstring>
#include <cstdio>
#include <algorithm>
#include <array>
#include <vector>
#include <atomic>
#include <thread>
#include <string>
#include <map>
#include <memory>
#include <mutex>

namespace deq
{
constexpr int numBands = 5, numGain = 23, numFreq = 11;
constexpr int numTilt = 25, tiltZero = 12, numTiltSec = 10;
constexpr double pi = 3.14159265358979323846;

// stepped tables
inline const double* gainTable()
{
    // unipolar like the reference unit (boost or cut chosen with the CUT button):
    // 0 to 7 dB in 0.5 dB steps, then 8 to 15 dB in 1 dB steps
    static const double t[numGain] = { 0, 0.5, 1, 1.5, 2, 2.5, 3, 3.5, 4, 4.5, 5, 5.5, 6, 6.5, 7,
                                       8, 9, 10, 11, 12, 13, 14, 15 };
    return t;
}
constexpr int gainZero = 0;

inline const double* freqTable (int band)
{
    static const double t[numBands][numFreq] = {
        { 12, 20, 30, 40, 50, 60, 80, 100, 120, 150, 200 },
        { 20, 30, 40, 60, 80, 100, 150, 200, 250, 300, 400 },
        { 150, 200, 300, 400, 500, 700, 1000, 1500, 2000, 2500, 3500 },
        { 700, 1000, 1500, 2000, 3000, 4000, 5000, 7000, 10000, 12000, 16000 },
        { 2000, 3000, 5000, 7000, 10000, 12000, 14000, 16000, 20000, 25000, 35000 } };
    return t[band];
}
constexpr int freqDefault[numBands] = { 5, 5, 6, 6, 6 };

// Tilt bar, linear slope (after the Gyraf G23-S idea): instead of two shelves around a pivot, the
// slope is close to constant in dB/octave between ~100 Hz and ~8 kHz, so the phase shift is
// spread over the whole band and no pivot has to be chosen. It is built from ten very gentle
// high shelves, one per octave (30 Hz .. 15 kHz), weighted by a regularised least-squares fit;
// the outer shelves bring the curve back to flat below ~40 Hz and above ~16 kHz, so the sub and
// the extreme top stay untouched. Setting: -6 .. +6 dB in 0.5 dB steps (+ = brighter);
// +6 = about 1 dB/oct (about +-2.4 dB at the turns, 0 dB at both ends), centre near 900 Hz.
inline double tiltDb (int i) { return (i - tiltZero) * 0.5; }
constexpr double tiltShelfQ = 0.7;
inline const double* tiltFreqs() { static const double t[numTiltSec] = { 30, 60, 120, 240, 480, 960, 1920, 3840, 7680, 15360 }; return t; }
inline const double* tiltWeights()
{
    static const double t[numTiltSec] = { -0.022415, -0.396495, -0.046053, 0.235204, 0.177676,
                                           0.134551, 0.186276, 0.234304, -0.101806, -0.520281 };
    return t;
}

// Infrasonic high-pass (cf. TDR Infrasonic), at the very start of the chain: Off or 8..30 Hz,
// fixed 24 dB/oct Butterworth (two sections), minimum phase like the rest of the EQ (no latency).
// The frequency is the -3 dB point.
constexpr int numHpf = 9;
inline const double* hpfTable() { static const double t[numHpf] = { 0, 8, 10, 12, 15, 18, 20, 25, 30 }; return t; }

// Ultrasonic low-pass (cf. TDR Ultrasonic), at the end of the EQ before the Warm stage: Off or
// 16..30 kHz, fixed 24 dB/oct Butterworth, minimum phase. Keeps inaudible content out of the
// Warm stage and of the limiter after the EQ. Settings at or above 0.46 fs are inactive.
constexpr int numLpf = 7;
inline const double* lpfTable() { static const double t[numLpf] = { 0, 16000, 18000, 20000, 22000, 25000, 30000 }; return t; }

// "60", "1k5", "16k" (scale labels) ; long form adds the unit
inline std::string freqLabel (double f)
{
    if (f < 1000) return std::to_string ((int) std::lround (f));
    const int k = (int) (f / 1000), r = (int) std::lround ((f - k * 1000) / 100);
    return r == 0 ? std::to_string (k) + "k" : std::to_string (k) + "k" + std::to_string (r);
}
inline std::string freqLabelLong (double f)
{
    if (f < 1000) return freqLabel (f) + " Hz";
    const int k = (int) (f / 1000), r = (int) std::lround ((f - k * 1000) / 100);
    return r == 0 ? std::to_string (k) + " kHz" : std::to_string (k) + "," + std::to_string (r) + " kHz";
}
inline std::string gainLabel (double g, bool unit = false)
{
    char b[32];
    if (g == 0) std::snprintf (b, sizeof b, "0");
    else if (std::abs (g - std::round (g)) < 1e-9) std::snprintf (b, sizeof b, "%s%d", g > 0 ? "+" : "\xe2\x88\x92", (int) std::abs (g));
    else std::snprintf (b, sizeof b, "%s%d,%d", g > 0 ? "+" : "\xe2\x88\x92", (int) std::abs (g), (int) std::lround (std::abs (g) * 10) % 10);
    std::string s (b);
    return unit ? s + " dB" : s;
}

// ---------------------------------------------------------------- coefficient design
struct Coeffs
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    bool isIdentity() const { return b0 == 1 && b1 == 0 && b2 == 0 && a1 == 0 && a2 == 0; }
    bool operator== (const Coeffs& o) const { return b0 == o.b0 && b1 == o.b1 && b2 == o.b2 && a1 == o.a1 && a2 == o.a2; }
    bool operator!= (const Coeffs& o) const { return ! (*this == o); }

    double magDb (double f, double fs) const
    {
        const std::complex<double> z = std::polar (1.0, -2 * pi * f / fs);
        const auto h = (b0 + b1 * z + b2 * z * z) / (1.0 + a1 * z + a2 * z * z);
        return 20 * std::log10 (std::max (1e-12, std::abs (h)));
    }
};

// analog biquad  (n2 s^2 + n1 s + n0) / (d2 s^2 + d1 s + d0), s in rad/s
struct Analog
{
    double n2, n1, n0, d2, d1, d0;
    double mag2 (double w) const
    {
        const double nr = n0 - n2 * w * w, ni = n1 * w;
        const double dr = d0 - d2 * w * w, di = d1 * w;
        return (nr * nr + ni * ni) / (dr * dr + di * di);
    }
};

// Magnitude-matched digital version of an analog 2nd-order section.
// poleLimit: analog pole frequencies above this fraction of fs are pulled down before the
// matched-z mapping (avoids aliasing of poles above Nyquist); the numerator fit then
// restores the target magnitude at DC, Nyquist and wm.
inline Coeffs matchAnalog (const Analog& h, double fs, double wm)
{
    Coeffs c;
    const double T = 1.0 / fs;

    // poles of d2 s^2 + d1 s + d0
    const double A = h.d2, B = h.d1, C = h.d0;
    const double disc = B * B - 4 * A * C;
    const double maxW = 0.47 * 2 * pi * fs;
    if (disc < 0)
    {
        double re = -B / (2 * A), im = std::sqrt (-disc) / (2 * A);
        const double w0 = std::sqrt (re * re + im * im);
        if (w0 > maxW) { const double k = maxW / w0; re *= k; im *= k; }
        const double r = std::exp (re * T);
        c.a1 = -2 * r * std::cos (im * T);
        c.a2 = r * r;
    }
    else
    {
        const double sq = std::sqrt (disc);
        double p1 = (-B + sq) / (2 * A), p2 = (-B - sq) / (2 * A);
        p1 = std::max (p1, -maxW); p2 = std::max (p2, -maxW);
        const double z1 = std::exp (p1 * T), z2 = std::exp (p2 * T);
        c.a1 = -(z1 + z2);
        c.a2 = z1 * z2;
    }

    // denominator squared magnitude in phi form: A0 phi0 + A1 phi1 + A2 phi2
    const double A0 = (1 + c.a1 + c.a2) * (1 + c.a1 + c.a2);
    const double A1 = (1 - c.a1 + c.a2) * (1 - c.a1 + c.a2);
    const double A2 = -4 * c.a2;

    const double wNyq = pi * fs;
    const double B0 = A0 * h.mag2 (0.0);
    const double B1 = A1 * h.mag2 (wNyq);

    const double wd = wm * T;                          // digital frequency of the 3rd match point
    const double s2 = std::sin (wd / 2) * std::sin (wd / 2);
    const double phi0 = 1 - s2, phi1 = s2, phi2 = 4 * phi0 * phi1;
    const double den = A0 * phi0 + A1 * phi1 + A2 * phi2;
    double B2 = (h.mag2 (wm) * den - B0 * phi0 - B1 * phi1) / std::max (1e-30, phi2);

    const double sB0 = std::sqrt (std::max (0.0, B0)), sB1 = std::sqrt (std::max (0.0, B1));
    const double W = 0.5 * (sB0 + sB1);
    B2 = std::max (B2, -W * W);                        // keep the factorisation real
    const double rt = std::sqrt (std::max (0.0, W * W + B2));
    c.b0 = 0.5 * (W + rt);
    c.b1 = 0.5 * (sB0 - sB1);
    c.b2 = 0.5 * (W - rt);   // keeps b0 + b2 = W exactly: zeros at DC / Nyquist stay exact
    return c;
}

// one section of the 4th-order Butterworth high-pass (Q 0.5412 then 1.3066)
inline Coeffs hpfSection (double fc, int section, double fs)
{
    const double w = 2 * pi * fc, Q = section == 0 ? 0.541196100146197 : 1.306562964876377;
    return matchAnalog ({ 1, 0, 0, 1, w / Q, w * w }, fs, 2 * pi * std::min (4 * fc, 0.42 * fs));
}

inline Coeffs fitSearch (const struct Analog& h, double fs, double fmax, const Coeffs& start);
inline double fitError (const Coeffs& c, const struct Analog& h, double fs, double fmax);

// one section of the 4th-order Butterworth low-pass; near Nyquist the least-squares fit keeps
// the analogue magnitude (no cramping)
inline Coeffs lpfSection (double fc, int section, double fs)
{
    const double w = 2 * pi * fc, Q = section == 0 ? 0.541196100146197 : 1.306562964876377;
    const Analog h { 0, 0, w * w, 1, w / Q, w * w };
    const double fmax = std::min (std::max (20000.0, 1.2 * fc), 0.45 * fs);
    Coeffs c = matchAnalog (h, fs, 2 * pi * std::min (0.5 * fc, 0.42 * fs));
    if (fitError (c, h, fs, fmax) > 0.1) c = fitSearch (h, fs, fmax, c);
    return c;
}

// ---------------------------------------------------------------- SUB mixed phase
// FIR that removes the phase rotation of the SUB high-pass above ~50 Hz (cf. TDR Infrasonic
// "Mxd"): magnitude 1, phase = minus the high-pass phase, faded in on a log ramp from fc/2 to
// max(50 Hz, 1.2 fc), plus a pure delay of N/2 (the latency). A few passes re-normalise the
// magnitude after windowing so it stays flat within a few hundredths of a dB.
inline void fftInPlace (std::vector<std::complex<double>>& a, bool inverse)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = 2 * pi / (double) len * (inverse ? 1 : -1);
        const std::complex<double> wl (std::cos (ang), std::sin (ang));
        for (size_t i = 0; i < n; i += len)
        {
            std::complex<double> w (1);
            for (size_t k = 0; k < len / 2; ++k, w *= wl)
            {
                const auto u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v; a[i + k + len / 2] = u - v;
            }
        }
    }
    if (inverse) for (auto& x : a) x /= (double) n;
}

inline int mixedPhaseLength (double fs) { int n = 1; while (n < 0.17 * fs) n <<= 1; return n; }   // ~85-95 ms latency

inline std::vector<float> mixedPhaseIR (double fc, double fs)
{
    const int N = mixedPhaseLength (fs), D = N / 2, half = N / 2;
    std::vector<float> out ((size_t) N, 0.0f);
    if (fc <= 0) { out[(size_t) D] = 1.0f; return out; }   // SUB off: pure delay, latency unchanged

    const Coeffs s0 = hpfSection (fc, 0, fs), s1 = hpfSection (fc, 1, fs);
    std::vector<double> th ((size_t) half + 1);
    for (int k = 0; k <= half; ++k)
    {
        const std::complex<double> z = std::polar (1.0, -2 * pi * (double) k / N);
        auto H = [&] (const Coeffs& c) { return (c.b0 + c.b1 * z + c.b2 * z * z) / (1.0 + c.a1 * z + c.a2 * z * z); };
        th[(size_t) k] = std::arg (H (s0) * H (s1));
    }
    // unwrap from Nyquist down, 0 at Nyquist
    for (int k = half - 1; k >= 0; --k)
    {
        double d = th[(size_t) k] - th[(size_t) k + 1];
        while (d > pi) { th[(size_t) k] -= 2 * pi; d -= 2 * pi; }
        while (d < -pi) { th[(size_t) k] += 2 * pi; d += 2 * pi; }
    }
    const double off = th[(size_t) half];
    const double f1 = 0.5 * fc, f2 = std::max (50.0, 1.2 * fc);
    std::vector<std::complex<double>> T ((size_t) half + 1), buf ((size_t) N);
    for (int k = 0; k <= half; ++k)
    {
        const double f = (double) k * fs / N;
        const double x = f <= f1 ? 0.0 : std::clamp (std::log (f / f1) / std::log (f2 / f1), 0.0, 1.0);
        const double w = 0.5 - 0.5 * std::cos (pi * x);
        T[(size_t) k] = std::polar (1.0, -w * (th[(size_t) k] - off) - 2 * pi * f * D / fs);
    }
    std::vector<double> win ((size_t) N);
    for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5 - 0.5 * std::cos (2 * pi * i / (N - 1));
    auto toIR = [&]
    {
        for (int k = 0; k <= half; ++k) buf[(size_t) k] = T[(size_t) k];
        for (int k = 1; k < half; ++k) buf[(size_t) (N - k)] = std::conj (T[(size_t) k]);
        buf[0] = buf[0].real(); buf[(size_t) half] = buf[(size_t) half].real();
        fftInPlace (buf, true);
        for (int i = 0; i < N; ++i) buf[(size_t) i] = buf[(size_t) i].real() * win[(size_t) i];
    };
    for (int it = 0; it < 6; ++it)
    {
        toIR();
        fftInPlace (buf, false);
        for (int k = 0; k <= half; ++k) T[(size_t) k] /= std::max (1e-3, std::abs (buf[(size_t) k]));
    }
    toIR();
    for (int i = 0; i < N; ++i) out[(size_t) i] = (float) buf[(size_t) i].real();
    return out;
}

// bellCut: the boost whose exact inverse is the cut of a bell band (design only, never the kind of a band)
enum class Kind { lowShelf, highShelf, bell, lowCut, highCut, bellCut };

// Boosts: the width does not follow the gain, so a big boost does not ring longer and longer behind the music.
// Wide: constant-Q band-pass added to the direct sound, as on the museq (Q 0.5; written here as a peaking filter, hence
// the / A). Narrow: our own, tighter than the museq's, 0.7 octave at half the gain whatever the gain.
inline double bellBoostQ (double gainDb, bool narrow) { return narrow ? 2.2 : 0.5 / std::pow (10.0, std::abs (gainDb) / 40.0); }

// Cuts: proportional to the gain, the tightening starts above ~3 dB
inline double bellQ (double gainDb, bool narrow)
{
    const double base = narrow ? 2.2 : 0.55;
    const double g = std::abs (gainDb);
    return base * (1.0 + 0.6 * std::max (0.0, g - 3.0) / 12.0);
}

// resonance of the cut filters, set by the gain knob (museq style): 0 dB = gentle, +15 dB = strong peak
inline double cutQ (double gainDb)
{
    if (gainDb <= 0) return 0.5 + 0.2 * (1.0 + gainDb / 15.0);   // -15 dB: 0.5 (soft), 0 dB: 0.7 (Butterworth)
    return std::max (0.7071, std::pow (10.0, gainDb / 20.0) * 0.8);
}

// Low shelf: the corner slides down as the boost grows (passive-EQ behaviour, cf. Flavour MTC),
// so a big boost goes into the sub instead of thickening the low mids. Nothing below 3 dB,
// half an octave lower at 15 dB. The cut is the exact mirror, so it follows the same corner.
inline double lowShelfCorner (double f0, double gainDb)
{
    return f0 * std::pow (2.0, -0.5 * std::max (0.0, std::abs (gainDb) - 3.0) / 12.0);
}

// Warm: the shelves get a soft overshoot above the corner (and the matching dip on the other
// side), like the passive shelves of a Massive Passive: about 0.25 dB at 6 dB, 0.4 dB at 12 dB.
// Off, the shelves keep Q 0.62 (no overshoot, museq-like).
constexpr double shelfQClean = 0.62, shelfQWarm = 0.9;

inline Kind inverseOf (Kind k) { return k == Kind::bell ? Kind::bellCut : k; }

inline Analog analogFor (Kind k, double f0, double gainDb, bool narrow, double shelfQ = 0.62, bool slidingLow = false)
{
    if (slidingLow && k == Kind::lowShelf) f0 = lowShelfCorner (f0, gainDb);
    const double w = 2 * pi * f0;
    const double A = std::pow (10.0, gainDb / 40.0), sA = std::sqrt (A);
    switch (k)
    {
        case Kind::bell:
        case Kind::bellCut:   { const double Q = k == Kind::bellCut || gainDb < 0 ? bellQ (gainDb, narrow) : bellBoostQ (gainDb, narrow); return { 1, A * w / Q, w * w, 1, w / (A * Q), w * w }; }
        case Kind::lowShelf:  { const double Q = shelfQ; return { A, A * sA / Q * w, A * A * w * w, A, sA / Q * w, w * w }; }
        case Kind::highShelf: { const double Q = shelfQ; return { A * A, A * sA / Q * w, A * w * w, 1, sA / Q * w, A * w * w }; }
        case Kind::lowCut:    return { 1, 0, 0, 1, w / cutQ (gainDb), w * w };
        case Kind::highCut:   return { 0, 0, w * w, 1, w / cutQ (gainDb), w * w };
    }
    return { 1, 0, 0, 1, 0, 0 };
}

// worst error (dB) of a digital section against the analog target on a log grid up to fmax
inline double fitError (const Coeffs& c, const Analog& h, double fs, double fmax)
{
    double worst = 0;
    for (double f = 20; f <= fmax; f *= 1.06)
    {
        const double t = 10 * std::log10 (std::max (1e-12, h.mag2 (2 * pi * f)));
        if (t < -40) continue;
        worst = std::max (worst, std::abs (c.magDb (f, fs) - std::max (t, -60.0)));
    }
    return worst;
}

// Least-squares magnitude fit for the hard cases (sections close to or above Nyquist):
// grid search over the pole pair, numerator solved by linear least squares on |H|^2.
inline Coeffs fitSearch (const Analog& h, double fs, double fmax, const Coeffs& start)
{
    Coeffs best = start;
    double bestErr = fitError (start, h, fs, fmax);
    std::vector<double> fr, tg;
    for (double f = 20; f <= 0.5 * fs * 0.999; f *= 1.09)
    {
        const double t = h.mag2 (2 * pi * f);
        if (10 * std::log10 (std::max (t, 1e-12)) < -40) continue;
        fr.push_back (f); tg.push_back (t);
    }
    auto tryPole = [&] (double fp, double Q)
    {
            const double wd = 2 * pi * fp / fs;
            Coeffs c;
            const double q = 1 / (2 * Q);
            if (q <= 1) { const double r = std::exp (-q * wd); c.a1 = -2 * r * std::cos (std::sqrt (1 - q * q) * wd); c.a2 = r * r; }
            else        { const double r = std::exp (-q * wd); c.a1 = -2 * r * std::cosh (std::sqrt (q * q - 1) * wd); c.a2 = r * r; }
            const double A0 = (1 + c.a1 + c.a2) * (1 + c.a1 + c.a2), A1 = (1 - c.a1 + c.a2) * (1 - c.a1 + c.a2), A2 = -4 * c.a2;
            // normal equations for B = (B0,B1,B2): minimise sum (B.phi / (T * A.phi) - 1)^2
            double M[3][3] {}, v[3] {};
            for (size_t i = 0; i < fr.size(); ++i)
            {
                const double s2 = std::pow (std::sin (pi * fr[i] / fs), 2);
                const double ph[3] = { 1 - s2, s2, 4 * (1 - s2) * s2 };
                const double den = tg[i] * (A0 * ph[0] + A1 * ph[1] + A2 * ph[2]);
                if (den <= 0) return;
                double row[3]; for (int k = 0; k < 3; ++k) row[k] = ph[k] / den;
                for (int a = 0; a < 3; ++a) { v[a] += row[a]; for (int b = 0; b < 3; ++b) M[a][b] += row[a] * row[b]; }
            }
            // solve 3x3 (Cramer)
            auto det3 = [] (double m[3][3]) { return m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]); };
            const double D = det3 (M);
            if (std::abs (D) < 1e-300) return;
            double B[3];
            for (int k = 0; k < 3; ++k) { double m2[3][3]; for (int a = 0; a < 3; ++a) for (int b = 0; b < 3; ++b) m2[a][b] = (b == k) ? v[a] : M[a][b]; B[k] = det3 (m2) / D; }
            const double tol = 1e-7 * (std::abs (B[0]) + std::abs (B[1]) + std::abs (B[2]));
            if (B[0] < 0 && B[0] > -tol) B[0] = 0;   // high-pass targets have B0 = 0: keep rounding noise from rejecting them
            if (B[1] < 0 && B[1] > -tol) B[1] = 0;
            if (B[0] < 0 || B[1] < 0) return;
            const double sB0 = std::sqrt (B[0]), sB1 = std::sqrt (B[1]), W = 0.5 * (sB0 + sB1);
            if (W * W + B[2] < -tol) return;
            B[2] = std::max (B[2], -W * W);
            const double rt = std::sqrt (std::max (0.0, W * W + B[2]));
            c.b0 = 0.5 * (W + rt);
            c.b1 = 0.5 * (sB0 - sB1);
            c.b2 = 0.5 * (W - rt);
            const double e = fitError (c, h, fs, fmax);
            if (e < bestErr) { bestErr = e; best = c; }
    };
    // coarse grid, then two local refinements around the best pole pair
    double bfp = 0.1 * fs, bQ = 0.7;
    auto bestPole = [&] (double fp, double Q) { const double before = bestErr; tryPole (fp, Q); if (bestErr < before) { bfp = fp; bQ = Q; } };
    for (int ip = 0; ip < 20; ++ip)
        for (int iq = 0; iq < 8; ++iq)
            bestPole (0.004 * fs * std::pow (0.495 / 0.004, ip / 19.0), 0.35 * std::pow (6.0 / 0.35, iq / 7.0));
    double sf = std::pow (0.495 / 0.004, 1.0 / 19.0), sq = std::pow (6.0 / 0.35, 1.0 / 7.0);
    for (int round = 0; round < 3; ++round)
    {
        const double cf = bfp, cq = bQ;
        for (int i = -3; i <= 3; ++i)
            for (int j = -3; j <= 3; ++j)
                bestPole (std::min (0.499 * fs, cf * std::pow (sf, i / 3.0)), cq * std::pow (sq, j / 3.0));
        sf = std::pow (sf, 1.0 / 3.0); sq = std::pow (sq, 1.0 / 3.0);
    }
    return best;
}

inline Coeffs invert (const Coeffs& c)
{
    Coeffs r;
    r.b0 = 1 / c.b0; r.b1 = c.a1 / c.b0; r.b2 = c.a2 / c.b0;
    r.a1 = c.b1 / c.b0; r.a2 = c.b2 / c.b0;
    return r;
}
inline bool finite (const Coeffs& c) { return std::isfinite (c.b0) && std::isfinite (c.b1) && std::isfinite (c.b2) && std::isfinite (c.a1) && std::isfinite (c.a2); }
inline bool stable (const Coeffs& c) { return std::abs (c.a2) < 0.99999 && std::abs (c.a1) < 1 + c.a2 - 1e-9; }

// full design: matched-z first, least-squares search when it misses by more than 0.25 dB.
// Cuts of bells and shelves are the exact inverse of the matching boost (perfect mirror).
inline Coeffs design (Kind k, double f0, double gainDb, bool narrow, double fs, double shelfQ = 0.62, bool slidingLow = false)
{
    const double nyq = 0.5 * fs;
    if ((k == Kind::bell || k == Kind::lowShelf || k == Kind::highShelf) && gainDb == 0) return {};
    if (k == Kind::highCut && f0 >= 0.98 * nyq && gainDb <= 0) return {};

    const bool mirror = (k == Kind::bell || k == Kind::lowShelf || k == Kind::highShelf) && gainDb < 0;
    const double g = mirror ? -gainDb : gainDb;
    // a cut is the exact inverse of a boost of the same width (for the bells, that width follows the gain)
    const Analog h = analogFor (mirror ? inverseOf (k) : k, f0, g, narrow, shelfQ, slidingLow);
    const double fmax = std::min (20000.0, 0.45 * fs);
    const double fm = (slidingLow && k == Kind::lowShelf) ? lowShelfCorner (f0, g) : f0;
    Coeffs c = matchAnalog (h, fs, 2 * pi * std::min (fm, 0.42 * fs));
    if (fitError (c, h, fs, fmax) > 0.25) c = fitSearch (h, fs, fmax, c);
    if (mirror)
    {
        const Coeffs inv = invert (c);
        if (stable (inv)) return inv;
        return matchAnalog (analogFor (k, f0, gainDb, narrow, shelfQ, slidingLow), fs, 2 * pi * std::min (fm, 0.42 * fs));
    }
    return c;
}

// ---------------------------------------------------------------- two-section fit
// One biquad cannot follow the analogue curve everywhere when a band sits close to Nyquist (up to
// about 1 dB off in the top octave at 44.1 / 48 kHz). A second section takes up what is left.
struct Pair
{
    Coeffs a, b;
    Pair() = default;
    Pair (const Coeffs& x) : a (x) {}
    Pair (const Coeffs& x, const Coeffs& y) : a (x), b (y) {}
    bool isIdentity() const { return a.isIdentity() && b.isIdentity(); }
    bool operator== (const Pair& o) const { return a == o.a && b == o.b; }
    double magDb (double f, double fs) const { return a.magDb (f, fs) + b.magDb (f, fs); }
    std::complex<double> response (std::complex<double> z) const
    {
        auto H = [&] (const Coeffs& c) { return (c.b0 + c.b1 * z + c.b2 * z * z) / (1.0 + c.a1 * z + c.a2 * z * z); };
        return H (a) * H (b);
    }
};
inline Pair invert (const Pair& p) { return { invert (p.a), p.b.isIdentity() ? p.b : invert (p.b) }; }
inline bool usable (const Pair& p) { return finite (p.a) && finite (p.b) && stable (p.a) && stable (p.b); }

// Highest Q among the poles and zeros of a pair. The curves never need more than about 9: anything
// sharper is a needle the fit slipped between two of its frequency points, and is refused.
inline double sharpest (const Pair& p)
{
    auto q = [] (double c1, double c2)
    {
        if (c1 * c1 >= 4 * c2 || c2 <= 0) return 0.5;                  // real roots
        const double r = std::sqrt (c2), th = std::acos (std::clamp (-c1 / (2 * r), -1.0, 1.0)), d = -std::log (r);
        return d <= 1e-9 ? 1e9 : std::sqrt (th * th + d * d) / (2 * d);
    };
    double m = 0;
    for (const auto* c : { &p.a, &p.b }) m = std::max ({ m, q (c->a1, c->a2), q (c->b1 / c->b0, c->b2 / c->b0) });
    return m;
}

// Levenberg-Marquardt on the magnitude in dB, over both sections at once. Every polynomial is
// written with the logs of |P(1)|, |P(-1)| and (p0 - p2): any value gives a stable,
// minimum-phase section, so nothing has to be constrained and the phase follows the magnitude.
// target(f) = analogue |H|^2.
template <typename Target>
inline Pair fitPair (Target&& target, double fs, double fmax, const Pair& start, double& err)
{
    constexpr int np = 12;
    using Vec = std::array<double, np>;
    struct Pt { double s, t, w; };
    std::vector<Pt> pts;
    for (double f = 20; f < 0.499 * fs; f *= (f < 1000 ? 1.15 : 1.045))
    {
        const double t = 10 * std::log10 (std::max (1e-12, target (f)));
        const double w = (f <= fmax ? 1.0 : 0.05) * (t < -40 ? 0.0 : t < -12 ? 0.3 : 1.0);
        if (w > 0) pts.push_back ({ std::pow (std::sin (pi * f / fs), 2), t, w });
    }
    auto pack = [] (double p0, double p1, double p2, double* v)
    {
        v[0] = std::log (std::max (1e-9, p0 + p1 + p2));
        v[1] = std::log (std::max (1e-9, p0 - p1 + p2));
        v[2] = std::log (std::max (1e-9, p0 - p2));
    };
    auto db = [] (const double* v, double s)
    {
        const double e = std::exp (v[0]), n = std::exp (v[1]), r = std::exp (v[2]), W = 0.5 * (e + n);
        return 10 * std::log10 (std::max (1e-300, e * e * (1 - s) + n * n * s + 4 * (r * r - W * W) * s * (1 - s)));
    };
    auto cost = [&] (const Vec& v, std::vector<double>& r)
    {
        double c = 0;
        for (size_t i = 0; i < pts.size(); ++i)
        {
            const double s = pts[i].s;
            r[i] = pts[i].w * (db (&v[0], s) - db (&v[3], s) + db (&v[6], s) - db (&v[9], s) - pts[i].t);
            c += r[i] * r[i];
        }
        return c;
    };
    auto unpack = [] (const Vec& v)
    {
        auto sec = [] (const double* n, const double* d)
        {
            auto poly = [] (const double* q, double* o)
            {
                const double e = std::exp (q[0]), m = std::exp (q[1]), r = std::exp (q[2]), W = 0.5 * (e + m);
                o[0] = 0.5 * (W + r); o[1] = 0.5 * (e - m); o[2] = 0.5 * (W - r);
            };
            double N[3], D[3]; poly (n, N); poly (d, D);
            Coeffs c; c.b0 = N[0] / D[0]; c.b1 = N[1] / D[0]; c.b2 = N[2] / D[0]; c.a1 = D[1] / D[0]; c.a2 = D[2] / D[0];
            return c;
        };
        return Pair { sec (&v[0], &v[3]), sec (&v[6], &v[9]) };
    };

    Vec v;
    pack (start.a.b0, start.a.b1, start.a.b2, &v[0]); pack (1, start.a.a1, start.a.a2, &v[3]);
    pack (start.b.b0, start.b.b1, start.b.b2, &v[6]); pack (1, start.b.a1, start.b.a2, &v[9]);

    const size_t m = pts.size();
    std::vector<double> r (m), r2 (m), J (m * np);
    double c = cost (v, r), lambda = 1e-2;
    for (int it = 0; it < 60; ++it)
    {
        for (int k = 0; k < np; ++k)
        {
            const double h = 1e-5, sgn = (k / 3) % 2 ? -1.0 : 1.0;
            const int g = (k / 3) * 3;
            double q[3] = { v[(size_t) g], v[(size_t) g + 1], v[(size_t) g + 2] }, q0[3] = { q[0], q[1], q[2] };
            q[k - g] += h;
            for (size_t i = 0; i < m; ++i) J[i * np + (size_t) k] = sgn * pts[i].w * (db (q, pts[i].s) - db (q0, pts[i].s)) / h;
        }
        double A[np][np] {}, gr[np] {};
        for (size_t i = 0; i < m; ++i)
            for (int a = 0; a < np; ++a)
            {
                gr[a] += J[i * np + (size_t) a] * r[i];
                for (int b = 0; b <= a; ++b) A[a][b] += J[i * np + (size_t) a] * J[i * np + (size_t) b];
            }
        bool better = false; double gain = 0;
        for (int tries = 0; tries < 8 && ! better; ++tries)
        {
            double L[np][np] {}, y[np], d[np];           // Cholesky on the damped normal equations
            for (int a = 0; a < np; ++a)
                for (int b = 0; b <= a; ++b)
                {
                    double x = A[a][b] + (a == b ? lambda * (A[a][a] + 1e-3) : 0.0);
                    for (int k = 0; k < b; ++k) x -= L[a][k] * L[b][k];
                    L[a][b] = a == b ? std::sqrt (std::max (1e-14, x)) : x / L[b][b];
                }
            for (int a = 0; a < np; ++a) { y[a] = gr[a]; for (int k = 0; k < a; ++k) y[a] -= L[a][k] * y[k]; y[a] /= L[a][a]; }
            for (int a = np - 1; a >= 0; --a) { d[a] = y[a]; for (int k = a + 1; k < np; ++k) d[a] -= L[k][a] * d[k]; d[a] /= L[a][a]; }
            Vec t = v;
            for (int a = 0; a < np; ++a) t[(size_t) a] = std::clamp (v[(size_t) a] - std::clamp (d[a], -1.0, 1.0), -20.0, 5.0);
            const double c2 = cost (t, r2);
            if (c2 < c) { better = true; gain = (c - c2) / c; v = t; c = c2; std::swap (r, r2); lambda = std::max (1e-9, lambda * 0.2); }
            else lambda *= 5;
        }
        if (! better || c < 1e-6 || (gain < 1e-3 && it > 10)) break;
    }
    const Pair p = unpack (v);
    err = 0;
    for (double f = 20; f <= fmax; f *= (f < 1000 ? 1.04 : 1.01))
    {
        const double t = 10 * std::log10 (std::max (1e-12, target (f)));
        if (t >= -40) err = std::max (err, std::abs (p.magDb (f, fs) - t));
    }
    if (! usable (p) || sharpest (p) > 14.0) err = 1e9;
    return p;
}

// pole = zero section: identity, used as a starting point for the second section
inline Coeffs seedSection (double fs, double fp, double zeroShift)
{
    auto pole = [&] (double f) { const double w = 2 * pi * f / fs, r = std::exp (-0.6 * w); return std::make_pair (-2 * r * std::cos (0.8 * w), r * r); };
    const auto p = pole (fp), z = pole (fp * zeroShift);
    Coeffs c; c.a1 = p.first; c.a2 = p.second;
    const double k = (1 + p.first + p.second) / (1 + z.first + z.second);
    c.b0 = k; c.b1 = k * z.first; c.b2 = k * z.second;
    return c;
}

// Design used by the engine: one section where it is already within 0.03 dB of the analogue
// curve, two sections otherwise. Cuts are the exact inverse of the matching boost. neighbour: the
// result for the previous gain step, a good starting point when a whole table is computed.
inline Pair designPair (Kind k, double f0, double gainDb, bool narrow, double fs, double shelfQ = 0.62, bool slidingLow = false,
                        const Pair* neighbour = nullptr)
{
    const bool filter = (k == Kind::lowCut || k == Kind::highCut);
    if (! filter && gainDb == 0) return {};
    if (k == Kind::highCut && f0 >= 0.98 * 0.5 * fs && gainDb <= 0) return {};
    const bool mirror = ! filter && gainDb < 0;
    const double g = mirror ? -gainDb : gainDb;
    const Analog h = analogFor (mirror ? inverseOf (k) : k, f0, g, narrow, shelfQ, slidingLow);
    const double fm = (slidingLow && k == Kind::lowShelf) ? lowShelfCorner (f0, g) : f0;
    const double fmax = std::min (20000.0, 0.45 * fs);
    Pair best = matchAnalog (h, fs, 2 * pi * std::min (fm, 0.42 * fs));
    double bestErr = usable (best) ? fitError (best.a, h, fs, fmax) : 1e9;
    if (bestErr > 0.03 && k != Kind::lowCut)
    {
        auto target = [&] (double f) { return h.mag2 (2 * pi * f); };
        const Coeffs one = best.a;
        if (neighbour != nullptr && ! neighbour->b.isIdentity())
        {
            double e = 0;
            const Pair c = fitPair (target, fs, fmax, *neighbour, e);
            if (e < bestErr) { bestErr = e; best = c; }
        }
        if (bestErr > 0.03) for (const auto& seed : { std::make_pair (0.38, 1.05), std::make_pair (0.25, 0.95), std::make_pair (0.46, 1.03),
                                  std::make_pair (0.30, 1.30), std::make_pair (0.15, 1.05), std::make_pair (0.42, 0.80) })
        {
            double e = 0;
            const Pair c = fitPair (target, fs, fmax, { one, seedSection (fs, seed.first * fs, seed.second) }, e);
            if (e < bestErr) { bestErr = e; best = c; }
            if (bestErr < 0.03) break;
        }
    }
    if (bestErr > 0.25)   // fall back on the single-section search if it does better
    {
        const Coeffs c = design (mirror ? inverseOf (k) : k, f0, g, narrow, fs, shelfQ, slidingLow);
        if (finite (c) && stable (c) && fitError (c, h, fs, fmax) < bestErr) best = c;
    }
    if (mirror)
    {
        const Pair inv = invert (best);
        return usable (inv) ? inv : Pair (design (k, f0, gainDb, narrow, fs, shelfQ, slidingLow));
    }
    return best;
}

// 4th-order Butterworth low-pass, both sections fitted together
inline Pair lpfPair (double fc, double fs)
{
    const double w = 2 * pi * fc;
    const Pair start { lpfSection (fc, 0, fs), lpfSection (fc, 1, fs) };
    const Analog h0 { 0, 0, w * w, 1, w / 0.541196100146197, w * w }, h1 { 0, 0, w * w, 1, w / 1.306562964876377, w * w };
    auto target = [&] (double f) { return h0.mag2 (2 * pi * f) * h1.mag2 (2 * pi * f); };
    const double fmax = std::min (std::max (20000.0, 1.2 * fc), 0.45 * fs);
    double e0 = 0, e1 = 0;
    for (double f = 20; f <= fmax; f *= 1.04)
    {
        const double t = 10 * std::log10 (std::max (1e-12, target (f)));
        if (t >= -40) e0 = std::max (e0, std::abs (start.magDb (f, fs) - t));
    }
    const Pair p = fitPair (target, fs, fmax, start, e1);
    return e1 < e0 ? p : start;
}

// ---------------------------------------------------------------- filters
struct Biquad
{
    Coeffs c;
    double s1 = 0, s2 = 0;   // TDF2
    inline double tick (double x)
    {
        const double y = c.b0 * x + s1;
        s1 = c.b1 * x - c.a1 * y + s2;
        s2 = c.b2 * x - c.a2 * y;
        return y;
    }
    void reset() { s1 = s2 = 0; }
};

// Band with click-free coefficient changes: the old filter keeps running and is crossfaded out
// (about 20 ms at any sample rate). A change that arrives during a fade waits for its end, and
// only the latest one is kept: a fast knob turn or dense automation never restarts a fade halfway.
struct Band
{
    struct Filter
    {
        Biquad a, b;
        bool two = false;
        void set (const Pair& p) { a.c = p.a; b.c = p.b; const bool t = ! p.b.isIdentity(); if (t && ! two) b.reset(); two = t; }
        inline double tick (double x) { x = a.tick (x); return two ? b.tick (x) : x; }
        void reset() { a.reset(); b.reset(); }
    };
    Filter cur, old;
    Pair target, next;
    bool active = false, oldActive = false, nextOn = false, pending = false;
    int fadeLeft = 0, fadeLen = 1024;

    void prepare (double fs) { fadeLen = std::max (64, (int) std::lround (0.02 * fs)); reset(); }
    void setNow (const Pair& p, bool on) { target = on ? p : Pair {}; cur.set (target); active = on; fadeLeft = 0; pending = false; }
    void setTarget (const Pair& p, bool on)
    {
        if (on == active && (! on || p == target)) { pending = false; return; }
        if (fadeLeft > 0) { next = p; nextOn = on; pending = true; return; }
        start (p, on);
    }
    bool idle() const { return ! active && fadeLeft == 0; }
    inline double tick (double x)
    {
        const double yNew = active ? cur.tick (x) : x;
        if (fadeLeft == 0) return yNew;
        const double yOld = oldActive ? old.tick (x) : x;
        const double g = 0.5 - 0.5 * std::cos (pi * fadeLeft / fadeLen);   // 1 -> 0
        if (--fadeLeft == 0 && pending) { pending = false; start (next, nextOn); }
        return yNew + (yOld - yNew) * g;
    }
    void reset() { cur.reset(); old.reset(); fadeLeft = 0; if (pending) setNow (next, nextOn); }

private:
    void start (const Pair& p, bool on)
    {
        old = cur; oldActive = active;
        if (on && ! active) cur.reset();           // fresh start from identity
        target = on ? p : Pair {};
        cur.set (target);
        active = on;
        fadeLeft = fadeLen;
    }
};

// Loudness weighting of ITU-R BS.1770 (K curve: high shelf + low cut), at any sample rate
struct KWeight
{
    Biquad shelf, cut;
    void prepare (double fs)
    {
        {
            const double K = std::tan (pi * 1681.974450955533 / fs), Q = 0.7071752369554196;
            const double Vh = std::pow (10.0, 3.999843853973347 / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
            const double a0 = 1 + K / Q + K * K;
            shelf.c = { (Vh + Vb * K / Q + K * K) / a0, 2 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0 };
        }
        {
            const double K = std::tan (pi * 38.13547087602444 / fs), Q = 0.5003270373238773, a0 = 1 + K / Q + K * K;
            cut.c = { 1, -2, 1, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0 };
        }
        reset();
    }
    void reset() { shelf.reset(); cut.reset(); }
    inline double power (double x) { const double y = cut.tick (shelf.tick (x)); return y * y; }
};

// ---------------------------------------------------------------- Warm stage
// 4x oversampled output stage: a tube make-up amplifier (asymmetric soft curve, mostly 2nd
// harmonic, the 3rd coming in when driven, cf. the tube stage of a Massive Passive), then a soft
// slew-rate limiter (level and frequency dependent, like a slow output amplifier) that rounds off
// the top and the harmonics of the tube. Linear-phase half-band resamplers.
// Linear-phase half-band pair (Kaiser window, about -100 dB): the Warm path keeps the timing of
// every frequency, so it lines up with the clean path to the sample. The IIR version it replaces
// turned the top octave by more than 100 degrees at 44.1 kHz. Delay of an up + down round trip:
// C samples at the low rate.
template <int C>               // centre tap, odd; length 2 C + 1
struct HalfBand
{
    static constexpr int K = (C - 1) / 2, T = C + 1;      // T taps in the busy phase, the other phase is a pure delay
    double taps[T] {};
    double up[2 * T] {}, even[2 * T] {}, odd[2 * T] {};
    int pos = 0, posD = 0;

    HalfBand()
    {
        auto bessel = [] (double x) { double r = 1, t = 1; for (int k = 1; k < 40; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); r += t; } return r; };
        const double beta = 10.06;
        double sum = 0;
        for (int j = 0; j < T; ++j)
        {
            const double d = 2 * j - C, r = d / (C + 1.0);
            taps[j] = std::sin (0.5 * pi * d) / (pi * d) * bessel (beta * std::sqrt (1 - r * r)) / bessel (beta);
            sum += taps[j];
        }
        for (auto& t : taps) t *= 0.5 / sum;              // exact unity gain at DC
    }
    static inline double conv (const double* h, const double* x)
    {
        double a = 0, b = 0;
        for (int j = 0; j < T; j += 2) { a += h[j] * x[j]; b += h[j + 1] * x[j + 1]; }
        return a + b;
    }
    inline void upsample (double x, double& o0, double& o1)
    {
        pos = pos == 0 ? T - 1 : pos - 1;
        up[pos] = up[pos + T] = x;
        o0 = 2 * conv (taps, up + pos);
        o1 = up[pos + K];
    }
    inline double downsample (double i0, double i1)
    {
        posD = posD == 0 ? T - 1 : posD - 1;
        even[posD] = even[posD + T] = i0;
        const double y = conv (taps, even + posD) + 0.5 * odd[(posD + 1) + K];   // odd phase: not written yet for this step
        odd[posD] = odd[posD + T] = i1;
        return y;
    }
    void reset() { std::memset (up, 0, sizeof up); std::memset (even, 0, sizeof even); std::memset (odd, 0, sizeof odd); }
};

// fixed delay, for the paths that must stay in line with Warm
template <int N>
struct Delay
{
    double d[N] {}; int p = 0;
    inline double tick (double x) { const double y = d[p]; d[p] = x; if (++p == N) p = 0; return y; }
    void reset() { std::memset (d, 0, sizeof d); }
};

// Calibration: which digital level counts as the analogue 0 dBu (like the 0 VU choice of the
// Flavour MTC). The level does not move, only what the stage does. The control goes from one unit to
// the other:
//  - down to -18 the core, the tube and the inductor work harder dB for dB (Massive Passive side);
//  - below -18 their colour is dosed down, 2/3 at -21 and 1/3 at -24, while the slew limiter keeps
//    following the calibration: the round top of the museq, with a touch of the Massive left in
//    (the real museq adds next to no harmonics).
// At -24 the slew stage is the Warm mode of the hardware museq (0 dBFS = +18 dBu): speed limit at
// 8.5 kHz for +18 dBu, sharp knee, and a fixed gentle roll-off (-3 dB at 21 kHz), fitted on the
// "Warm Frequency Response" plot of the Elysia manual, p. 13, within about half a dB. At -18 and
// above the fixed roll-off is gone and the speed limit is twice as high or more.
// Heat = smoothed peak, 1.0 = 0 dBFS from -18 down.
inline const double* warmCalTable() { static const double t[5] = { -12, -15, -18, -21, -24 }; return t; }
constexpr int numWarmCal = 5, warmCalDefault = 2;

struct Warm
{
    static constexpr int C1 = 69, C2 = 13;                 // 2x stage: flat to 20 kHz at 44.1 kHz
    static constexpr int latency = C1 + (C2 + 1) / 2;      // 76 samples (1.7 ms at 44.1 kHz)
    HalfBand<C1> hb1; HalfBand<C2> hb2;
    double hold = 0;                                       // half a sample, to make the total an integer
    double y = 0, slewMax = 0.1, dcX = 0, dcY = 0, dcR = 0.9999;
    double drive = 1, driveT = 1;            // tube and inductor
    double slewDrive = 1, slewDriveT = 1;    // slew limiter
    double roll = 1, rollT = 1;              // fixed roll-off (1 = none)
    double colour = 1, colourT = 1;          // share of core, tube and inductor
    double heat = 0, heatDecay = 0.9999, driveSm = 0.999, fsOs = 192000, cal = -18;
    void setCal (double calDbfs, bool now = true)
    {
        if (! now && calDbfs == cal) return;
        cal = calDbfs;
        const double db = -18.0 - cal;
        slewDriveT = std::pow (10.0, db / 20.0);
        driveT = std::pow (10.0, std::min (db, 0.0) / 20.0);
        const double amount = std::clamp (db / 6.0, 0.0, 1.0);      // 0 at -18, 1 at -24
        rollT = 1;
        colourT = 1 - (2.0 / 3.0) * amount;                        // 1 at -18, 2/3 at -21, 1/3 at -24
        if (amount > 0)
        {
            const double c = 2 - std::cos (2 * pi * std::min (0.45, 21000.0 / amount / fsOs));
            rollT = 1 - (c - std::sqrt (c * c - 1));                // one pole, -3 dB at that frequency
        }
        if (now) { drive = driveT; slewDrive = slewDriveT; roll = rollT; colour = colourT; }
    }

    void prepare (double fs)
    {
        fsOs = 4 * fs;
        slewMax = 2 * pi * 17000.0 / fsOs;          // calibration -18: 17 kHz for a full-scale sine
        dcR = std::exp (-2 * pi * 1.0 / fs);       // well below the sub: -0.01 dB at 20 Hz
        driveSm = std::exp (-1.0 / (0.01 * fs));
        heatDecay = std::exp (-1.0 / (0.3 * fs));
        peakUp = 1 - std::exp (-1.0 / (0.0002 * fs));
        peakDown = std::exp (-1.0 / (0.3 * fs));
        envUp = 1 - std::exp (-1.0 / (0.08 * fs));
        envDown = 1 - std::exp (-1.0 / (0.4 * fs));
        reset();
    }
    void reset() { hb1.reset(); hb2.reset(); hold = 0; peak = 0; h3 = 0; invPeak2 = 0; y = 0; dcX = dcY = 0; heat = 0; env1 = env = 0; h2 = tubeH2; sag = 1; }

    // Colour of the output stage, scaled on the published figure of the mastering Massive Passive
    // (0.06 % at +4 dBu) and on recordings through the real unit (Sound On Sound, July 2010),
    // where the 3rd harmonic leads the 2nd and the colour stays present in quiet passages:
    //  - core: 3rd harmonic like the hysteresis of a transformer, whose loop shrinks with the
    //    signal: its share falls slowly with the level (power 0.4) instead of vanishing. Written as
    //    x + h3 (3 x - 4 x^3 / peak^2): on a sine it adds the 3rd harmonic and nothing else, no
    //    level change. Same at every frequency, so the sub is not singled out;
    //  - tube: a little 2nd harmonic (squared term), and a tanh that only rounds off far above 0 dBFS.
    // Memory: the bias and the supply follow the signal power over a fraction of a second. After
    // a loud passage the stage stays a little richer in 2nd harmonic and a few hundredths of a dB
    // lower, then recovers. The follower is slow (two poles) so it never ripples on a sub note.
    // Tube and memory act the same at every frequency: no transformer-style bass saturation.
    static constexpr double tubeH2 = 0.0035, tubeG = 0.11, memH2 = 0.5, memSag = 0.012, coreH3 = 0.0012;
    double peak = 0, peakUp = 0.2, peakDown = 0.9999, h3 = 0, invPeak2 = 0;
    double env1 = 0, env = 0, envUp = 0.001, envDown = 0.001, h2 = tubeH2, sag = 1;
    inline void follow (double x)
    {
        const double ax = std::abs (x);
        peak = ax > peak ? peak + (ax - peak) * peakUp : peak * peakDown;
        if (peak > 1e-6) { h3 = colour * coreH3 * std::exp (0.4 * std::log (peak)); invPeak2 = 1 / (peak * peak); }
        else h3 = 0;
        const double e = x * x;
        env1 += (e - env1) * envUp;
        env += (env1 - env) * (env1 > env ? envUp : envDown);
        const double m = env / (1 + 0.5 * env);        // bounded, even on a very hot signal
        h2 = colour * tubeH2 * (1 + memH2 * m);
        sag = 1 - colour * memSag * m;
    }
    inline double tube (double v) const
    {
        // the peak follower runs ahead of the oversampled signal, so v / peak stays within about 1;
        // the clamp only matters right after a sudden drop in level
        const double r2 = std::min (1.0, v * v * invPeak2);
        v += h3 * v * (3 - 4 * r2);
        const double u = sag * (v + h2 * v * v);
        return u + colour * (std::tanh (tubeG * u) / tubeG - u);
    }
    // straight up to the limit, then flat, with a short rounded knee (that of the hardware)
    static inline double clipStep (double u)
    {
        double z = u * u; z *= z; z *= z;
        return u / std::sqrt (std::sqrt (std::sqrt (1 + z)));
    }
    inline double shape (double x, double limit)
    {
        const double t = tube (x * drive) / drive;
        y += limit * clipStep (roll * (t - y) / limit);
        return y;
    }
    inline double tick (double x)
    {
        double a, b, s[4];
        drive = driveT + (drive - driveT) * driveSm;   // calibration changes glide
        slewDrive = slewDriveT + (slewDrive - slewDriveT) * driveSm;
        roll = rollT + (roll - rollT) * driveSm;
        colour = colourT + (colour - colourT) * driveSm;
        heat = std::max (std::abs (x) * drive, heat * heatDecay);
        follow (x * drive);
        hb1.upsample (x, a, b);
        hb2.upsample (a, s[0], s[1]);
        hb2.upsample (b, s[2], s[3]);
        for (auto& v : s) v = shape (v, slewMax / slewDrive);
        // hb2 runs twice per sample: up and down must see their steps in the same order
        const double o0 = hb2.downsample (s[0], s[1]);
        const double o1 = hb2.downsample (s[2], s[3]);
        double out = hb1.downsample (hold, o0);
        hold = o1;
        // remove the DC created by the asymmetric tube curve
        const double hp = out - dcX + dcR * dcY;
        dcX = out; dcY = hp;
        return hp;
    }
};

// Inductor saturation (Warm, Low and Bottom bands, boost side): the flux in an inductor is the
// integral of the voltage, so the lows drive the core harder than the mids. The boost signal of
// the band is integrated (leaky, reference 100 Hz: a 100 Hz sine gives a flux equal to its level),
// the flux goes through a sine curve with a small magnetising bias (after Airwindows Coils /
// Coils2: sin() saturation with an offset, MIT licence), then is differentiated back. In the
// linear zone the round trip is exact, so small boosts stay clean; big low boosts on a hot mix
// round off and thicken. Level and share follow the tube's side of the Warm calibration.
struct Inductor
{
    static constexpr double refHz = 100, satS = 7.0, bias = 0.02;
    double phi = 0, phiS = 0, r = 0.999, K = 0.01;
    void prepare (double fs) { K = 2 * pi * refHz / fs; r = std::exp (-2 * pi * 5.0 / fs); reset(); }
    void reset() { phi = phiS = 0; }
    static inline double sat (double p)
    {
        const double u = std::clamp (p / satS + bias, -0.5 * pi, 0.5 * pi);
        return satS * (std::sin (u) - std::sin (bias)) / std::cos (bias);
    }
    inline double tick (double x)
    {
        phi = r * phi + K * x;
        const double s = sat (phi);
        const double out = (s - r * phiS) / K;
        phiS = s;
        return out;
    }
};

// ---------------------------------------------------------------- engine
struct ChannelParams
{
    int gain[numBands] { gainZero, gainZero, gainZero, gainZero, gainZero };
    int freq[numBands] { freqDefault[0], freqDefault[1], freqDefault[2], freqDefault[3], freqDefault[4] };
    bool in[numBands] { true, true, true, true, true };
    bool sw[numBands] {};          // band 0/4: filter mode (resonant low/high cut), bands 1-3: narrow
    bool cut[numBands] {};         // CUT button: the band cuts instead of boosting
};

struct Params
{
    ChannelParams ch[2];
    bool link = true, ms = false, warm = false, gainMatch = false, bypass = false;
    int solo = -1;                 // band index or -1
    int tilt = tiltZero;           // tilt bar, same on both channels
    int warmCal = warmCalDefault;  // Warm calibration index (dBFS for 0 dBu)
    int hpf = 0;                   // infrasonic high-pass index, 0 = off
    int lpf = 0;                   // ultrasonic low-pass index, 0 = off
    double outDb = 0;
};

// Warm, component tolerances (ACM): on a real stereo unit the two channels never have exactly the
// same parts. Middle, Top and High get fixed offsets, half on each side: 1.2 to 1.8 % in frequency
// and up to 0.1 dB in gain between left and right, with alternating signs so the image does not
// lean. Low and Bottom stay identical (the sub stays centred). Always the same values: two
// bounces match. Without Warm the channels are strictly identical.
constexpr int acmFirst = 2, numAcm = numBands - acmFirst;
inline double acmFreq (int band, int ch, double f)
{
    static const double d[numAcm] = { 0.015, -0.012, 0.018 };
    return f * (1.0 + (ch == 0 ? 0.5 : -0.5) * d[band - acmFirst]);
}
inline double acmGain (int band, int ch, double g)
{
    static const double sgn[numAcm] = { -1, 1, -1 };
    return g + (ch == 0 ? 0.5 : -0.5) * sgn[band - acmFirst] * std::min (0.1, 0.04 * g);
}

// Exact coefficients for every knob position at one sample rate, computed once on a background
// thread and shared by all the instances of the plugin that run at that rate.
struct Tables
{
    Pair band[numBands][2][2][numFreq][numGain];          // [band][switch][cut]
    Pair warmLow[2][numFreq][numGain];                    // Low shelf with Warm: [cut]
    Pair acm[numAcm][2][2][2][numFreq][numGain];          // Middle, Top, High with Warm: [band][channel][switch][cut]
    Coeffs tilt[numTilt][numTiltSec];
    std::atomic<bool> ready { false }, warmReady { false };   // the clean curves come first

    static std::shared_ptr<Tables> get (double fs)
    {
        static std::mutex m;
        static std::map<double, std::weak_ptr<Tables>> all;
        const std::lock_guard<std::mutex> lock (m);
        if (auto t = all[fs].lock()) return t;
        std::shared_ptr<Tables> t (new Tables (fs));
        all[fs] = t;
        return t;
    }
    ~Tables() { stop.store (true); wait(); }
    void wait() { const std::lock_guard<std::mutex> lock (joinMutex); if (worker.joinable()) worker.join(); }

private:
    explicit Tables (double fs) { worker = std::thread ([this, fs] { build (fs); }); }

    void build (double fs);
    template <typename Dest>
    void row (Dest& boost, Dest& cut, Kind k, double f0, bool sw, double fs, double shelfQ, int acmBand = -1, int ch = 0)
    {
        const bool filter = (k == Kind::lowCut || k == Kind::highCut);
        for (int gi = 0; gi < numGain; ++gi)
        {
            const double g = (acmBand >= 0 && ! filter) ? acmGain (acmBand, ch, gainTable()[gi]) : gainTable()[gi];
            boost[gi] = designPair (k, f0, g, sw, fs, shelfQ, true, gi > 1 ? &boost[gi - 1] : nullptr);
            if (filter) { cut[gi] = boost[gi]; continue; }
            cut[gi] = k == Kind::bell ? designPair (k, f0, -g, sw, fs, shelfQ, true) : boost[gi].isIdentity() ? Pair {} : invert (boost[gi]);
            if (! usable (cut[gi])) cut[gi] = designPair (k, f0, -g, sw, fs, shelfQ, true);
        }
    }
    std::thread worker;
    std::mutex joinMutex;
    std::atomic<bool> stop { false };
};

class Engine
{
public:
    Engine() = default;

    // Precise coefficients for every step are computed on a worker thread (about 1 s at 44.1 kHz);
    // until they are ready, a fast matched design is used.
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        tables = Tables::get (fs);
        for (auto& c : par) for (auto& b : c) b.prepare (fs);
        for (auto& c : ser) for (auto& b : c) b.prepare (fs);
        for (auto& c : tiltB) for (auto& b : c) b.prepare (fs);
        for (auto& c : hpfB) for (auto& b : c) b.prepare (fs);
        for (auto& c : lpfB) for (auto& b : c) b.prepare (fs);
        for (int li = 0; li < numLpf; ++li)      // designed here, never on the audio thread
        {
            lpfCo[li] = (li > 0 && lpfTable()[li] < 0.46 * fs) ? lpfPair (lpfTable()[li], fs) : Pair {};
            if (! usable (lpfCo[li])) lpfCo[li] = Pair {};
        }
        for (auto& d : byD) d.reset();
        for (auto& d : eqD) d.reset();
        for (auto& k : kIn) k.prepare (fs);
        for (auto& k : kOut) k.prepare (fs);
        warmStep = bypassStep = 1.0 / (0.02 * fs);
        gmSm = std::exp (-1.0 / (0.2 * fs));
        for (auto& w : warm) w.prepare (fs);
        for (auto& c : ind) for (auto& d : c) d.prepare (fs);
        for (auto& s : soloF) s.prepare (fs);
        gmIn = gmOut = 1e-6; gmGain = 1; outGain = 1;
        gmCoef = std::exp (-1.0 / (2.5 * fs));
        smCoef = std::exp (-1.0 / (0.02 * fs));
        msStep = 1.0 / (0.005 * fs);
        first = true;
        apply (p);
    }

    // Before the first process() call the exact curves are designed on the spot, so a bounce that
    // starts right after prepare() already runs on them.
    void setParams (const Params& np)
    {
        p = np; apply (p);
    }
    void waitForTable() { if (tables) tables->wait(); }
    // constant, Warm on or off: switching it never moves the timing, and both paths line up exactly
    static constexpr int latency() { return Warm::latency; }
    float gainMatchDb() const { return (float) (20 * std::log10 (gmGain)); }
    // Warm heat, 1.0 = top of the sweet spot (+18 dBu equivalent); 0 when Warm is off
    float warmHeat() const { return p.warm ? (float) std::max (warm[0].heat, warm[1].heat) : 0.0f; }
    float levelIn (int c) const { return (float) meterIn[c]; }
    float levelOut (int c) const { return (float) meterOut[c]; }

    // overall response of a channel (parallel boosts, then series cuts/filters), for tests
    double responseDb (int channel, double f) const
    {
        const std::complex<double> z = std::polar (1.0, -2 * pi * f / fs);
        auto H = [&] (const Pair& p2) { return p2.response (z); };
        std::complex<double> hp = 1.0, hs = 1.0;
        for (int s = 0; s < 2; ++s)
            if (hpfB[channel][s].active) hs *= H (hpfB[channel][s].target);
        if (lpfB[channel][0].active) hs *= H (lpfB[channel][0].target);
        for (int b = 0; b < numBands; ++b)
        {
            if (par[channel][b].active) hp += H (par[channel][b].target) - 1.0;
            if (ser[channel][b].active) hs *= H (ser[channel][b].target);
        }
        for (int s = 0; s < numTiltSec; ++s)
            if (tiltB[channel][s].active) hs *= H (tiltB[channel][s].target);
        return 20 * std::log10 (std::abs (hp * hs));
    }

    static Kind kindFor (int band, bool sw)
    {
        if (band == 0) return sw ? Kind::lowCut : Kind::lowShelf;
        if (band == 4) return sw ? Kind::highCut : Kind::highShelf;
        return Kind::bell;
    }

    // dryL / dryR (optional): the untouched input, latency-aligned, used by Bypass. The processor
    // passes it when a phase-correction FIR runs before the engine, so Bypass stays truly clean.
    template <typename Sample>
    void process (Sample* L, Sample* R, int n, const Sample* dryL = nullptr, const Sample* dryR = nullptr)
    {
        const bool stereo = R != nullptr;
        bool bad = false;
        for (int i = 0; i < n; ++i)
        {
            const double inL = L[i], inR = stereo ? R[i] : 0.0;
            const double byL = byD[0].tick (dryL ? (double) dryL[i] : inL), byR = byD[1].tick ((stereo && dryR) ? (double) dryR[i] : inR);
            double a = inL, b = inR;

            if (p.bypass && ! bypassFading())
            {
                eqD[0].tick (inL); eqD[1].tick (inR);
                L[i] = (Sample) byL; if (stereo) R[i] = (Sample) byR;
                meter (byL, byR, byL, byR);
                continue;
            }

            // M/S switched during playback: 5 ms fade out, switch the matrix and clear the filters, fade in
            if (msPending)
            {
                msFade -= msStep;
                if (msFade <= 0)
                {
                    msFade = 0; msPending = false; useMs = p.ms;
                    for (auto& c : par) for (auto& bd : c) bd.reset();
                    for (auto& c : ser) for (auto& bd : c) bd.reset();
                    for (auto& c : tiltB) for (auto& bd : c) bd.reset();
                    for (auto& c : hpfB) for (auto& bd : c) bd.reset();
                    for (auto& c : lpfB) for (auto& bd : c) bd.reset();
                    for (auto& s : soloF) s.reset();
                    for (auto& c : ind) for (auto& d : c) d.reset();
                }
            }
            else if (msFade < 1) msFade = std::min (1.0, msFade + msStep);

            if (useMs && stereo) { a = 0.5 * (inL + inR); b = 0.5 * (inL - inR); }

            // infrasonic high-pass first: everything after it (EQ, mix, Warm) sees the cleaned signal
            for (int k = 0; k < 2; ++k)
            {
                if (! hpfB[0][k].idle()) a = hpfB[0][k].tick (a);
                if (stereo && ! hpfB[1][k].idle()) b = hpfB[1][k].tick (b);
            }

            // boosts are summed in parallel (overlapping bands add in amplitude, like the
            // parallel active band-passes of the reference unit) ...
            double wa = a, wb = b;
            for (int k = 0; k < numBands; ++k)
            {
                if (! par[0][k].idle()) wa += boostOut (0, k, par[0][k].tick (a) - a);
                else if (k < 2) ind[0][k].reset();
                if (stereo)
                {
                    if (! par[1][k].idle()) wb += boostOut (1, k, par[1][k].tick (b) - b);
                    else if (k < 2) ind[1][k].reset();
                }
            }
            // ... cuts and the resonant filters run in series (exact mirror of the boost, deep cuts stay deep)
            for (int k = 0; k < numBands; ++k)
            {
                if (! ser[0][k].idle()) wa = ser[0][k].tick (wa);
                if (stereo && ! ser[1][k].idle()) wb = ser[1][k].tick (wb);
            }
            // tilt bar: same curve on both channels, in series, before the output stage (Warm applies)
            for (int k = 0; k < numTiltSec; ++k)
            {
                if (! tiltB[0][k].idle()) wa = tiltB[0][k].tick (wa);
                if (stereo && ! tiltB[1][k].idle()) wb = tiltB[1][k].tick (wb);
            }
            // ultrasonic low-pass, end of the EQ
            if (! lpfB[0][0].idle()) wa = lpfB[0][0].tick (wa);
            if (stereo && ! lpfB[1][0].idle()) wb = lpfB[1][0].tick (wb);
            if (! soloF[0].idle()) wa = soloF[0].tick (wa);
            if (stereo && ! soloF[1].idle()) wb = soloF[1].tick (wb);

            double oL = wa, oR = wb;
            if (useMs && stereo) { oL = wa + wb; oR = wa - wb; }

            // Warm comes in and goes out over 20 ms, no click
            if (p.warm && warmPrime > 0) --warmPrime;              // let its delay lines fill first
            else warmMix = std::clamp (warmMix + (p.warm ? warmStep : -warmStep), 0.0, 1.0);
            const double preL = oL, preR = oR;
            oL = eqD[0].tick (oL); oR = eqD[1].tick (oR);
            if (warmMix > 0 || p.warm)
            {
                const double m = warmMix * warmMix * (3 - 2 * warmMix);
                oL += (warm[0].tick (preL) - oL) * m;
                if (stereo) oR += (warm[1].tick (preR) - oR) * m;
            }

            // gain match: compares the loudness (BS.1770 K weighting, 2.5 s) before and after the
            // EQ. Measured all the time, so it is already right when the button is pressed.
            if (soloF[0].idle() && soloF[1].idle())
            {
                gmIn = gmCoef * gmIn + (1 - gmCoef) * (kIn[0].power (inL) + (stereo ? kIn[1].power (inR) : 0.0));
                gmOut = gmCoef * gmOut + (1 - gmCoef) * (kOut[0].power (oL) + (stereo ? kOut[1].power (oR) : 0.0));
            }
            {
                double target = gmGain;                   // silence: hold
                if (! p.gainMatch) target = 1;
                else if (gmIn > 1e-8 && gmOut > 1e-8) target = std::clamp (std::sqrt (gmIn / gmOut), 0.25, 4.0);
                gmGain = target + (gmGain - target) * gmSm;
            }

            outGain = outT + (outGain - outT) * smCoef;
            const double g = outGain * gmGain * msFade;
            if (std::abs (g - 1.0) > 1e-9) { oL *= g; oR *= g; }

            // safety: a NaN / inf (broken upstream plugin) must not latch the filters: mute and reset
            if (! std::isfinite (oL) || ! std::isfinite (oR)) { oL = oR = 0; bad = true; }

            if (bypassMix > 0)   // short crossfade when toggling bypass
            {
                const double t = bypassMix * bypassMix * (3 - 2 * bypassMix);
                oL = oL * (1 - t) + byL * t; oR = oR * (1 - t) + byR * t;
            }
            bypassMix = std::clamp (bypassMix + (p.bypass ? bypassStep : -bypassStep), 0.0, 1.0);

            L[i] = (Sample) oL;
            if (stereo) R[i] = (Sample) oR;
            meter (inL, inR, oL, oR);
        }
        first = false;
        if (bad) resetStates();
    }

private:
    bool bypassFading() const { return bypassMix < 1.0; }

    // boost signal of a band; with Warm, the Low and Bottom bands go through the inductor
    inline double boostOut (int c, int k, double d)
    {
        if (warmMix <= 0 || k >= 2) return d;
        const double dr = warm[c].drive;
        return d + (ind[c][k].tick (d * dr) / dr - d) * warmMix * warm[c].colour;
    }

    void resetStates()
    {
        for (auto& c : par) for (auto& b : c) b.reset();
        for (auto& c : ser) for (auto& b : c) b.reset();
        for (auto& c : tiltB) for (auto& b : c) b.reset();
        for (auto& c : hpfB) for (auto& b : c) b.reset();
        for (auto& c : lpfB) for (auto& b : c) b.reset();
        for (auto& w : warm) w.reset();
        for (auto& d : eqD) d.reset();
        for (auto& c : ind) for (auto& d : c) d.reset();
        for (auto& s : soloF) s.reset();
        for (auto& k : kIn) k.reset();
        for (auto& k : kOut) k.reset();
        gmIn = gmOut = 1e-6; gmGain = 1;
        for (auto& m : meterIn) m = 0;
        for (auto& m : meterOut) m = 0;
    }

    void meter (double il, double ir, double ol, double orr)
    {
        const double d = 0.9995;
        meterIn[0] = std::max (std::abs (il), meterIn[0] * d);
        meterIn[1] = std::max (std::abs (ir), meterIn[1] * d);
        meterOut[0] = std::max (std::abs (ol), meterOut[0] * d);
        meterOut[1] = std::max (std::abs (orr), meterOut[1] * d);
    }

    void apply (const Params& q)
    {
        const bool ready = tables != nullptr && tables->ready.load();
        if (first) { useMs = q.ms; msPending = false; msFade = 1; }
        else if (q.ms != useMs) msPending = true;          // switched in process(), under a short fade
        else if (msPending) msPending = false;             // toggled back before the fade ended
        if (first) { warmMix = q.warm ? 1.0 : 0.0; warmPrime = 0; }
        else if (q.warm && ! warmWas && warmMix <= 0)            // Warm comes on: start from a clean state
        {
            for (auto& w : warm) w.reset();
            for (auto& c : ind) for (auto& d : c) d.reset();
            warmPrime = 2 * Warm::latency;
        }
        warmWas = q.warm;
        {
            const Pair& co = lpfCo[std::clamp (q.lpf, 0, numLpf - 1)];
            for (auto& c : lpfB) put (c[0], co, ! co.isIdentity());
        }
        {
            const int hi = std::clamp (q.hpf, 0, numHpf - 1);
            for (int s = 0; s < 2; ++s)
            {
                Coeffs co = hi > 0 ? hpfSection (hpfTable()[hi], s, fs) : Coeffs {};
                if (! finite (co) || ! stable (co)) co = Coeffs {};
                const bool on = ! co.isIdentity();
                for (int c = 0; c < 2; ++c)
                {
                    auto& bd = hpfB[c][s];
                    put (bd, co, on);
                }
            }
        }
        {
            const int ti = std::clamp (q.tilt, 0, numTilt - 1);
            for (int s = 0; s < numTiltSec; ++s)
            {
                Coeffs co {};
                if (ti != tiltZero)
                    co = ready ? tables->tilt[ti][s]
                       : first ? design (Kind::highShelf, tiltFreqs()[s], tiltDb (ti) * tiltWeights()[s], false, fs, tiltShelfQ)
                       : fastDesign (Kind::highShelf, tiltFreqs()[s], tiltDb (ti) * tiltWeights()[s], false, tiltShelfQ);
                if (! finite (co) || ! stable (co)) co = Coeffs {};
                const bool on = ! co.isIdentity();
                for (int c = 0; c < 2; ++c)
                {
                    auto& bd = tiltB[c][s];
                    put (bd, co, on);
                }
            }
        }
        for (int c = 0; c < 2; ++c)
        {
            const auto& cp = q.link ? q.ch[0] : q.ch[c];
            for (int b = 0; b < numBands; ++b)
            {
                const int gi = std::clamp (cp.gain[b], 0, numGain - 1), fi = std::clamp (cp.freq[b], 0, numFreq - 1);
                const double f = freqTable (b)[fi];
                const Kind k = kindFor (b, cp.sw[b]);
                const bool filter = (k == Kind::lowCut || k == Kind::highCut);
                const bool cut = cp.cut[b] && ! filter;
                const double g = cut ? -gainTable()[gi] : gainTable()[gi];
                const bool needs = cp.in[b] && (filter || g != 0);
                const bool warmShelf = q.warm && (k == Kind::lowShelf || k == Kind::highShelf);
                Pair co {};
                if (needs)
                {
                    const int sw = cp.sw[b] ? 1 : 0, ct = cut ? 1 : 0;
                    const bool acm = q.warm && b >= acmFirst;
                    const double mag = gainTable()[gi], fa = acm ? acmFreq (b, c, f) : f;
                    const double ga = (acm && ! filter) ? (cut ? -1 : 1) * acmGain (b, c, mag) : g;
                    const double sq = warmShelf ? shelfQWarm : shelfQClean;
                    if ((acm || warmShelf) ? (ready && tables->warmReady.load()) : ready) co = acm ? tables->acm[b - acmFirst][c][sw][ct][fi][gi]
                                  : warmShelf ? tables->warmLow[ct][fi][gi] : tables->band[b][sw][ct][fi][gi];
                    else if (first) co = designPair (k, fa, ga, cp.sw[b], fs, sq, true);
                    else co = fastDesign (k, fa, ga, cp.sw[b], sq, true);
                }
                if (! usable (co)) co = Pair {};   // safety net: never let a bad section reach the audio
                const bool on = needs && ! co.isIdentity();
                const bool inSeries = filter || cut;
                auto& toOn = inSeries ? ser[c][b] : par[c][b];
                auto& toOff = inSeries ? par[c][b] : ser[c][b];
                put (toOn, co, on);
                put (toOff, Pair {}, false);   // fades out when the band changes side
            }
        }
        // solo: band-pass listen around the soloed band
        for (int c = 0; c < 2; ++c)
        {
            if (q.solo < 0 || q.solo >= numBands) { put (soloF[c], Pair {}, false); continue; }
            const auto& cp = q.link ? q.ch[0] : q.ch[c];      // each channel listens at its own frequency
            const double f = freqTable (q.solo)[std::clamp (cp.freq[q.solo], 0, numFreq - 1)];
            Coeffs bp;
            const double w = 2 * pi * f;
            if (q.solo == 0)      bp = matchAnalog ({ 0, 0, w * w, 1, w / 0.7071, w * w }, fs, 2 * pi * std::min (f, 0.42 * fs));   // lows below f
            else if (q.solo == 4) bp = matchAnalog ({ 1, 0, 0, 1, w / 0.7071, w * w }, fs, 2 * pi * std::min (f, 0.42 * fs));       // highs above f
            else
            {
                const double Q = cp.sw[q.solo] ? 2.2 : 0.8;
                bp = matchAnalog ({ 0, w / Q, 0, 1, w / Q, w * w }, fs, 2 * pi * std::min (f, 0.42 * fs));
            }
            put (soloF[c], bp, true);
        }
        for (auto& w : warm) w.setCal (warmCalTable()[std::clamp (q.warmCal, 0, numWarmCal - 1)], first);
        outT = std::pow (10.0, q.outDb / 20.0);
        if (first) { outGain = outT; bypassMix = q.bypass ? 1.0 : 0.0; }
    }

    void put (Band& b, const Pair& p2, bool on) { if (first) b.setNow (p2, on); else b.setTarget (p2, on); }

    Coeffs fastDesign (Kind k, double f, double g, bool narrow, double shelfQ = 0.62, bool slidingLow = false) const
    {
        if (slidingLow && k == Kind::lowShelf) f = lowShelfCorner (f, g);
        if ((k == Kind::bell || k == Kind::lowShelf || k == Kind::highShelf) && g == 0) return {};
        if (k == Kind::highCut && f >= 0.49 * fs && g <= 0) return {};
        const bool mirror = (k == Kind::bell || k == Kind::lowShelf || k == Kind::highShelf) && g < 0;
        const Coeffs c = matchAnalog (analogFor (mirror ? inverseOf (k) : k, f, mirror ? -g : g, narrow, shelfQ), fs, 2 * pi * std::min (f, 0.42 * fs));
        if (mirror) { const Coeffs inv = invert (c); if (stable (inv)) return inv; }
        return mirror ? matchAnalog (analogFor (k, f, g, narrow, shelfQ), fs, 2 * pi * std::min (f, 0.42 * fs)) : c;
    }

    std::shared_ptr<Tables> tables;
    double fs = 48000;
    Params p;
    Band par[2][numBands], ser[2][numBands], tiltB[2][numTiltSec], hpfB[2][2], lpfB[2][1];
    Pair lpfCo[numLpf];
    Band soloF[2];
    KWeight kIn[2], kOut[2];
    Warm warm[2];
    Delay<Warm::latency> byD[2], eqD[2];
    Inductor ind[2][2];            // [channel][Low/Bottom]
    bool useMs = false, first = true, msPending = false;
    double msFade = 1, msStep = 0.004;
    double gmIn = 1e-6, gmOut = 1e-6, gmGain = 1, gmCoef = 0.9999, gmSm = 0.9999;
    bool warmWas = false;
    int warmPrime = 0;
    double warmMix = 0, warmStep = 0.001, bypassStep = 0.001;
    double outGain = 1, outT = 1, smCoef = 0.999, bypassMix = 0;
    double meterIn[2] {}, meterOut[2] {};
};

inline void Tables::build (double fs)
{
    for (int ti = 0; ti < numTilt && ! stop.load(); ++ti)
        for (int s = 0; s < numTiltSec; ++s)
            tilt[ti][s] = design (Kind::highShelf, tiltFreqs()[s], tiltDb (ti) * tiltWeights()[s], false, fs, tiltShelfQ);
    for (int b = 0; b < numBands; ++b)
        for (int sw = 0; sw < 2; ++sw)
            for (int fi = 0; fi < numFreq && ! stop.load(); ++fi)
                row (band[b][sw][0][fi], band[b][sw][1][fi], Engine::kindFor (b, sw != 0), freqTable (b)[fi], sw != 0, fs, shelfQClean);
    if (! stop.load()) ready.store (true);
    for (int fi = 0; fi < numFreq && ! stop.load(); ++fi)
        row (warmLow[0][fi], warmLow[1][fi], Kind::lowShelf, freqTable (0)[fi], false, fs, shelfQWarm);
    for (int b = acmFirst; b < numBands; ++b)
        for (int c = 0; c < 2; ++c)
            for (int sw = 0; sw < 2; ++sw)
                for (int fi = 0; fi < numFreq && ! stop.load(); ++fi)
                    row (acm[b - acmFirst][c][sw][0][fi], acm[b - acmFirst][c][sw][1][fi], Engine::kindFor (b, sw != 0),
                         acmFreq (b, c, freqTable (b)[fi]), sw != 0, fs, shelfQWarm, b, c);
    if (! stop.load()) warmReady.store (true);
}
} // namespace deq
