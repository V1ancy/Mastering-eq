// Mastering EQ - DSP engine (no JUCE dependency, testable on its own).
//
// Five stepped bands per channel (Low shelf/cut, Bottom, Middle, Top bells, High shelf/cut),
// two channels (L/R or M/S), a linear tilt bar with flat edges, optional Warm mode (passive-EQ character: tube output stage
// + slew limiting, 4x oversampled, inductor saturation in the low bands, a soft overshoot on the shelves), gain match and output.
//
// Filters: analog prototypes turned into digital biquads by magnitude matching
// (poles by matched-z, numerator fitted on |H|^2 at DC, Nyquist and a third point), so the
// curves keep their analog shape up to Nyquist with no cramping (high shelf up to 35 kHz).
// Bells use a proportional Q: wide at small gains, tighter as the gain grows.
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

enum class Kind { lowShelf, highShelf, bell, lowCut, highCut };

// Q of the bells: proportional to the gain, the tightening starts above ~3 dB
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

inline Analog analogFor (Kind k, double f0, double gainDb, bool narrow, double shelfQ = 0.62, bool slidingLow = false)
{
    if (slidingLow && k == Kind::lowShelf) f0 = lowShelfCorner (f0, gainDb);
    const double w = 2 * pi * f0;
    const double A = std::pow (10.0, gainDb / 40.0), sA = std::sqrt (A);
    switch (k)
    {
        case Kind::bell:      { const double Q = bellQ (gainDb, narrow); return { 1, A * w / Q, w * w, 1, w / (A * Q), w * w }; }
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
    // the proportional Q follows |gain|, so the boost prototype with the same Q is the exact mirror
    const Analog h = analogFor (k, f0, g, narrow, shelfQ, slidingLow);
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

// band with click-free coefficient changes: the old filter keeps running and is crossfaded out
struct Band
{
    Biquad cur, old;
    int fadeLeft = 0;
    static constexpr int fadeLen = 1024;
    bool active = false, oldActive = false;

    void setTarget (const Coeffs& c, bool on)
    {
        if (on == active && (! on || c == cur.c)) return;
        old = cur; oldActive = active;
        if (on && ! active) cur.reset();           // fresh start from identity
        cur.c = on ? c : Coeffs {};
        active = on;
        fadeLeft = fadeLen;
    }
    bool idle() const { return ! active && fadeLeft == 0; }
    inline double tick (double x)
    {
        const double yNew = active ? cur.tick (x) : x;
        if (fadeLeft == 0) return yNew;
        const double yOld = oldActive ? old.tick (x) : x;
        const double t = (double) fadeLeft / fadeLen;   // 1 -> 0
        --fadeLeft;
        const double g = 0.5 - 0.5 * std::cos (pi * t);
        return yNew + (yOld - yNew) * g;
    }
    void reset() { cur.reset(); old.reset(); fadeLeft = 0; }
};

// ---------------------------------------------------------------- Warm stage
// 4x oversampled output stage: a tube make-up amplifier (asymmetric soft curve, mostly 2nd
// harmonic, the 3rd coming in when driven, cf. the tube stage of a Massive Passive), then a soft
// slew-rate limiter (level and frequency dependent, like a slow output amplifier) that rounds off
// the top and the harmonics of the tube. Half-band IIR (allpass polyphase) resamplers.
struct HalfBand   // 2x up/down with two allpass chains (elliptic, ~-90 dB stopband)
{
    static constexpr int n = 4;
    double ca[n] = { 0.03583278843106211, 0.2720401433964576, 0.5720571972357003, 0.827124761997324 };
    double cb[n] = { 0.1340901419430669, 0.4243248712718685, 0.7062921421386394, 0.9415030941737551 };
    double xa[n] {}, ya[n] {}, xb[n] {}, yb[n] {};
    double prevB = 0;

    static inline double ap (double x, double c, double& xm, double& ym)
    {
        const double y = c * (x - ym) + xm;
        xm = x; ym = y;
        return y;
    }
    inline double chainA (double x) { for (int i = 0; i < n; ++i) x = ap (x, ca[i], xa[i], ya[i]); return x; }
    inline double chainB (double x) { for (int i = 0; i < n; ++i) x = ap (x, cb[i], xb[i], yb[i]); return x; }

    // upsample: one input -> two outputs
    inline void up (double x, double& o0, double& o1) { o0 = chainA (x); o1 = chainB (x); }
    // downsample: two inputs -> one output
    inline double down (double i0, double i1)
    {
        const double y = 0.5 * (chainA (i0) + prevB);
        prevB = chainB (i1);
        return y;
    }
    void reset() { std::memset (xa, 0, sizeof xa); std::memset (ya, 0, sizeof ya); std::memset (xb, 0, sizeof xb); std::memset (yb, 0, sizeof yb); prevB = 0; }
};

// Calibration: which digital level counts as the analogue 0 dBu (like the 0 VU choice of the
// Flavour MTC). The stage is driven by (-18 - cal) dB and given back the same amount, so the
// level does not move, only how hard the stage works. Heat = smoothed peak of the drive,
// 1.0 = +18 dBu equivalent, where the slew limit reaches 8 kHz.
inline const double* warmCalTable() { static const double t[5] = { -12, -15, -18, -21, -24 }; return t; }
constexpr int numWarmCal = 5, warmCalDefault = 2;

struct Warm
{
    HalfBand up1, up2, dn1, dn2;
    double y = 0, slewMax = 0.1, dcX = 0, dcY = 0, dcR = 0.9999;
    double drive = 1, heat = 0, heatDecay = 0.9999;
    void setCal (double calDbfs) { drive = std::pow (10.0, (-18.0 - calDbfs) / 20.0); }

    void prepare (double fs)
    {
        // calibration: -18 dBFS = 0 dBu. At 0 dBFS (+18 dBu) the slew limit is reached around
        // 8 kHz (lighter than the 6 kHz of the reference unit: the tube stage now brings the
        // colour, the slew limiter only rounds off what it adds).
        const double fsOs = 4 * fs;
        slewMax = 2 * pi * 8000.0 / fsOs;          // max step per oversampled sample for a full-scale sine
        dcR = std::exp (-2 * pi * 4.0 / fs);
        heatDecay = std::exp (-1.0 / (0.3 * fs));
        reset();
    }
    void reset() { up1.reset(); up2.reset(); dn1.reset(); dn2.reset(); y = 0; dcX = dcY = 0; heat = 0; }

    // tube make-up stage: the squared term makes the curve asymmetric (2nd harmonic, under 0.1 %
    // at 0 dBu, rising with level), the tanh brings the 3rd and a soft ceiling when driven
    static constexpr double tubeH2 = 0.014, tubeG = 0.3;
    static inline double tube (double v)
    {
        const double u = v + tubeH2 * v * v;
        return std::tanh (tubeG * u) / tubeG;
    }
    inline double shape (double x)
    {
        const double t = tube (x);
        // soft slew limiter after the tube: rounds off the fast edges and the tube's harmonics
        const double d = t - y;
        y += slewMax * std::tanh (d / slewMax);
        return y;
    }
    inline double tick (double x)
    {
        double a, b, s[4];
        x *= drive;
        heat = std::max (std::abs (x), heat * heatDecay);
        up1.up (x, a, b);
        up2.up (a, s[0], s[1]);
        up2.up (b, s[2], s[3]);
        for (auto& v : s) v = shape (v);
        const double o0 = dn2.down (s[0], s[1]);
        const double o1 = dn2.down (s[2], s[3]);
        double out = dn1.down (o0, o1);
        // remove the DC created by the asymmetric tube curve
        const double hp = out - dcX + dcR * dcY;
        dcX = out; dcY = hp;
        return hp / drive;
    }
};

// Inductor saturation (Warm, Low and Bottom bands, boost side): the flux in an inductor is the
// integral of the voltage, so the lows drive the core harder than the mids. The boost signal of
// the band is integrated (leaky, reference 100 Hz: a 100 Hz sine gives a flux equal to its level),
// the flux goes through a sine curve with a small magnetising bias (after Airwindows Coils /
// Coils2: sin() saturation with an offset, MIT licence), then is differentiated back. In the
// linear zone the round trip is exact, so small boosts stay clean; big low boosts on a hot mix
// round off and thicken. Levels follow the Warm calibration (0 dBu = drive 1).
struct Inductor
{
    static constexpr double refHz = 100, satS = 3.0, bias = 0.02;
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

class Engine
{
public:
    ~Engine() { stopWorker(); }

    // Precise coefficients for every step are computed on a worker thread (about 1 s at 44.1 kHz);
    // until they are ready, a fast matched design is used.
    void prepare (double sampleRate)
    {
        stopWorker();
        fs = sampleRate;
        tableReady.store (false);
        worker = std::thread ([this, sr = sampleRate]
        {
            for (int b = 0; b < numBands && ! stopFlag.load(); ++b)
                for (int v = 0; v < 4; ++v)
                {
                    const bool sw = v & 1, cut = v & 2;
                    const Kind k = kindFor (b, sw);
                    const bool filter = (k == Kind::lowCut || k == Kind::highCut);
                    for (int fi = 0; fi < numFreq; ++fi)
                        for (int gi = 0; gi < numGain; ++gi)
                        {
                            const double g = gainTable()[gi];
                            table[b][v][fi][gi] = design (k, freqTable (b)[fi], (cut && ! filter) ? -g : g, sw, sr, shelfQClean, true);
                        }
                }
            // Warm shelves (Low and High in shelf mode): same curves with the passive overshoot
            for (int s = 0; s < 2 && ! stopFlag.load(); ++s)
                for (int cut = 0; cut < 2; ++cut)
                    for (int fi = 0; fi < numFreq; ++fi)
                        for (int gi = 0; gi < numGain; ++gi)
                        {
                            const int b = s == 0 ? 0 : 4;
                            const double g = gainTable()[gi];
                            warmShelfTable[s][cut][fi][gi] = design (kindFor (b, false), freqTable (b)[fi], cut ? -g : g, false, sr, shelfQWarm, true);
                        }
            for (int ti = 0; ti < numTilt && ! stopFlag.load(); ++ti)
                for (int s = 0; s < numTiltSec; ++s)
                    tiltTable[ti][s] = design (Kind::highShelf, tiltFreqs()[s], tiltDb (ti) * tiltWeights()[s], false, sr, tiltShelfQ);
            if (! stopFlag.load()) tableReady.store (true);
        });
        for (auto& c : par) for (auto& b : c) b.reset();
        for (auto& c : ser) for (auto& b : c) b.reset();
        for (auto& c : tiltB) for (auto& b : c) b.reset();
        for (auto& c : hpfB) for (auto& b : c) b.reset();
        for (auto& c : lpfB) for (auto& b : c) b.reset();
        lpfIdx = -1;
        for (auto& w : warm) w.prepare (fs);
        for (auto& c : ind) for (auto& d : c) d.prepare (fs);
        for (auto& s : soloF) s.reset();
        gmIn = gmOut = 1e-6; gmGain = 1; outGain = 1;
        gmCoef = std::exp (-1.0 / (2.5 * fs));
        smCoef = std::exp (-1.0 / (0.02 * fs));
        msStep = 1.0 / (0.005 * fs);
        first = true;
        apply (p);
    }

    void setParams (const Params& np)
    {
        p = np; apply (p);
    }
    void waitForTable() { if (worker.joinable()) worker.join(); }
    int latency() const { return 0; }   // the IIR oversampler adds only phase shift, no fixed delay
    float gainMatchDb() const { return (float) (20 * std::log10 (gmGain)); }
    // Warm heat, 1.0 = top of the sweet spot (+18 dBu equivalent); 0 when Warm is off
    float warmHeat() const { return p.warm ? (float) std::max (warm[0].heat, warm[1].heat) : 0.0f; }
    float levelIn (int c) const { return (float) meterIn[c]; }
    float levelOut (int c) const { return (float) meterOut[c]; }

    // overall response of a channel (parallel boosts, then series cuts/filters), for tests
    double responseDb (int channel, double f) const
    {
        const std::complex<double> z = std::polar (1.0, -2 * pi * f / fs);
        auto H = [&] (const Coeffs& c) { return (c.b0 + c.b1 * z + c.b2 * z * z) / (1.0 + c.a1 * z + c.a2 * z * z); };
        std::complex<double> hp = 1.0, hs = 1.0;
        for (int s = 0; s < 2; ++s)
            if (hpfB[channel][s].active) hs *= H (hpfB[channel][s].cur.c);
        for (int s = 0; s < 2; ++s)
            if (lpfB[channel][s].active) hs *= H (lpfB[channel][s].cur.c);
        for (int b = 0; b < numBands; ++b)
        {
            if (par[channel][b].active) hp += H (par[channel][b].cur.c) - 1.0;
            if (ser[channel][b].active) hs *= H (ser[channel][b].cur.c);
        }
        for (int s = 0; s < numTiltSec; ++s)
            if (tiltB[channel][s].active) hs *= H (tiltB[channel][s].cur.c);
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
    void process (float* L, float* R, int n, const float* dryL = nullptr, const float* dryR = nullptr)
    {
        const bool stereo = R != nullptr;
        bool bad = false;
        for (int i = 0; i < n; ++i)
        {
            const double inL = L[i], inR = stereo ? R[i] : 0.0;
            const double byL = dryL ? dryL[i] : inL, byR = (stereo && dryR) ? dryR[i] : inR;
            double a = inL, b = inR;

            if (p.bypass && ! bypassFading())
            {
                L[i] = (float) byL; if (stereo) R[i] = (float) byR;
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
            for (int k = 0; k < 2; ++k)
            {
                if (! lpfB[0][k].idle()) wa = lpfB[0][k].tick (wa);
                if (stereo && ! lpfB[1][k].idle()) wb = lpfB[1][k].tick (wb);
            }
            if (p.solo >= 0)
            {
                wa = soloF[0].tick (wa);
                if (stereo) wb = soloF[1].tick (wb);
            }

            double oL = wa, oR = wb;
            if (useMs && stereo) { oL = wa + wb; oR = wa - wb; }

            if (p.warm)
            {
                oL = warm[0].tick (oL);
                if (stereo) oR = warm[1].tick (oR);
            }

            // gain match: slow RMS follower, compensates the loudness change of the EQ
            if (p.gainMatch && p.solo < 0)
            {
                gmIn = gmCoef * gmIn + (1 - gmCoef) * (inL * inL + inR * inR);
                gmOut = gmCoef * gmOut + (1 - gmCoef) * (oL * oL + oR * oR);
                if (gmIn > 1e-9 && gmOut > 1e-9)
                {
                    const double target = std::clamp (std::sqrt (gmIn / gmOut), 0.25, 4.0);
                    gmGain = target + (gmGain - target) * 0.9999;
                }
            }
            else if (! p.gainMatch) gmGain = 1 + (gmGain - 1) * 0.999;

            outGain = outT + (outGain - outT) * smCoef;
            const double g = outGain * gmGain * msFade;
            if (std::abs (g - 1.0) > 1e-9) { oL *= g; oR *= g; }

            // safety: a NaN / inf (broken upstream plugin) must not latch the filters: mute and reset
            if (! std::isfinite (oL) || ! std::isfinite (oR)) { oL = oR = 0; bad = true; }

            if (bypassMix > 0)   // short crossfade when toggling bypass
            {
                const double t = bypassMix;
                oL = oL * (1 - t) + byL * t; oR = oR * (1 - t) + byR * t;
            }
            bypassMix = std::clamp (bypassMix + (p.bypass ? 1.0 : -1.0) / 512.0, 0.0, 1.0);

            L[i] = (float) oL;
            if (stereo) R[i] = (float) oR;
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
        if (! p.warm || k >= 2) return d;
        const double dr = warm[c].drive;
        return ind[c][k].tick (d * dr) / dr;
    }

    void resetStates()
    {
        for (auto& c : par) for (auto& b : c) b.reset();
        for (auto& c : ser) for (auto& b : c) b.reset();
        for (auto& c : tiltB) for (auto& b : c) b.reset();
        for (auto& c : hpfB) for (auto& b : c) b.reset();
        for (auto& c : lpfB) for (auto& b : c) b.reset();
        for (auto& w : warm) w.reset();
        for (auto& c : ind) for (auto& d : c) d.reset();
        for (auto& s : soloF) s.reset();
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
        if (first) { useMs = q.ms; msPending = false; msFade = 1; }
        else if (q.ms != useMs) msPending = true;          // switched in process(), under a short fade
        else if (msPending) msPending = false;             // toggled back before the fade ended
        if (q.warm && ! warmWas) for (auto& c : ind) for (auto& d : c) d.reset();   // fresh flux when Warm comes on
        warmWas = q.warm;
        {
            const int li = std::clamp (q.lpf, 0, numLpf - 1);
            if (li != lpfIdx)   // the fit near Nyquist is not free: only when the setting changes
            {
                lpfIdx = li;
                for (int s = 0; s < 2; ++s)
                {
                    lpfCo[s] = (li > 0 && lpfTable()[li] < 0.46 * fs) ? lpfSection (lpfTable()[li], s, fs) : Coeffs {};
                    if (! finite (lpfCo[s]) || ! stable (lpfCo[s])) lpfCo[s] = Coeffs {};
                }
            }
            for (int s = 0; s < 2; ++s)
            {
                const bool on = ! lpfCo[s].isIdentity();
                for (int c = 0; c < 2; ++c)
                {
                    auto& bd = lpfB[c][s];
                    if (first) { bd.cur.c = on ? lpfCo[s] : Coeffs {}; bd.active = on; bd.fadeLeft = 0; }
                    else bd.setTarget (lpfCo[s], on);
                }
            }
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
                    if (first) { bd.cur.c = on ? co : Coeffs {}; bd.active = on; bd.fadeLeft = 0; }
                    else bd.setTarget (co, on);
                }
            }
        }
        {
            const int ti = std::clamp (q.tilt, 0, numTilt - 1);
            for (int s = 0; s < numTiltSec; ++s)
            {
                Coeffs co {};
                if (ti != tiltZero)
                    co = tableReady.load() ? tiltTable[ti][s] : fastDesign (Kind::highShelf, tiltFreqs()[s], tiltDb (ti) * tiltWeights()[s], false, tiltShelfQ);
                if (! finite (co) || ! stable (co)) co = Coeffs {};
                const bool on = ! co.isIdentity();
                for (int c = 0; c < 2; ++c)
                {
                    auto& bd = tiltB[c][s];
                    if (first) { bd.cur.c = on ? co : Coeffs {}; bd.active = on; bd.fadeLeft = 0; }
                    else bd.setTarget (co, on);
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
                Coeffs co {};
                if (needs)
                {
                    if (tableReady.load()) co = warmShelf ? warmShelfTable[b == 0 ? 0 : 1][cut ? 1 : 0][fi][gi]
                                                          : table[b][(cp.sw[b] ? 1 : 0) + (cp.cut[b] ? 2 : 0)][fi][gi];
                    else co = fastDesign (k, f, g, cp.sw[b], warmShelf ? shelfQWarm : shelfQClean, true);
                }
                if (! finite (co) || ! stable (co)) co = Coeffs {};   // safety net: never let a bad section reach the audio
                const bool on = needs && ! co.isIdentity();
                const bool inSeries = filter || cut;
                auto& toOn = inSeries ? ser[c][b] : par[c][b];
                auto& toOff = inSeries ? par[c][b] : ser[c][b];
                if (first)
                {
                    toOn.cur.c = on ? co : Coeffs {}; toOn.active = on; toOn.fadeLeft = 0;
                    toOff.cur.c = Coeffs {}; toOff.active = false; toOff.fadeLeft = 0;
                }
                else
                {
                    toOn.setTarget (co, on);
                    toOff.setTarget (Coeffs {}, false);   // fades out when the band changes side
                }
            }
        }
        // solo: band-pass listen around the soloed band
        if (q.solo >= 0 && q.solo < numBands)
        {
            const auto& cp = q.ch[0];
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
            for (auto& s : soloF) if (s.c != bp) { s.c = bp; }
        }
        for (auto& w : warm) w.setCal (warmCalTable()[std::clamp (q.warmCal, 0, numWarmCal - 1)]);
        outT = std::pow (10.0, q.outDb / 20.0);
        if (first) { outGain = outT; bypassMix = q.bypass ? 1.0 : 0.0; }
    }

    Coeffs fastDesign (Kind k, double f, double g, bool narrow, double shelfQ = 0.62, bool slidingLow = false) const
    {
        if (slidingLow && k == Kind::lowShelf) f = lowShelfCorner (f, g);
        if ((k == Kind::bell || k == Kind::lowShelf || k == Kind::highShelf) && g == 0) return {};
        if (k == Kind::highCut && f >= 0.49 * fs && g <= 0) return {};
        const bool mirror = (k == Kind::bell || k == Kind::lowShelf || k == Kind::highShelf) && g < 0;
        const Coeffs c = matchAnalog (analogFor (k, f, mirror ? -g : g, narrow, shelfQ), fs, 2 * pi * std::min (f, 0.42 * fs));
        if (mirror) { const Coeffs inv = invert (c); if (stable (inv)) return inv; }
        return mirror ? matchAnalog (analogFor (k, f, g, narrow, shelfQ), fs, 2 * pi * std::min (f, 0.42 * fs)) : c;
    }
    void stopWorker() { stopFlag.store (true); if (worker.joinable()) worker.join(); stopFlag.store (false); }

    Coeffs table[numBands][4][numFreq][numGain];
    Coeffs warmShelfTable[2][2][numFreq][numGain];   // [low/high][boost/cut]
    Coeffs tiltTable[numTilt][numTiltSec];
    std::thread worker;
    std::atomic<bool> tableReady { false }, stopFlag { false };

    double fs = 48000;
    Params p;
    Band par[2][numBands], ser[2][numBands], tiltB[2][numTiltSec], hpfB[2][2], lpfB[2][2];
    Coeffs lpfCo[2];
    int lpfIdx = -1;
    Biquad soloF[2];
    Warm warm[2];
    Inductor ind[2][2];            // [channel][Low/Bottom]
    bool useMs = false, first = true, msPending = false, warmWas = false;
    double msFade = 1, msStep = 0.004;
    double gmIn = 1e-6, gmOut = 1e-6, gmGain = 1, gmCoef = 0.9999;
    double outGain = 1, outT = 1, smCoef = 0.999, bypassMix = 0;
    double meterIn[2] {}, meterOut[2] {};
};
} // namespace deq
