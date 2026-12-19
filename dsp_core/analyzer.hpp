// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <complex>
#include <algorithm>
#include <memory>
#include <cstdint>
namespace deep::dsp {
constexpr unsigned fftSize = 4096;
using Word = std::uint64_t;
struct Tap {
    static_assert(std::atomic<Word>::is_always_lock_free);
    // About 5.46 seconds at 48 kHz. Allocate once outside process().
    std::array<std::atomic<Word>, 262144> samples{};
    std::atomic<Word> end{}, rate{48000};
    void push(const float* l, const float* r, int n) noexcept {
        Word p = end.load(std::memory_order_relaxed);
        for (int i = 0; i < n; ++i)
            samples[p++ % samples.size()].store(std::bit_cast<Word>(std::array<float, 2>{l[i], r[i]}),
                                                std::memory_order_relaxed);
        end.store(p, std::memory_order_release);
    }
};
struct Analysis {
    using C = std::complex<double>;
    std::array<C, fftSize> signal{}, bins{};
    std::array<double, fftSize / 2> db{};
    Word last = 0;
    double rate = 48000, correlation = 0, peak = 0;
    bool update(const Tap& t) {
        Word p = t.end.load(std::memory_order_acquire);
        if (p == last)
            return false;
        rate = t.rate.load();
        double ll = 0, rr = 0, lr = 0;
        peak = 0;
        for (unsigned i = 0; i < fftSize; i++) {
            auto [l, r] = std::bit_cast<std::array<float, 2>>(
                t.samples[(p - fftSize + i) % t.samples.size()].load(std::memory_order_relaxed));
            signal[i] = {l, r};
            peak = std::max({peak, std::abs(double(l)), std::abs(double(r))});
            ll += l * l;
            rr += r * r;
            lr += l * r;
            bins[i] = signal[i] * (.5 - .5 * cos(2 * M_PI * i / fftSize));
        }
        if (t.end.load() - p > t.samples.size() - fftSize)
            return false;
        last = p;
        correlation = ll * rr > 1e-20 ? std::clamp(lr / sqrt(ll * rr), -1., 1.) : 0;
        for (unsigned i = 1, j = 0; i < fftSize; i++) {
            unsigned bit = fftSize / 2;
            while (j & bit) {
                j ^= bit;
                bit >>= 1;
            }
            j ^= bit;
            if (i < j)
                std::swap(bins[i], bins[j]);
        }
        for (unsigned n = 2; n <= fftSize; n *= 2) {
            C step = std::polar(1., -2 * M_PI / n);
            for (unsigned i = 0; i < fftSize; i += n) {
                C w = 1;
                for (unsigned j = i; j < i + n / 2; j++) {
                    C b = w * bins[j + n / 2];
                    bins[j + n / 2] = bins[j] - b;
                    bins[j] += b;
                    w *= step;
                }
            }
        }
        // Packed real channels, RMS of their two amplitude spectra.
        for (unsigned i = 1; i < db.size(); i++)
            db[i] =
                10 * log10(1e-16 + 4 * (norm(bins[i]) + norm(bins[fftSize - i])) / (fftSize * fftSize));
        return true;
    }
};
} // namespace deep::dsp
