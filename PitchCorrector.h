#pragma once
// MonkTune DSP core. Standard C++ only (no JUCE) so it can be unit-tested on its own.
//
// Signal flow:
//   input -> low-pass + decimate -> YIN pitch detector -> median filter
//         -> nearest note in the chosen key/scale -> retune-speed smoothing -> shift ratio
//   input -> pitch-synchronous two-tap delay-line shifter (PSOLA-style) -> output
//
// Because every grain is exactly two pitch periods long, grains line up with the
// waveform cycles, which keeps the vocal's formants (the "vowel" character) mostly intact.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <vector>

namespace monktune
{
constexpr float kPi            = 3.14159265358979323846f;
constexpr float kMinHz         = 70.0f;    // ~C#2, lowest pitch we track
constexpr float kMaxHz         = 1000.0f;  // ~B5, highest pitch we track
constexpr float kGrainPeriods  = 2.0f;     // grain length in pitch periods
constexpr float kMinDelay      = 3.0f;     // samples; keeps the interpolator inside the buffer
constexpr float kLookaheadMs   = 8.0f;     // audio is delayed this long so the correction matches what it was measured on
constexpr int   kMedianLen     = 3;        // pitch median filter length (in analysis hops)

inline float hzToMidi (float hz)   { return 69.0f + 12.0f * std::log2 (hz / 440.0f); }
inline float midiToHz (float midi) { return 440.0f * std::exp2 ((midi - 69.0f) / 12.0f); }

// ------------------------------------------------------------------ scales
constexpr uint16_t makeMask (std::initializer_list<int> degrees)
{
    uint16_t m = 0;
    for (int d : degrees)
        m = (uint16_t) (m | (1u << d));
    return m;
}

struct ScaleDef { const char* name; uint16_t mask; };   // bit n set = n semitones above the root is allowed

inline constexpr std::array<ScaleDef, 11> kScales {{
    { "Chromatic",        makeMask ({ 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 }) },
    { "Major",            makeMask ({ 0, 2, 4, 5, 7, 9, 11 }) },
    { "Natural Minor",    makeMask ({ 0, 2, 3, 5, 7, 8, 10 }) },
    { "Harmonic Minor",   makeMask ({ 0, 2, 3, 5, 7, 8, 11 }) },
    { "Major Pentatonic", makeMask ({ 0, 2, 4, 7, 9 }) },
    { "Minor Pentatonic", makeMask ({ 0, 3, 5, 7, 10 }) },
    { "Blues",            makeMask ({ 0, 3, 5, 6, 7, 10 }) },
    { "Dorian",           makeMask ({ 0, 2, 3, 5, 7, 9, 10 }) },
    { "Mixolydian",       makeMask ({ 0, 2, 4, 5, 7, 9, 10 }) },
    { "Lydian",           makeMask ({ 0, 2, 4, 6, 7, 9, 11 }) },
    { "Custom",           0 }   // allowed notes come from the per-note keys instead
}};

inline constexpr int kCustomScale = 10;   // index of "Custom" in kScales

// Scale mask (relative to its root) -> mask over absolute pitch classes (bit 0 = C ... bit 11 = B).
inline uint16_t absoluteMask (uint16_t scaleMask, int root)
{
    uint16_t out = 0;
    for (int pc = 0; pc < 12; ++pc)
        if ((scaleMask >> (((pc - root) % 12 + 12) % 12)) & 1u)
            out = (uint16_t) (out | (1u << pc));
    return out;
}

// ------------------------------------------------------------------ helpers
inline int nextPow2 (int v)
{
    int p = 1;
    while (p < v) p <<= 1;
    return p;
}

class Biquad
{
public:
    void setLowpass (float cutoff, float sampleRate, float q = 0.70710678f)
    {
        const float w0    = 2.0f * kPi * cutoff / sampleRate;
        const float cs    = std::cos (w0);
        const float alpha = std::sin (w0) / (2.0f * q);
        const float a0    = 1.0f + alpha;
        b0 = (1.0f - cs) * 0.5f / a0;
        b1 = (1.0f - cs) / a0;
        b2 = b0;
        a1 = -2.0f * cs / a0;
        a2 = (1.0f - alpha) / a0;
    }

    void reset() { z1 = z2 = 0.0f; }

    float process (float x)
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }

private:
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f, z1 = 0.0f, z2 = 0.0f;
};

// 4-point Hermite read from a circular buffer. 'w' is the index of the newest sample,
// 'delay' is in samples and must be >= 2.
inline float readDelayed (const float* buf, int mask, int w, float delay)
{
    const int   di = (int) delay;
    const float t  = 1.0f - (delay - (float) di);
    const int   i1 = w - di;

    const float ym1 = buf[(i1 - 2) & mask];
    const float y0  = buf[(i1 - 1) & mask];
    const float y1  = buf[ i1      & mask];
    const float y2  = buf[(i1 + 1) & mask];

    const float c1 = 0.5f * (y1 - ym1);
    const float c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
    const float c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
    return ((c3 * t + c2) * t + c1) * t + y0;
}

// ------------------------------------------------------------------ pitch detection (YIN)
class YinDetector
{
public:
    struct Result { bool voiced = false; float hz = 0.0f; float clarity = 0.0f; };

    void prepare (float sampleRate)
    {
        fs     = sampleRate;
        tauMin = std::max (2, (int) std::floor (fs / kMaxHz));
        tauMax = (int) std::ceil (fs / kMinHz) + 1;
        window = tauMax;
        cmnd.assign ((size_t) tauMax + 2, 1.0f);
    }

    int frameSize() const { return window + tauMax; }

    // x must point at frameSize() samples, oldest first.
    Result detect (const float* x, float threshold = 0.15f)
    {
        Result r;

        // silence gate on the most recent 'window' samples
        double energy = 0.0;
        for (int j = 0; j < window; ++j)
            energy += (double) x[tauMax + j] * (double) x[tauMax + j];
        if (std::sqrt (energy / (double) window) < 0.0015)
            return r;

        // difference function
        // The comparison window is anchored to the newest samples for every lag, which keeps
        // the detector's latency as low as possible.
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            const float* a = x + (tauMax - tau);
            const float* b = a + tau;
            float sum = 0.0f;
            for (int j = 0; j < window; ++j)
            {
                const float diff = a[j] - b[j];
                sum += diff * diff;
            }
            cmnd[(size_t) tau] = sum;
        }

        // cumulative mean normalised difference
        cmnd[0] = 1.0f;
        float running = 0.0f;
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            running += cmnd[(size_t) tau];
            cmnd[(size_t) tau] = running > 1e-12f ? cmnd[(size_t) tau] * (float) tau / running : 1.0f;
        }

        // first dip below threshold, then walk down to its local minimum
        int tau = -1;
        for (int t = tauMin; t < tauMax; ++t)
        {
            if (cmnd[(size_t) t] < threshold)
            {
                while (t + 1 < tauMax && cmnd[(size_t) t + 1] < cmnd[(size_t) t])
                    ++t;
                tau = t;
                break;
            }
        }
        if (tau < 0)
            return r;

        // parabolic interpolation for sub-sample accuracy
        float refined = (float) tau;
        if (tau > 1 && tau < tauMax)
        {
            const float s0 = cmnd[(size_t) tau - 1], s1 = cmnd[(size_t) tau], s2 = cmnd[(size_t) tau + 1];
            const float den = s0 - 2.0f * s1 + s2;
            if (std::abs (den) > 1e-9f)
                refined += std::clamp (0.5f * (s0 - s2) / den, -1.0f, 1.0f);
        }

        r.voiced  = true;
        r.hz      = fs / refined;
        r.clarity = 1.0f - cmnd[(size_t) tau];
        return r;
    }

private:
    float fs = 16000.0f;
    int tauMin = 2, tauMax = 250, window = 375;
    std::vector<float> cmnd;
};

// ------------------------------------------------------------------ the corrector
class PitchCorrector
{
public:
    struct Params
    {
        int      root      = 0;        // 0 = C ... 11 = B
        uint16_t scaleMask = 0x0FFF;   // see kScales
        float    retuneMs  = 20.0f;    // 0 = instant ("hard tune" effect), larger = more natural
        float    amount    = 1.0f;     // 0..1, how much of the correction is applied
        float    humanize  = 0.0f;     // 0..1, slows the retune on sustained notes so natural movement survives
    };

    void prepare (double sampleRate, int channels)
    {
        sr    = (float) sampleRate;
        numCh = std::clamp (channels, 1, 2);

        // detector runs at roughly 16 kHz
        decim  = std::max (1, (int) std::lround (sr / 16000.0f));
        dsRate = sr / (float) decim;
        const float cutoff = std::min (2000.0f, 0.45f * dsRate);
        for (auto& f : lp) f.setLowpass (cutoff, sr);

        yin.prepare (dsRate);
        frame.assign ((size_t) yin.frameSize(), 0.0f);
        histSize = nextPow2 (yin.frameSize() + 16);
        histMask = histSize - 1;
        hist.assign ((size_t) histSize, 0.0f);

        hopDecimated = 32;
        hopSeconds   = (float) (hopDecimated * decim) / sr;
        holdHops     = std::max (1, (int) std::ceil (0.030f / hopSeconds));
        decayPerHop  = std::exp (-hopSeconds / 0.030f);

        minGrain = kGrainPeriods * sr / kMaxHz;
        maxGrain = kGrainPeriods * sr / kMinHz;
        lookahead = std::max (kMinDelay, kLookaheadMs * 0.001f * sr);
        delaySize = nextPow2 ((int) (maxGrain + lookahead) + 64);
        delayMask = delaySize - 1;
        for (auto& d : delay) d.assign ((size_t) delaySize, 0.0f);

        dryDelay   = lookahead + 0.005f * sr;   // roughly the average wet-path delay
        slewCoef   = 1.0f - std::exp (-1.0f / (0.002f * sr));
        grainCoef  = 1.0f - std::exp (-1.0f / (0.025f * sr));
        voicedCoef = 1.0f - std::exp (-1.0f / (0.008f * sr));

        reset();
    }

    void reset()
    {
        for (auto& f : lp) f.reset();
        std::fill (hist.begin(), hist.end(), 0.0f);
        for (auto& d : delay) std::fill (d.begin(), d.end(), 0.0f);
        histWrite = writeIdx = decimCount = hopCount = 0;
        unvoicedHops = holdHops + 1;
        medCount = medPos = 0;
        targetNote = -1;
        heldHops = 0;
        correction = smoothedSemis = 0.0f;
        grainTarget = grainLen = std::clamp (kGrainPeriods * sr / 200.0f, minGrain, maxGrain);
        voicedTarget = voicedGain = 0.0f;
        phi = 0.5f;
        detectedMidi = targetMidi = -1.0f;
    }

    void setParams (const Params& p) { params = p; }

    int getLatencySamples() const { return (int) dryDelay; }

    // for the UI
    float getDetectedMidi() const { return detectedMidi; }
    float getTargetMidi()   const { return targetMidi; }
    bool  isVoiced()        const { return unvoicedHops <= holdHops; }

    // in-place processing; 1 or 2 channels
    void process (float* const* ch, int channels, int numSamples)
    {
        const int nc = std::min (channels, numCh);
        if (nc <= 0) return;

        for (int n = 0; n < numSamples; ++n)
        {
            float mono = 0.0f;
            for (int c = 0; c < nc; ++c) mono += ch[c][n];
            feedDetector (mono / (float) nc);

            smoothedSemis += slewCoef   * (correction   - smoothedSemis);
            grainLen      += grainCoef  * (grainTarget  - grainLen);
            voicedGain    += voicedCoef * (voicedTarget - voicedGain);

            const float ratio = std::exp2 (smoothedSemis * (1.0f / 12.0f));

            // The read delay changes by (1 - ratio) samples per sample; that is the pitch shift.
            phi += (1.0f - ratio) / grainLen;
            phi -= std::floor (phi);
            float phi2 = phi + 0.5f;
            if (phi2 >= 1.0f) phi2 -= 1.0f;

            const float w1 = 0.5f - 0.5f * std::cos (2.0f * kPi * phi);   // Hann crossfade, w1 + w2 = 1
            const float w2 = 1.0f - w1;
            const float d1 = lookahead + phi  * grainLen;
            const float d2 = lookahead + phi2 * grainLen;

            for (int c = 0; c < nc; ++c)
            {
                float* buf = delay[(size_t) c].data();
                buf[writeIdx] = ch[c][n];

                const float wet = w1 * readDelayed (buf, delayMask, writeIdx, d1)
                                + w2 * readDelayed (buf, delayMask, writeIdx, d2);
                const float dry = readDelayed (buf, delayMask, writeIdx, dryDelay);

                ch[c][n] = dry + voicedGain * (wet - dry);
            }
            writeIdx = (writeIdx + 1) & delayMask;
        }
    }

private:
    void feedDetector (float x)
    {
        const float f = lp[1].process (lp[0].process (x));
        if (++decimCount < decim) return;
        decimCount = 0;

        hist[(size_t) histWrite] = f;
        histWrite = (histWrite + 1) & histMask;

        if (++hopCount >= hopDecimated)
        {
            hopCount = 0;
            analyse();
        }
    }

    bool isAllowed (int note) const
    {
        const int pc = ((note - params.root) % 12 + 12) % 12;
        return ((params.scaleMask >> pc) & 1u) != 0;
    }

    int nearestAllowed (float midi) const
    {
        const int c = (int) std::lround (midi);
        int best = c;
        float bestDist = 1.0e9f;
        for (int n = c - 3; n <= c + 3; ++n)
        {
            if (! isAllowed (n)) continue;
            const float dist = std::abs (midi - (float) n);
            if (dist < bestDist) { bestDist = dist; best = n; }
        }
        return best;
    }

    int chooseTarget (float midi)
    {
        int best = nearestAllowed (midi);
        // hysteresis: stick with the current note unless the new one is clearly closer
        if (targetNote >= 0 && best != targetNote && isAllowed (targetNote))
        {
            const float distCur = std::abs (midi - (float) targetNote);
            const float distNew = std::abs (midi - (float) best);
            if (distNew + 0.12f > distCur)
                best = targetNote;
        }
        if (best != targetNote)
            heldHops = 0;               // a new note started
        return targetNote = best;
    }

    float pushAndGetMedian (float v)
    {
        medBuf[(size_t) medPos] = v;
        medPos = (medPos + 1) % kMedianLen;
        medCount = std::min (medCount + 1, kMedianLen);
        std::array<float, kMedianLen> tmp = medBuf;
        std::nth_element (tmp.begin(), tmp.begin() + medCount / 2, tmp.begin() + medCount);
        return tmp[(size_t) (medCount / 2)];
    }

    void analyse()
    {
        const int n = yin.frameSize();
        for (int i = 0; i < n; ++i)
            frame[(size_t) i] = hist[(size_t) ((histWrite + histSize - n + i) & histMask)];

        const auto res = yin.detect (frame.data());

        if (res.voiced)
        {
            unvoicedHops = 0;
            const float m = pushAndGetMedian (hzToMidi (res.hz));
            detectedMidi  = m;

            // With no notes allowed there is nothing to snap to: leave the voice untouched.
            float desired = 0.0f;
            if (params.scaleMask != 0)
            {
                const int target = chooseTarget (m);
                targetMidi = (float) target;
                desired = ((float) target - m) * params.amount;
            }
            else
            {
                targetNote = -1;
                targetMidi = m;
            }
            ++heldHops;

            // Humanize: the longer a note is held, the slower the retune (up to +120 ms), so the
            // natural drift and vibrato of sustained notes comes through while short notes still snap.
            const float held = (float) heldHops * hopSeconds;
            const float u    = std::clamp ((held - 0.10f) / 0.40f, 0.0f, 1.0f);
            const float ramp = u * u * (3.0f - 2.0f * u);
            const float effMs = params.retuneMs + params.humanize * 120.0f * ramp;

            const float a = effMs < 1.0f ? 1.0f : 1.0f - std::exp (-hopSeconds * 1000.0f / effMs);
            correction += a * (desired - correction);

            grainTarget  = std::clamp (kGrainPeriods * sr / midiToHz (m), minGrain, maxGrain);
            voicedTarget = 1.0f;
        }
        else
        {
            if (unvoicedHops <= holdHops) ++unvoicedHops;
            if (unvoicedHops > holdHops)
            {
                voicedTarget = 0.0f;
                correction  *= decayPerHop;
                medCount = medPos = 0;
                targetNote = -1;
                heldHops = 0;
                detectedMidi = targetMidi = -1.0f;
            }
        }
    }

    Params params;

    float sr = 44100.0f, dsRate = 16000.0f;
    int numCh = 2, decim = 3;

    // detector
    Biquad lp[2];
    YinDetector yin;
    std::vector<float> frame, hist;
    int histSize = 1024, histMask = 1023, histWrite = 0;
    int decimCount = 0, hopCount = 0, hopDecimated = 32;
    float hopSeconds = 0.004f;
    int holdHops = 8, unvoicedHops = 9;
    float decayPerHop = 0.9f;

    // tracking
    std::array<float, kMedianLen> medBuf {};
    int medCount = 0, medPos = 0;
    int targetNote = -1;
    int heldHops = 0;
    float correction = 0.0f, smoothedSemis = 0.0f;
    float detectedMidi = -1.0f, targetMidi = -1.0f;

    // shifter
    std::array<std::vector<float>, 2> delay;
    int delaySize = 4096, delayMask = 4095, writeIdx = 0;
    float minGrain = 96.0f, maxGrain = 1400.0f;
    float grainTarget = 480.0f, grainLen = 480.0f, phi = 0.5f;
    float voicedTarget = 0.0f, voicedGain = 0.0f;
    float dryDelay = 220.0f, lookahead = 350.0f;
    float slewCoef = 0.01f, grainCoef = 0.001f, voicedCoef = 0.01f;
};

} // namespace monktune
