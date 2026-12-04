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

    // retune crossovers on the fly (used when a dynamics profile morphs)
    void setFrequencies (const std::array<float, (size_t) NX>& freqs)
    {
        for (int i = 0; i < NX; ++i)
        {
            split[(size_t) i].setCutoffFrequency (freqs[(size_t) i]);
            for (int j = 0; j < NX; ++j)
                ap[(size_t) j][(size_t) i].setCutoffFrequency (freqs[(size_t) i]);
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

inline float kneeClip (float y, float knee) noexcept
{
    const float a = std::abs (y);
    if (a <= knee) return y;
    const float room = 1.0f - knee;
    return std::copysign (knee + room * std::tanh ((a - knee) / room), y);
}

inline float onePoleCoef (double sr, float hz) noexcept
{
    return 1.0f - (float) std::exp (-juce::MathConstants<double>::twoPi * std::min ((double) hz, sr * 0.45) / sr);
}

//==============================================================================
// Simple RBJ biquad (transposed direct form II), per-channel state.
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    float z1[kMaxCh] {}, z2[kMaxCh] {};

    void reset() { for (int c = 0; c < kMaxCh; ++c) z1[c] = z2[c] = 0.0f; }
    inline float process (int c, float x) noexcept
    {
        const float y = b0 * x + z1[c];
        z1[c] = b1 * x - a1 * y + z2[c];
        z2[c] = b2 * x - a2 * y;
        return y;
    }

    void set (double sr, int type, float f, float q, float db)
    {
        // type: 0 peak, 1 low shelf, 2 high shelf, 3 high pass, 4 low pass
        const double w = juce::MathConstants<double>::twoPi * std::min ((double) f, sr * 0.45) / sr;
        const double cw = std::cos (w), sw = std::sin (w), alpha = sw / (2.0 * q);
        const double A = std::pow (10.0, db / 40.0);
        double B0, B1, B2, A0, A1, A2;
        switch (type)
        {
            case 0: B0 = 1 + alpha * A; B1 = -2 * cw; B2 = 1 - alpha * A; A0 = 1 + alpha / A; A1 = -2 * cw; A2 = 1 - alpha / A; break;
            case 1: { const double s = 2 * std::sqrt (A) * alpha;
                B0 = A * ((A + 1) - (A - 1) * cw + s); B1 = 2 * A * ((A - 1) - (A + 1) * cw); B2 = A * ((A + 1) - (A - 1) * cw - s);
                A0 = (A + 1) + (A - 1) * cw + s; A1 = -2 * ((A - 1) + (A + 1) * cw); A2 = (A + 1) + (A - 1) * cw - s; break; }
            case 2: { const double s = 2 * std::sqrt (A) * alpha;
                B0 = A * ((A + 1) + (A - 1) * cw + s); B1 = -2 * A * ((A - 1) + (A + 1) * cw); B2 = A * ((A + 1) + (A - 1) * cw - s);
                A0 = (A + 1) - (A - 1) * cw + s; A1 = 2 * ((A - 1) - (A + 1) * cw); A2 = (A + 1) - (A - 1) * cw - s; break; }
            case 3: B0 = (1 + cw) / 2; B1 = -(1 + cw); B2 = (1 + cw) / 2; A0 = 1 + alpha; A1 = -2 * cw; A2 = 1 - alpha; break;
            default: B0 = (1 - cw) / 2; B1 = 1 - cw; B2 = (1 - cw) / 2; A0 = 1 + alpha; A1 = -2 * cw; A2 = 1 - alpha; break;
        }
        b0 = (float) (B0 / A0); b1 = (float) (B1 / A0); b2 = (float) (B2 / A0);
        a1 = (float) (A1 / A0); a2 = (float) (A2 / A0);
    }
};

//==============================================================================
// ANALOG CHARACTER MODELS
//   TAPE      : level-dependent hysteresis (play operator) into a Langevin (magnetisation) curve + HF loss
//   VINYL     : even-order tracing distortion that grows with slope (HF) and level, algebraic soft limit
//   TUBE      : one triode stage - grid-conduction clipping on one side, soft cutoff on the other,
//               bias shift ("blocking") from grid current, Miller-cap roll-off, coupling cap
//   DUAL TUBE : two inverting triode stages with an RC coupling network between them and power-supply sag
enum class Character { tape = 0, vinyl, tube, dualTube };

struct CharParams
{
    Character mode = Character::tape;
    float g = 1.0f, g2 = 1.0f;          // drive into stage 1 / stage 2
    float width = 0.3f;                 // tape hysteresis width
    float even = 0.1f, trace = 0.0f;    // vinyl
    float bias1 = 0.25f, bias2 = 0.15f; // tube operating points
    float block = 0.0f, sag = 0.0f;     // tube blocking / supply sag
    float lpA1 = 1.0f, lpA2 = 1.0f;     // HF roll-off one-poles
    float envA = 0.01f, blockAtt = 0.01f, blockRel = 0.999f, sagA = 0.001f, couplingA = 0.001f;
    float norm = 1.0f;
    float off1 = 0.0f, off2 = 0.0f;     // static DC of the tube stages at rest
};

struct CharState
{
    float env = 0, play = 0, x1 = 0, lp1 = 0, lp2 = 0, cpl = 0, e1 = 0, e2 = 0, sagEnv = 0, dcX = 0, dcY = 0;
    void reset() { *this = {}; }
};

inline float langevinSat (float x) noexcept
{
    // 3 * L(3x) / 3 with L(x) = coth(x) - 1/x  -> unity slope, ceiling 1, a slower "magnetic" knee than tanh
    const float u = 3.0f * x;
    if (std::abs (u) < 0.02f) return x - u * u * x / 15.0f;
    return (1.0f / std::tanh (u) - 1.0f / u);
}

inline float triodeCurve (float v) noexcept
{
    // positive grid: conduction squashes hard-ish; negative: long, soft run to cutoff
    return v >= 0.0f ? std::tanh (v) : v / (1.0f - 0.55f * v);
}

inline float tubeStage (float v, float bias, float off, float block, float& env, float att, float rel) noexcept
{
    const float vin = v + bias - block * env;
    const float gc = std::max (0.0f, vin - 0.45f);           // grid current charges the coupling cap
    env = gc > env ? env + att * (gc - env) : env * rel;
    return triodeCurve (vin) - off;
}

// Memoryless version of each model, used to level-match the output.
inline float characterStatic (const CharParams& p, float x) noexcept
{
    switch (p.mode)
    {
        case Character::tape:  return langevinSat (p.g * x);
        case Character::vinyl: { const float u = p.g * x; const float e = u + p.even * u * u; return e / std::sqrt (1.0f + e * e); }
        case Character::tube:  return triodeCurve (p.g * x + p.bias1) - p.off1;
        case Character::dualTube:
        default:
        {
            const float a = triodeCurve (p.g * x + p.bias1) - p.off1;
            return -(triodeCurve (-p.g2 * a + p.bias2) - p.off2);
        }
    }
}

inline float characterProcess (const CharParams& p, CharState& s, float x) noexcept
{
    float y = 0.0f;
    switch (p.mode)
    {
        case Character::tape:
        {
            const float u = p.g * x;
            s.env += p.envA * (std::abs (u) - s.env);
            const float r = p.width * 0.35f * s.env;            // loop widens with level, like real tape
            s.play = juce::jlimit (u - r, u + r, s.play);
            y = langevinSat (0.55f * u + 0.45f * s.play);
            s.lp1 += p.lpA1 * (y - s.lp1);
            y = s.lp1;
            break;
        }
        case Character::vinyl:
        {
            const float u = p.g * x;
            const float d = u - s.x1;
            s.x1 = u;
            const float e = u + p.even * u * u + p.trace * d * d; // tracing error: 2nd order, grows with HF
            y = e / std::sqrt (1.0f + e * e);
            s.lp1 += p.lpA1 * (y - s.lp1);
            y = s.lp1;
            break;
        }
        case Character::tube:
        {
            y = tubeStage (p.g * x, p.bias1, p.off1, p.block, s.e1, p.blockAtt, p.blockRel);
            s.lp1 += p.lpA1 * (y - s.lp1);                       // Miller capacitance
            y = s.lp1;
            break;
        }
        case Character::dualTube:
        default:
        {
            float a = tubeStage (p.g * x, p.bias1, p.off1, p.block, s.e1, p.blockAtt, p.blockRel);
            s.lp1 += p.lpA1 * (a - s.lp1);
            a = s.lp1;
            s.cpl += p.couplingA * (a - s.cpl);                  // coupling cap (high-pass) between stages
            a -= s.cpl;
            float b = -tubeStage (-p.g2 * a, p.bias2, p.off2, p.block * 0.6f, s.e2, p.blockAtt, p.blockRel);
            s.lp2 += p.lpA2 * (b - s.lp2);
            b = s.lp2;
            s.sagEnv += p.sagA * (std::abs (b) - s.sagEnv);      // supply sag -> bloom
            y = b / (1.0f + p.sag * s.sagEnv);
            break;
        }
    }

    // output DC blocker (~8 Hz at the oversampled rate is fine for all of these)
    const float out = y - s.dcX + 0.9995f * s.dcY;
    s.dcX = y;
    s.dcY = out;
    return out * p.norm;
}

// Fill CharParams for a model. drive01/char01 are 0..1, ref is the level used for loudness matching.
inline void makeCharacter (CharParams& p, Character mode, double sr, float drive01, float char01, float ref, float loudness)
{
    const float d = juce::jlimit (0.0f, 1.0f, drive01);
    const float c = juce::jlimit (0.0f, 1.0f, char01);
    p.mode = mode;
    p.envA = onePoleCoef (sr, 30.0f);
    p.blockAtt = onePoleCoef (sr, 400.0f);
    p.blockRel = 1.0f - onePoleCoef (sr, 6.0f);
    p.sagA = onePoleCoef (sr, 12.0f);
    p.couplingA = onePoleCoef (sr, 18.0f);

    switch (mode)
    {
        case Character::tape:
            p.g = dbToGain (d * 26.0f);
            p.width = 0.25f + 1.1f * c;
            p.lpA1 = onePoleCoef (sr, 24000.0f - 13000.0f * d);
            break;
        case Character::vinyl:
            p.g = dbToGain (d * 22.0f);
            p.even = 0.06f + 0.45f * c;
            p.trace = 0.3f + 1.6f * c;
            p.lpA1 = onePoleCoef (sr, 20000.0f - 9000.0f * d);
            break;
        case Character::tube:
            p.g = dbToGain (d * 28.0f);
            p.bias1 = 0.22f + 0.2f * c;
            p.block = 0.4f + 1.2f * c;
            p.lpA1 = onePoleCoef (sr, 22000.0f - 11000.0f * d);
            break;
        case Character::dualTube:
        default:
            p.g = dbToGain (d * 22.0f);
            p.g2 = 1.8f + 4.5f * d;
            p.bias1 = 0.25f + 0.15f * c;
            p.bias2 = 0.12f + 0.12f * c;
            p.block = 0.3f + 1.6f * c;
            p.sag = 0.15f + 0.5f * d;
            p.lpA1 = onePoleCoef (sr, 18000.0f - 8000.0f * d);
            p.lpA2 = onePoleCoef (sr, 14000.0f - 7000.0f * d);
            break;
    }
    p.off1 = triodeCurve (p.bias1);
    p.off2 = triodeCurve (p.bias2);

    // level match on a reference sine peak: average of both half-waves
    p.norm = 1.0f;
    const float ya = (std::abs (characterStatic (p, ref)) + std::abs (characterStatic (p, -ref))) * 0.5f;
    p.norm = ya > 1.0e-6f ? ref * loudness / ya : 1.0f;
}

//==============================================================================
// Per-mode "voicing" EQ applied after the saturator bands are summed. Intensity 0..1.
struct CharacterVoicing
{
    Biquad f[3];
    void reset() { for (auto& b : f) b.reset(); }
    void set (double sr, Character m, float k)
    {
        switch (m)
        {
            case Character::tape:     f[0].set (sr, 0, 72.0f, 1.0f, 3.0f * k);  f[1].set (sr, 0, 180.0f, 1.2f, -1.0f * k); f[2].set (sr, 2, 12000.0f, 0.7f, -2.5f * k); break;
            case Character::vinyl:    f[0].set (sr, 3, 12.0f + 18.0f * k, 0.7f, 0.0f); f[1].set (sr, 0, 1800.0f, 0.8f, 1.8f * k); f[2].set (sr, 2, 9000.0f, 0.7f, -3.5f * k); break;
            case Character::tube:     f[0].set (sr, 0, 120.0f, 0.9f, 1.0f * k); f[1].set (sr, 0, 3000.0f, 1.0f, 1.5f * k); f[2].set (sr, 2, 11000.0f, 0.7f, -1.5f * k); break;
            case Character::dualTube: f[0].set (sr, 1, 90.0f, 0.7f, -1.0f * k); f[1].set (sr, 0, 650.0f, 0.8f, 2.0f * k); f[2].set (sr, 2, 7500.0f, 0.7f, -3.5f * k); break;
        }
    }
    inline float process (int c, float x) noexcept { return f[2].process (c, f[1].process (c, f[0].process (c, x))); }
};

//==============================================================================
// 4-band analog saturator: each band runs the selected character model with its own drive and level.
class MultibandSaturator
{
public:
    static constexpr int NB = 4;
    static constexpr std::array<float, 3> crossovers { 150.0f, 1200.0f, 6000.0f };

    void prepare (double sampleRate, int numCh)
    {
        sr = sampleRate;
        splitter.prepare (sr, numCh, crossovers);
        reset();
    }
    void reset()
    {
        splitter.reset();
        voicing.reset();
        for (auto& b : st) for (auto& s : b) s.reset();
    }

    void setParams (Character mode, const float* drive01, const float* levelDb, float mix)
    {
        float avg = 0.0f;
        for (int b = 0; b < NB; ++b)
        {
            const float d = juce::jlimit (0.0f, 1.0f, drive01[b]);
            avg += d * 0.25f;
            // the "character" grows with drive; bands are level-matched at a typical band level
            makeCharacter (cp[b], mode, sr, d, 0.25f + 0.6f * d, 0.25f, 1.0f + 0.12f * d);
            lvl[b] = dbToGain (levelDb[b]);
        }
        amount = juce::jlimit (0.0f, 1.0f, mix);
        voicing.set (sr, mode, std::min (1.0f, 0.25f + avg * 1.2f) * amount);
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
                const float sat = characterProcess (cp[b], st[(size_t) b][(size_t) c], in);
                sum += (in + (sat - in) * amount) * lvl[b];
            }
            x[c] = voicing.process (c, sum);
        }
    }

private:
    double sr = 88200.0;
    BandSplitter<NB> splitter;
    CharParams cp[NB];
    std::array<std::array<CharState, kMaxCh>, NB> st {};
    CharacterVoicing voicing;
    float lvl[NB] {}, amount = 1.0f;
};

//==============================================================================
// The Demolisher: isolates 50-130 Hz and drives it through an analog rig, then a fast limiter that
// pumps a little on purpose. The harmonics it creates (100-500 Hz) are what make the low end "crunch".
enum class DemolishMode { tapeSlam = 0, vinylCut, dualTube, fullStack };

class Demolisher
{
public:
    static constexpr float ceiling = 0.42f;

    void prepare (double sampleRate, int numCh)
    {
        sr = sampleRate;
        splitter.prepare (sr, numCh, { 50.0f, 130.0f });
        rel = coefFromMs (sr, 45.0f);
        reset();
    }
    void reset()
    {
        splitter.reset();
        for (auto& s : st1) s.reset();
        for (auto& s : st2) s.reset();
        env = 0.0f; minGain = 1.0f;
    }

    void setParams (DemolishMode m, float amount01, float crunch01, float levelDb)
    {
        mode = m;
        const float a = juce::jlimit (0.0f, 1.0f, amount01);
        const float c = juce::jlimit (0.0f, 1.0f, crunch01);
        const float drv = 0.15f + 0.85f * a;
        switch (m)
        {
            case DemolishMode::tapeSlam: makeCharacter (p1, Character::tape,  sr, drv, c, 0.3f, 1.1f); break;
            case DemolishMode::vinylCut: makeCharacter (p1, Character::vinyl, sr, drv, c, 0.3f, 1.1f); break;
            case DemolishMode::dualTube: makeCharacter (p1, Character::dualTube, sr, drv, c, 0.3f, 1.1f); break;
            case DemolishMode::fullStack:
                makeCharacter (p1, Character::dualTube, sr, drv, c, 0.3f, 1.0f);
                makeCharacter (p2, Character::tape, sr, 0.35f + 0.4f * a, 0.3f + 0.7f * c, 0.3f, 1.05f);
                break;
        }
        mix = std::min (1.0f, a * 4.0f);
        push = dbToGain (a * 9.0f);             // drive the rig's output into the limiter
        lvl = dbToGain (levelDb);
    }

    inline void processFrame (float* x, int numCh) noexcept
    {
        float bands[kMaxCh][3];
        float wet[kMaxCh];
        float peak = 0.0f;
        for (int c = 0; c < numCh; ++c)
        {
            splitter.process (c, x[c], bands[c]);
            float y = characterProcess (p1, st1[(size_t) c], bands[c][1]);
            if (mode == DemolishMode::fullStack)
                y = characterProcess (p2, st2[(size_t) c], y);
            wet[c] = y * push;
            peak = std::max (peak, std::abs (wet[c]));
        }

        env = peak > env ? peak : rel * env + (1.0f - rel) * peak;
        const float g = env > ceiling ? ceiling / env : 1.0f;
        minGain = std::min (minGain, g);

        for (int c = 0; c < numCh; ++c)
        {
            const float dry = bands[c][1];
            const float y = kneeClip (wet[c] * g / ceiling, 0.85f) * ceiling;
            x[c] = bands[c][0] + (dry + (y - dry) * mix) * lvl + bands[c][2];
        }
    }

    float takeMinGain() noexcept { const float m = minGain; minGain = 1.0f; return m; }

private:
    double sr = 88200.0;
    DemolishMode mode = DemolishMode::tapeSlam;
    BandSplitter<3> splitter;
    CharParams p1, p2;
    std::array<CharState, kMaxCh> st1 {}, st2 {};
    float rel = 0.0f, env = 0.0f, minGain = 1.0f, mix = 0.0f, push = 1.0f, lvl = 1.0f;
};

//==============================================================================
// Multiband dynamics profiles. Each one is a full 3-band up/down compressor setting.
// "parallel" profiles work like OTT: the settings are fixed and the knob is the dry/wet depth.
// Other profiles scale threshold/ratio/upward gain with the knob.
struct DynProfile
{
    float xLo, xHi;
    float downT[3], downR[3], upT[3], upR[3], upMax[3];
    float att[3], rel[3], outDb[3];
    float knee, parallel, autoMakeup, clipKnee;
};

inline DynProfile lerpProfile (const DynProfile& a, const DynProfile& b, float t) noexcept
{
    auto L = [t] (float x, float y) { return x + (y - x) * t; };
    DynProfile r = a;
    r.xLo = std::exp (L (std::log (a.xLo), std::log (b.xLo)));
    r.xHi = std::exp (L (std::log (a.xHi), std::log (b.xHi)));
    for (int i = 0; i < 3; ++i)
    {
        r.downT[i] = L (a.downT[i], b.downT[i]); r.downR[i] = L (a.downR[i], b.downR[i]);
        r.upT[i] = L (a.upT[i], b.upT[i]);       r.upR[i] = L (a.upR[i], b.upR[i]);
        r.upMax[i] = L (a.upMax[i], b.upMax[i]);
        r.att[i] = L (a.att[i], b.att[i]);       r.rel[i] = L (a.rel[i], b.rel[i]);
        r.outDb[i] = L (a.outDb[i], b.outDb[i]);
    }
    r.knee = L (a.knee, b.knee); r.parallel = L (a.parallel, b.parallel);
    r.autoMakeup = L (a.autoMakeup, b.autoMakeup); r.clipKnee = L (a.clipKnee, b.clipKnee);
    return r;
}

//                      xLo     xHi       downT                downR             upT                 upR              upMax            att               rel                 outDb             knee par  mk   clip
inline const DynProfile legendaryProfiles[] = {
    /* GLUE   */ { 180.0f, 3500.0f, { -24, -24, -24 },     { 2.5f, 2.5f, 2.5f }, { -60, -60, -60 },  { 1, 1, 1 },     { 0, 0, 0 },     { 20, 12, 8 },     { 250, 180, 120 },  { 0, 0, 0 },      10, 0, 1.0f, 1 },
    /* MASTER */ { 120.0f, 5000.0f, { -20, -18, -20 },     { 1.8f, 1.5f, 1.8f }, { -60, -60, -60 },  { 1, 1, 1 },     { 0, 0, 0 },     { 30, 20, 15 },    { 300, 250, 200 },  { 0, 0, 0 },      12, 0, 1.0f, 1 },
    /* PUNCH  */ { 150.0f, 2500.0f, { -26, -26, -26 },     { 4, 4, 4 },          { -60, -60, -60 },  { 1, 1, 1 },     { 0, 0, 0 },     { 35, 25, 20 },    { 80, 60, 50 },     { 0, 0, 0 },      6,  0, 0.6f, 1 },
    /* TAME   */ { 200.0f, 4500.0f, { -26, -18, -32 },     { 3, 1.5f, 4 },       { -60, -60, -60 },  { 1, 1, 1 },     { 0, 0, 0 },     { 15, 8, 1 },      { 200, 120, 60 },   { 0, 0, 0 },      8,  0, 0.7f, 1 },
    /* HYPER (OTT-style: 88.3 Hz / 2.5 kHz splits, ~inf:1 down above + 4.17:1 up below, 13.5/132 ms, depth = mix;
                 thresholds sit 12 dB higher than the classic preset so mix-level material isn't buried) */
                 { 88.3f, 2500.0f,  { -21.8f, -18.2f, -23.5f }, { 66, 66, 66 },  { -28.8f, -29.8f, -28.8f }, { 4.17f, 4.17f, 4.17f }, { 30, 30, 30 }, { 13.5f, 13.5f, 13.5f }, { 132, 132, 132 }, { 7.0f, 3.5f, 7.0f }, 2, 1, 0.0f, 1 },
    /* LIFT   */ { 150.0f, 3000.0f, { -10, -10, -10 },     { 1.5f, 1.5f, 1.5f }, { -30, -30, -30 },  { 2.5f, 2.5f, 2.5f }, { 12, 12, 12 }, { 10, 6, 3 },    { 200, 150, 100 },  { 0, 0, 0 },      8,  0, 0.5f, 1 },
};

inline const DynProfile mythicProfiles[] = {
    /* A balanced */ { 120.0f, 2500.0f, { -24, -24, -24 }, { 8, 8, 8 },    { -30, -30, -30 }, { 3.5f, 3.5f, 3.5f }, { 14, 14, 14 }, { 8, 4, 1.5f }, { 150, 90, 50 },   { 1.5f, -0.5f, 2.5f }, 8,  0, 1.0f, 0.75f },
    /* B bright   */ { 200.0f, 3000.0f, { -22, -22, -22 }, { 6, 6, 6 },    { -32, -32, -32 }, { 3, 3.5f, 4 },       { 10, 14, 18 }, { 6, 3, 1 },    { 90, 60, 40 },    { -0.5f, 0, 4.5f },    6,  0, 1.0f, 0.7f },
    /* C warm     */ { 100.0f, 1800.0f, { -20, -20, -20 }, { 4, 4, 4 },    { -34, -34, -34 }, { 2.5f, 2.5f, 2.5f }, { 8, 8, 6 },    { 20, 12, 6 },  { 300, 200, 150 }, { 3, 0, -1 },          12, 0, 1.0f, 0.85f },
    /* D smash    */ { 90.0f,  2500.0f, { -30, -30, -30 }, { 20, 20, 20 }, { -40, -40, -40 }, { 4, 4, 4 },          { 24, 24, 24 }, { 3, 2, 1 },    { 80, 60, 40 },    { 2, 1, 3 },           3,  0, 1.0f, 0.6f },
};

//==============================================================================
// 3-band up/down compressor driven by a (morphing) profile.
class ThreeBandDynamics
{
public:
    void prepare (double sampleRate, int numCh, const DynProfile& initial)
    {
        sr = sampleRate;
        cur = initial;
        splitter.prepare (sr, numCh, { cur.xLo, cur.xHi });
        applyTimes();
        reset();
    }
    void reset()
    {
        splitter.reset();
        for (auto& e : env) e.reset();
        grAccum = 0.0f; grCount = 0;
    }

    // Glide the active profile toward `target` (smooth "comparator" style switching) and apply `amount`.
    void update (const DynProfile& target, float amount01, int samples, bool mythicMix)
    {
        const float t = 1.0f - (float) std::exp (-(double) samples / (0.18 * sr));
        const float oldLo = cur.xLo, oldHi = cur.xHi;
        cur = lerpProfile (cur, target, t);
        if (std::abs (cur.xLo - oldLo) > 0.01f || std::abs (cur.xHi - oldHi) > 0.1f)
            splitter.setFrequencies ({ cur.xLo, cur.xHi });
        applyTimes();

        const float d = juce::jlimit (0.0f, 1.0f, amount01);
        const float s = d + (1.0f - d) * cur.parallel;        // parallel profiles: full settings at any depth
        for (int b = 0; b < 3; ++b)
        {
            auto& g = gc[b];
            g.thresh = -6.0f + (cur.downT[b] + 6.0f) * s;
            g.ratio = 1.0f + (cur.downR[b] - 1.0f) * s;
            g.knee = cur.knee;
            g.upThresh = cur.upT[b];
            g.upRatio = 1.0f + (cur.upR[b] - 1.0f) * s;
            g.upMax = cur.upMax[b] * s;
            const float makeup = cur.autoMakeup * (mythicMix ? 0.45f : 0.3f) * (-g.thresh) * (1.0f - 1.0f / g.ratio);
            bandGain[b] = dbToGain (cur.outDb[b] * s + makeup);
        }
        const float serialMix = mythicMix ? std::sqrt (d) : 1.0f;
        mix = serialMix + (d - serialMix) * cur.parallel;
        clipKnee = cur.clipKnee;
    }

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

    float clipKnee = 1.0f;

private:
    void applyTimes()
    {
        for (int b = 0; b < 3; ++b)
            if (std::abs (cur.att[b] - lastAtt[b]) > 0.01f || std::abs (cur.rel[b] - lastRel[b]) > 0.1f)
            {
                const float keepEnv = env[b].env, keepGain = env[b].gainDb;
                env[b].setup (sr, cur.att[b], cur.rel[b]);
                env[b].env = keepEnv; env[b].gainDb = keepGain;
                lastAtt[b] = cur.att[b]; lastRel[b] = cur.rel[b];
            }
    }

    double sr = 88200.0;
    DynProfile cur {};
    BandSplitter<3> splitter;
    EnvelopeDb env[3];
    GainComputer gc[3];
    float bandGain[3] { 1.0f, 1.0f, 1.0f };
    float mix = 1.0f;
    float lastAtt[3] { -1, -1, -1 }, lastRel[3] { -1, -1, -1 };
    float grAccum = 0.0f;
    int grCount = 0;
};

//==============================================================================
// Fades a module to dry, swaps its mode while silent, then fades back in (no clicks on mode change).
struct ModeSwitch
{
    int active = -1;
    float gain = 1.0f;
    // returns true when the caller should apply the new mode (and reset its state)
    bool step (int target, int samples, double sr)
    {
        const float delta = (float) samples / (float) (0.02 * sr);
        if (active < 0) { active = target; gain = 1.0f; return true; }
        if (target != active)
        {
            gain = std::max (0.0f, gain - delta);
            if (gain <= 0.0f) { active = target; return true; }
            return false;
        }
        gain = std::min (1.0f, gain + delta);
        return false;
    }
};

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
