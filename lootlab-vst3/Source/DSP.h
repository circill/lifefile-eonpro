#pragma once

#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

// All DSP for Loot Lab. Every module works frame-by-frame (one sample of every channel at a time)
// so stereo-linked detectors are simple and the whole chain can run inside one oversampled loop.
namespace lab
{
constexpr int kMaxCh = 2;

inline float dbToGain (float db) noexcept { return std::exp (db * 0.11512925465f); } // ln(10)/20
inline float gainToDb (float g) noexcept  { return 8.68588963807f * std::log (std::max (g, 1.0e-9f)); } // 20/ln(10)

inline float coefFromMs (double sr, float ms) noexcept
{
    return (float) std::exp (-1.0 / (std::max (0.01, (double) ms) * 0.001 * sr));
}

//==============================================================================
// Phase-coherent N-band Linkwitz-Riley (LR4) splitter: lower bands get all-passed at the
// higher crossovers so the bands sum back to an all-pass response.
template <int NB>
class BandSplitter
{
public:
    static constexpr int NX = NB - 1;

    void prepare (double sr, int numCh, const std::array<float, (size_t) NX>& freqs)
    {
        juce::dsp::ProcessSpec spec { sr, 1024u, (juce::uint32) numCh };
        for (int i = 0; i < NX; ++i)
        {
            split[(size_t) i].prepare (spec);
            split[(size_t) i].setCutoffFrequency (freqs[(size_t) i]);
            for (int j = 0; j < NX; ++j)
            {
                auto& f = ap[(size_t) i][(size_t) j];
                f.prepare (spec);
                f.setType (juce::dsp::LinkwitzRileyFilterType::allpass);
                f.setCutoffFrequency (freqs[(size_t) j]);
            }
        }
    }

    void reset()
    {
        for (auto& s : split) s.reset();
        for (auto& row : ap) for (auto& f : row) f.reset();
    }

    // bands must hold NB floats
    inline void process (int ch, float x, float* bands) noexcept
    {
        float rest = x;
        for (int i = 0; i < NX; ++i)
        {
            float lo = 0.0f, hi = 0.0f;
            split[(size_t) i].processSample (ch, rest, lo, hi);
            for (int j = i + 1; j < NX; ++j)
                lo = ap[(size_t) i][(size_t) j].processSample (ch, lo);
            bands[i] = lo;
            rest = hi;
        }
        bands[NX] = rest;
    }

private:
    std::array<juce::dsp::LinkwitzRileyFilter<float>, (size_t) NX> split;
    std::array<std::array<juce::dsp::LinkwitzRileyFilter<float>, (size_t) NX>, (size_t) NX> ap;
};

//==============================================================================
// Soft-knee downward + optional upward gain computer, linked across channels.
struct GainComputer
{
    float thresh = 0.0f, ratio = 1.0f, knee = 6.0f;
    float upThresh = -30.0f, upRatio = 1.0f, upMax = 0.0f;

    inline float operator() (float levelDb) const noexcept
    {
        float g = 0.0f;
        const float over = levelDb - thresh;
        const float slope = 1.0f / ratio - 1.0f;
        if (2.0f * over > knee)               g = slope * over;
        else if (2.0f * over > -knee)         { const float t = over + knee * 0.5f; g = slope * t * t / (2.0f * knee); }

        if (upMax > 0.0f && levelDb < upThresh)
        {
            float up = (1.0f - 1.0f / upRatio) * (upThresh - levelDb);
            up = std::min (up, upMax);
            // don't pump the noise floor: fade upward gain out between -55 and -75 dBFS
            const float gate = juce::jlimit (0.0f, 1.0f, (levelDb + 75.0f) / 20.0f);
            g += up * gate;
        }
        return g;
    }
};

struct EnvelopeDb
{
    float att = 0.0f, rel = 0.0f, env = 0.0f, gainDb = 0.0f, gAtt = 0.0f, gRel = 0.0f;

    void setup (double sr, float attMs, float relMs)
    {
        att = coefFromMs (sr, attMs * 0.5f);
        rel = coefFromMs (sr, relMs);
        gAtt = coefFromMs (sr, attMs);
        gRel = coefFromMs (sr, relMs);
    }
    void reset() { env = 0.0f; gainDb = 0.0f; }

    // returns smoothed gain change in dB
    inline float process (float detector, const GainComputer& gc) noexcept
    {
        env = detector > env ? att * env + (1.0f - att) * detector
                             : rel * env + (1.0f - rel) * detector;
        const float target = gc (gainToDb (env));
        const float c = target < gainDb ? gAtt : gRel;
        gainDb = c * gainDb + (1.0f - c) * target;
        return gainDb;
    }
};

//==============================================================================
// 4-band saturator ("saturation by EQ"): each band has its own drive and level.
class MultibandSaturator
{
public:
    static constexpr int NB = 4;
    static constexpr std::array<float, 3> crossovers { 150.0f, 1200.0f, 6000.0f };

    void prepare (double sr, int numCh)
    {
        splitter.prepare (sr, numCh, crossovers);
    }
    void reset() { splitter.reset(); }

    // drive01 / levelDb per band, mix 0..1
    void setParams (const float* drive01, const float* levelDb, float mix)
    {
        for (int b = 0; b < NB; ++b)
        {
            const float d = juce::jlimit (0.0f, 1.0f, drive01[b]);
            g[b] = dbToGain (d * 26.0f);
            bias[b] = 0.18f * d;                               // a touch of even harmonics
            tb[b] = std::tanh (bias[b]);
            const float slope = g[b] * (1.0f - tb[b] * tb[b]);
            norm[b] = 1.0f / std::pow (slope, 0.72f);          // keep some of the loudness push
            lvl[b] = dbToGain (levelDb[b]);
            amount[b] = mix * std::min (1.0f, d * 6.0f + 0.15f); // near-transparent at 0 drive
        }
    }

    inline void processFrame (float* x, int numCh) noexcept
    {
        for (int c = 0; c < numCh; ++c)
        {
            float bands[NB];
            splitter.process (c, x[c], bands);
            float sum = 0.0f;
            for (int b = 0; b < NB; ++b)
            {
                const float in = bands[b];
                const float sat = (std::tanh (g[b] * in + bias[b]) - tb[b]) * norm[b];
                sum += (in + (sat - in) * amount[b]) * lvl[b];
            }
            x[c] = sum;
        }
    }

private:
    BandSplitter<NB> splitter;
    float g[NB] {}, bias[NB] {}, tb[NB] {}, norm[NB] {}, lvl[NB] {}, amount[NB] {};
};

//==============================================================================
// The Demolisher: isolates 50-130 Hz, slams it into a fast, intentionally crunchy limiter,
// hard-clips and bit-mangles what's left, then puts it back.
class Demolisher
{
public:
    static constexpr float ceiling = 0.35f; // ~ -9 dBFS inside the band

    void prepare (double sr, int numCh)
    {
        splitter.prepare (sr, numCh, { 50.0f, 130.0f });
        rel = coefFromMs (sr, 18.0f); // short release = audible gain ripple = crunch
        reset();
    }
    void reset()
    {
        splitter.reset();
        env = 0.0f;
        minGain = 1.0f;
    }

    void setParams (float amount01, float crunch01, float levelDb)
    {
        amt = juce::jlimit (0.0f, 1.0f, amount01);
        crunch = juce::jlimit (0.0f, 1.0f, crunch01);
        drive = dbToGain (amt * 36.0f);
        steps = std::pow (2.0f, 8.0f - 6.0f * crunch); // 256 -> 4 quantise steps
        mix = std::min (1.0f, amt * 4.0f);
        lvl = dbToGain (levelDb);
    }

    inline void processFrame (float* x, int numCh) noexcept
    {
        float bands[kMaxCh][3];
        float peak = 0.0f;
        for (int c = 0; c < numCh; ++c)
        {
            splitter.process (c, x[c], bands[c]);
            peak = std::max (peak, std::abs (bands[c][1] * drive));
        }

        env = peak > env ? peak : rel * env + (1.0f - rel) * peak; // instant attack
        const float g = env > ceiling ? ceiling / env : 1.0f;
        minGain = std::min (minGain, g);

        for (int c = 0; c < numCh; ++c)
        {
            const float dry = bands[c][1];
            float y = juce::jlimit (-ceiling, ceiling, dry * drive * g);
            if (crunch > 0.0f)
            {
                const float n = y / ceiling;
                const float q = std::round (n * steps) / steps;
                const float sq = std::copysign (std::sqrt (std::abs (n)), n); // squares the wave up
                y = ceiling * (n + (q - n) * crunch + (sq - n) * crunch * 0.6f);
            }
            const float band = (dry + (y - dry) * mix) * lvl;
            x[c] = bands[c][0] + band + bands[c][2];
        }
    }

    float takeMinGain() noexcept { const float m = minGain; minGain = 1.0f; return m; }

private:
    BandSplitter<3> splitter;
    float rel = 0.0f, env = 0.0f, minGain = 1.0f;
    float amt = 0.0f, crunch = 0.0f, drive = 1.0f, steps = 256.0f, mix = 0.0f, lvl = 1.0f;
};

//==============================================================================
// 3-band compressor engine used by both MYTHIC (soundgoodizer-ish: up+down comp, tilt, glue clip)
// and LEGENDARY (one-knob multiband glue compressor).
class ThreeBandDynamics
{
public:
    struct BandSettings { float attMs, relMs; };

    void prepare (double sr, int numCh, std::array<float, 2> xover, std::array<BandSettings, 3> times)
    {
        splitter.prepare (sr, numCh, xover);
        for (int b = 0; b < 3; ++b)
            env[b].setup (sr, times[(size_t) b].attMs, times[(size_t) b].relMs);
        reset();
    }
    void reset()
    {
        splitter.reset();
        for (auto& e : env) e.reset();
        grAccum = 0.0f; grCount = 0;
    }

    GainComputer gc[3];
    float bandGain[3] { 1.0f, 1.0f, 1.0f };
    float mix = 1.0f;

    inline void processFrame (float* x, int numCh) noexcept
    {
        float bands[kMaxCh][3];
        float det[3] { 0.0f, 0.0f, 0.0f };
        for (int c = 0; c < numCh; ++c)
        {
            splitter.process (c, x[c], bands[c]);
            for (int b = 0; b < 3; ++b)
                det[b] = std::max (det[b], std::abs (bands[c][b]));
        }

        float gains[3];
        float grSum = 0.0f;
        for (int b = 0; b < 3; ++b)
        {
            const float gDb = env[b].process (det[b], gc[b]);
            grSum += gDb;
            gains[b] = dbToGain (gDb) * bandGain[b];
        }
        grAccum += grSum / 3.0f;
        ++grCount;

        for (int c = 0; c < numCh; ++c)
        {
            float sum = 0.0f;
            for (int b = 0; b < 3; ++b)
            {
                const float in = bands[c][b];
                sum += in + (in * gains[b] - in) * mix;
            }
            x[c] = sum;
        }
    }

    float takeAverageGrDb() noexcept
    {
        const float v = grCount > 0 ? grAccum / (float) grCount : 0.0f;
        grAccum = 0.0f; grCount = 0;
        return v;
    }

private:
    BandSplitter<3> splitter;
    EnvelopeDb env[3];
    float grAccum = 0.0f;
    int grCount = 0;
};

inline float kneeClip (float y, float knee) noexcept
{
    const float a = std::abs (y);
    if (a <= knee) return y;
    const float room = 1.0f - knee;
    return std::copysign (knee + room * std::tanh ((a - knee) / room), y);
}

//==============================================================================
// ITU-R BS.1770 / EBU R128 loudness: momentary (400 ms), short-term (3 s), gated integrated.
class LoudnessMeter
{
public:
    std::atomic<float> momentary { -100.0f }, shortTerm { -100.0f }, integrated { -100.0f };

    void prepare (double sampleRate, int numCh)
    {
        sr = sampleRate;
        channels = std::min (numCh, kMaxCh);
        makeKWeighting();
        blockLen = std::max (1, (int) std::lround (sr * 0.1));
        reset();
    }

    void reset()
    {
        for (auto& c : st) c = {};
        acc = 0.0; accCount = 0; ringPos = 0; blocksSeen = 0;
        ring.fill (0.0);
        hist.assign (kBins, {});
        momentary = shortTerm = integrated = -100.0f;
    }

    void process (const float* const* data, int numCh, int n) noexcept
    {
        numCh = std::min (numCh, channels);
        for (int i = 0; i < n; ++i)
        {
            double e = 0.0;
            for (int c = 0; c < numCh; ++c)
            {
                double v = data[c][i];
                v = st[(size_t) c].s1.tick (v, b1, a1);
                v = st[(size_t) c].s2.tick (v, b2, a2);
                e += v * v;
            }
            if (numCh == 1) e *= 2.0; // mono played on two speakers
            acc += e;
            if (++accCount >= blockLen)
                finishBlock();
        }
    }

private:
    static constexpr int kBins = 850; // 0.1 LU bins from -70 to +15
    struct Biquad
    {
        double z1 = 0.0, z2 = 0.0;
        inline double tick (double x, const double* b, const double* a) noexcept
        {
            const double y = b[0] * x + z1;
            z1 = b[1] * x - a[1] * y + z2;
            z2 = b[2] * x - a[2] * y;
            return y;
        }
    };
    struct ChState { Biquad s1, s2; };
    struct Bin { double energy = 0.0; long count = 0; };

    static double toLufs (double meanSquare) { return -0.691 + 10.0 * std::log10 (std::max (meanSquare, 1.0e-12)); }

    void makeKWeighting()
    {
        double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
        double K = std::tan (juce::MathConstants<double>::pi * f0 / sr);
        const double Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
        double a0 = 1.0 + K / Q + K * K;
        b1[0] = (Vh + Vb * K / Q + K * K) / a0; b1[1] = 2.0 * (K * K - Vh) / a0; b1[2] = (Vh - Vb * K / Q + K * K) / a0;
        a1[0] = 1.0; a1[1] = 2.0 * (K * K - 1.0) / a0; a1[2] = (1.0 - K / Q + K * K) / a0;

        f0 = 38.13547087602444; Q = 0.5003270373238773;
        K = std::tan (juce::MathConstants<double>::pi * f0 / sr);
        a0 = 1.0 + K / Q + K * K;
        b2[0] = 1.0; b2[1] = -2.0; b2[2] = 1.0;
        a2[0] = 1.0; a2[1] = 2.0 * (K * K - 1.0) / a0; a2[2] = (1.0 - K / Q + K * K) / a0;
    }

    void finishBlock() noexcept
    {
        ring[(size_t) ringPos] = acc / (double) accCount;
        ringPos = (ringPos + 1) % (int) ring.size();
        acc = 0.0; accCount = 0;
        ++blocksSeen;

        auto meanOf = [this] (int blocks)
        {
            const int have = (int) std::min<long> (blocksSeen, blocks);
            double s = 0.0;
            for (int k = 1; k <= have; ++k)
                s += ring[(size_t) ((ringPos - k + (int) ring.size()) % (int) ring.size())];
            return have > 0 ? s / (double) have : 0.0;
        };

        const double m = meanOf (4);
        const double mL = toLufs (m);
        momentary = (float) mL;
        shortTerm = (float) toLufs (meanOf (30));

        if (blocksSeen >= 4 && mL > -70.0)
        {
            const int bin = juce::jlimit (0, kBins - 1, (int) ((mL + 70.0) * 10.0));
            hist[(size_t) bin].energy += m;
            hist[(size_t) bin].count++;

            double e = 0.0; long cnt = 0;
            for (auto& b : hist) { e += b.energy; cnt += b.count; }
            if (cnt > 0)
            {
                const double relGate = toLufs (e / (double) cnt) - 10.0;
                const int startBin = juce::jlimit (0, kBins - 1, (int) std::ceil ((relGate + 70.0) * 10.0));
                double e2 = 0.0; long c2 = 0;
                for (int b = startBin; b < kBins; ++b) { e2 += hist[(size_t) b].energy; c2 += hist[(size_t) b].count; }
                integrated = c2 > 0 ? (float) toLufs (e2 / (double) c2) : -100.0f;
            }
        }
    }

    double sr = 48000.0;
    int channels = 2, blockLen = 4800, accCount = 0, ringPos = 0;
    long blocksSeen = 0;
    double acc = 0.0;
    double b1[3] {}, a1[3] {}, b2[3] {}, a2[3] {};
    std::array<ChState, kMaxCh> st {};
    std::array<double, 30> ring {};
    std::vector<Bin> hist;
};

//==============================================================================
// Lock-free-ish mono tap for the spectrum display (single writer, single reader; tearing is harmless).
class ScopeTap
{
public:
    static constexpr int size = 8192;
    void push (float v) noexcept
    {
        int w = writePos.load (std::memory_order_relaxed);
        buffer[(size_t) w] = v;
        writePos.store ((w + 1) & (size - 1), std::memory_order_release);
    }
    // copies the most recent n samples (n <= size)
    void copyLatest (float* dest, int n) const noexcept
    {
        const int w = writePos.load (std::memory_order_acquire);
        for (int i = 0; i < n; ++i)
            dest[i] = buffer[(size_t) ((w - n + i + size) & (size - 1))];
    }
private:
    std::array<float, size> buffer {};
    std::atomic<int> writePos { 0 };
};
} // namespace lab
