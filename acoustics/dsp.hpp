// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "contour.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace acoustics {

struct Settings {
  bool restore = false, clarity = false, depth = false, balance = false,
       eq = false, replay = false;
  float frequency = 1000, q = 1, gain = 0, replayDb = 0;
  float depthAmount = 5;
  bool graphic = false;
  std::array<float, 10> bands{};
  bool space = false;
  contour::Selection tuning{};
  bool operator==(const Settings &) const = default;
};

class Processor {
  enum class Kind { high, band, peak, graphicPeak };
  struct Filter {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    double z1[2]{}, z2[2]{};

    void setup(Kind kind, double rate, double hz, double q, double db = 0) {
      // Graphic centers have already passed a strict Nyquist check.
      const double ratio = hz / rate;
      const double w =
          2 * std::numbers::pi *
          (kind == Kind::graphicPeak ? ratio : std::min(ratio, .46));
      const double c = std::cos(w), alpha = std::sin(w) / (2 * q);
      const double A = std::pow(10., db / 40);
      const double scale = 1 / (1 + alpha / A);
      a1 = -2 * c * scale;
      a2 = (1 - alpha / A) * scale;
      switch (kind) {
      case Kind::graphicPeak:
      case Kind::peak:
        b0 = (1 + alpha * A) * scale;
        b1 = a1;
        b2 = (1 - alpha * A) * scale;
        break;
      case Kind::band:
        b0 = alpha * scale;
        b1 = 0;
        b2 = -b0;
        break;
      case Kind::high:
        b0 = b2 = (1 + c) * .5 * scale;
        b1 = -2 * b0;
        break;
      }
    }
    double run(int ch, double x) {
      const double y = b0 * x + z1[ch];
      z1[ch] = b1 * x - a1 * y + z2[ch];
      z2[ch] = b2 * x - a2 * y;
      return y;
    }
  };

  Settings s;
  Filter bass, presence, equalizer, source[2], detector[4], synthesis[4];
  std::array<Filter, 10> graphic;
  int activeBands = 0;
  double headroom = 1;
  // Reserve the combined boost at this client rate. Include tone controls
  // in both halves of A/B. The linked peak follower catches transients.
  void calibrate(double rate) {
    const auto &p = s.tuning.plan;
    if (!p.count)
      return;
    double maximum = 0;
    for (int j = 0; j <= 320; ++j) {
      double f = 10 * std::pow(rate * .049, j / 320.);
      double t = contour::tangent(f, rate);
      auto db = [&](contour::Peak b) {
        return b.response(
            t, contour::tangent(std::min(b.frequency, rate * .46), rate));
      };
      double tone = 0;
      if (s.depth)
        tone += db({75, .55, .9 * std::min(s.depthAmount, 10.f)});
      if (s.clarity)
        tone += db({3600, .7, 2.2});
      double sum = 0;
      for (int i = 0; i < p.count; i++)
        if (p.peaks[i].frequency < rate * .46)
          sum += db(p.peaks[i]);
      maximum = std::max(maximum, tone + std::max(0., sum));
    }
    headroom = std::pow(10., -(maximum + .4) / 20);
    if (!s.tuning.compare)
      for (int i = 0; i < p.count; i++) {
        auto b = p.peaks[i];
        if (b.frequency < rate * .46)
          graphic[activeBands++].setup(Kind::peak, rate, b.frequency, b.q,
                                       b.db);
      }
  }
  int peakFrames = 0;
  double previousPeak = 0, windowPeak = 0, protection = 1;
  double replayGain, fast, slow, slew;
  double level = 0, trim = 1, midPower = 0, airPower = 0, instant = 0, mix = 0;
  int hold = 0, guard;

  static double unit(double x) { return std::clamp(x, 0., 1.); }

  double protect(double left, double right) {
    // Link both channels. Keep at least one full window of peak history
    // so gain stays steady between successive bass crests.
    if (peakFrames == guard) {
      previousPeak = windowPeak;
      windowPeak = 0;
      peakFrames = 0;
    }
    ++peakFrames;
    windowPeak = std::max({windowPeak, std::abs(left), std::abs(right)});
    const double peak = std::max(previousPeak, windowPeak);
    const double ceiling = peak > .985 ? .985 / peak : 1;
    protection = std::min(ceiling, protection + slew * (1 - protection));
    return protection;
  }
  static double cascade(Filter (&stages)[4], int ch, double x) {
    for (auto &f : stages)
      x = f.run(ch, x);
    return x;
  }

  void extend(double (&v)[2], double power) {
    // Compare existing upper treble to the band supplying new harmonics.
    // Both ears share the gate to preserve the stereo image.
    double mid[2], mp = 0, hp = 0;
    for (int ch = 0; ch < 2; ++ch) {
      mid[ch] = source[1].run(ch, source[0].run(ch, v[ch]));
      const double h = cascade(detector, ch, v[ch]);
      mp += mid[ch] * mid[ch];
      hp += h * h;
    }
    instant += fast * (power - instant);
    midPower += slow * (mp - midPower);
    airPower += slow * (hp - airPower);
    if (instant > 4 * level + 1e-10 || instant < 1e-10 || hp > .04 * midPower)
      hold = guard;
    if (hold > 0)
      --hold;
    const double target = hold
                              ? 0
                              : unit(1 - airPower / (.001 * midPower + 1e-18)) *
                                    unit((midPower - 1e-9) * 1e7);
    mix += (target < mix ? fast : slow) * (target - mix);
    for (int ch = 0; ch < 2; ++ch) {
      // Bounded odd waveshaping followed by steep high-pass filtering.
      const double x = mid[ch], x2 = x * x;
      const double harmonic = x * x2 / (x2 + midPower + 1e-10);
      const double air = cascade(synthesis, ch, harmonic);
      if (!hold)
        v[ch] += .28 * mix * air;
    }
  }

public:
  Processor(int processingRate, Settings settings) : s(settings) {
    const double rate = std::max(8000, processingRate);
    s.restore = s.restore && rate >= 44100;
    fast = -std::expm1(-1 / (rate * .002));
    slow = -std::expm1(-1 / (rate * .045));
    slew = -std::expm1(-1 / (rate * .65));
    guard = int(rate * .06);
    replayGain =
        s.replay ? std::pow(10., std::clamp(s.replayDb, -60.f, 30.f) / 20.) : 1;
    equalizer.setup(Kind::peak, rate, std::max(10.f, s.frequency),
                    std::clamp(s.q, .1f, 20.f),
                    std::clamp(s.gain, -24.f, 24.f));
    s.depth = s.depth && s.depthAmount > 0;
    if (s.depth)
      bass.setup(Kind::peak, rate, 75, .55, .9 * std::min(s.depthAmount, 10.f));
    if (s.tuning.enabled()) {
      s.graphic = s.eq = false;
      calibrate(rate);
    }
    if (s.graphic) {
      constexpr int centers[]{31,   62,   125,  250,  500,
                              1000, 2000, 4000, 8000, 16000};
      for (int i = 0; i < 10; ++i) {
        const double gain = std::clamp(s.bands[i], -12.f, 12.f);
        if (gain != 0 && 2 * centers[i] < rate)
          graphic[activeBands++].setup(Kind::graphicPeak, rate, centers[i],
                                       std::numbers::sqrt2, gain);
      }
    }
    presence.setup(Kind::peak, rate, 3600, .7, 2.2);
    for (auto &f : source)
      f.setup(Kind::band, rate, 6300, 1.6);
    for (int i = 0; i < 4; ++i) {
      // Eighth-order Butterworth section Qs, low Q first.
      const double q = .5 / std::cos((2 * i + 1) * std::numbers::pi / 16);
      detector[i].setup(Kind::high, rate, 15500, q);
      synthesis[i].setup(Kind::high, rate, 15500, q);
    }
  }

  void process(float *interleavedStereo, int frames) {
    if (!(s.restore || s.clarity || s.depth || s.balance || s.eq || s.replay ||
          activeBands || headroom != 1))
      return;
    for (int i = 0; i < frames; ++i, interleavedStereo += 2) {
      double v[2]{interleavedStereo[0], interleavedStereo[1]};
      if (s.restore || s.balance) {
        const double power = .5 * (v[0] * v[0] + v[1] * v[1]);
        level += slow * (power - level);
        if (s.restore)
          extend(v, power);
        if (s.balance) {
          // Slow, partial correction toward -18 dB RMS, frozen in pauses.
          if (level > 1e-7) {
            const double target =
                std::clamp(std::sqrt(std::sqrt(.01585 / level)), .63, 1.58);
            trim += slew * (target - trim);
          }
        }
      }
      for (int ch = 0; ch < 2; ++ch) {
        double &x = v[ch];
        if (s.clarity)
          x = presence.run(ch, x);
        if (s.depth)
          x = bass.run(ch, x);
        if (s.eq)
          x = equalizer.run(ch, x);
        for (int j = 0; j < activeBands; ++j)
          x = graphic[j].run(ch, x);
        x *= trim * replayGain * headroom;
      }
      const double scale =
          (s.depth || activeBands || headroom != 1) ? protect(v[0], v[1]) : 1;
      for (int ch = 0; ch < 2; ++ch)
        interleavedStereo[ch] = float(scale * v[ch]);
    }
  }
};

} // namespace acoustics
