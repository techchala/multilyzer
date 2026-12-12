// SpectrumEngine.h — FFT + per-track smoothing, no JUCE dependency.
#pragma once
#include "SharedHub.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace msa
{
class Fft
{
public:
    explicit Fft (int order) { setOrder (order); }

    void setOrder (int order)
    {
        order_ = order; n_ = 1 << order;
        rev_.assign ((size_t) n_, 0);
        for (int i = 0; i < n_; ++i)
        {
            int r = 0;
            for (int b = 0; b < order; ++b) if (i & (1 << b)) r |= 1 << (order - 1 - b);
            rev_[(size_t) i] = r;
        }
        cos_.resize ((size_t) n_ / 2); sin_.resize ((size_t) n_ / 2);
        for (int i = 0; i < n_ / 2; ++i)
        {
            const double a = -2.0 * 3.14159265358979323846 * i / n_;
            cos_[(size_t) i] = (float) std::cos (a);
            sin_[(size_t) i] = (float) std::sin (a);
        }
    }
    int size() const { return n_; }

    void forward (float* re, float* im) const
    {
        for (int i = 0; i < n_; ++i)
        {
            const int j = rev_[(size_t) i];
            if (j > i) { std::swap (re[i], re[j]); std::swap (im[i], im[j]); }
        }
        for (int len = 2; len <= n_; len <<= 1)
        {
            const int half = len >> 1, step = n_ / len;
            for (int i = 0; i < n_; i += len)
                for (int k = 0; k < half; ++k)
                {
                    const float wr = cos_[(size_t) (k * step)], wi = sin_[(size_t) (k * step)];
                    const int a = i + k, b = a + half;
                    const float tr = re[b] * wr - im[b] * wi;
                    const float ti = re[b] * wi + im[b] * wr;
                    re[b] = re[a] - tr; im[b] = im[a] - ti;
                    re[a] += tr;        im[a] += ti;
                }
        }
    }
private:
    int order_ = 0, n_ = 0;
    std::vector<int> rev_;
    std::vector<float> cos_, sin_;
};

struct TrackSpectrum
{
    bool  active = false;
    float sampleRate = 44100.f;
    std::vector<float> db;           // n/2 bins, smoothed, no tilt applied
};

class SpectrumEngine
{
public:
    static constexpr float kFloorDb = -120.f;

    SpectrumEngine() : fft_ (13) { setOrder (13); }

    void setOrder (int order)
    {
        if (order == order_ && ! window_.empty()) return;
        order_ = order; fft_.setOrder (order);
        const int n = fft_.size();
        window_.resize ((size_t) n); re_.assign ((size_t) n, 0.f); im_.assign ((size_t) n, 0.f);
        double sum = 0;
        for (int i = 0; i < n; ++i)
        {
            window_[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * 3.14159265358979323846 * i / n));
            sum += window_[(size_t) i];
        }
        norm_ = (float) (2.0 / sum);
        for (auto& t : spectra) { t.db.assign ((size_t) n / 2, kFloorDb); t.active = false; }
    }
    int fftSize() const { return fft_.size(); }

    /** Analyse every active slot. dt = seconds since the last call. */
    void update (const Hub& hub, float decayDbPerSec, float dt)
    {
        const int n = fft_.size();
        for (int s = 0; s < kMaxSlots; ++s)
        {
            TrackSpectrum& t = spectra[s];
            t.active = hub.isActive (s);
            if (! t.active) { std::fill (t.db.begin(), t.db.end(), kFloorDb); continue; }

            const uint32_t sr = hub.data()->slots[s].sampleRate.load();
            t.sampleRate = sr > 0 ? (float) sr : 44100.f;
            if (! hub.readLatest (s, re_.data(), n)) { t.active = false; continue; }

            for (int i = 0; i < n; ++i) { re_[(size_t) i] *= window_[(size_t) i]; im_[(size_t) i] = 0.f; }
            fft_.forward (re_.data(), im_.data());

            const float fall = decayDbPerSec * dt;
            for (int k = 0; k < n / 2; ++k)
            {
                const float mag = std::sqrt (re_[(size_t) k] * re_[(size_t) k]
                                           + im_[(size_t) k] * im_[(size_t) k]) * norm_;
                const float db = 20.f * std::log10 (std::max (mag, 1e-6f));
                float& cur = t.db[(size_t) k];
                cur = db > cur ? cur + (db - cur) * 0.6f : std::max (db, cur - fall);
            }
        }
    }

    TrackSpectrum spectra[kMaxSlots];

private:
    int order_ = 0;
    Fft fft_;
    std::vector<float> window_, re_, im_;
    float norm_ = 1.f;
};
} // namespace msa
