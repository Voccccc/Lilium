// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include <numbers>

namespace acoustics {
// Preserve the mid signal. Only allow a band of the existing side signal
// through when the local stereo statistics support independent information.
class Space {
  struct Band {
    struct State {
      double a = 0, b = 0;
      double run(double x, double g, double u, double v) noexcept {
        double y = g * x + a;
        a = b - u * y;
        b = -g * x - v * y;
        return y;
      }
    } mid, side;
    double g = 0, u = 0, v = 0, mm = 0, ss = 0, ms = 0, amount = 0, target = 0;
    void tune(double hz, double rate, double q) {
      const double w = 2 * std::numbers::pi * hz / rate;
      const double alpha = std::sin(w) / (2 * q);
      g = alpha / (1 + alpha);
      u = -2 * std::cos(w) / (1 + alpha);
      v = (1 - alpha) / (1 + alpha);
    }
    double analyze(double m, double s, double k) noexcept {
      double x = mid.run(m, g, u, v), y = side.run(s, g, u, v);
      mm += k * (x * x - mm);
      ss += k * (y * y - ss);
      ms += k * (x * y - ms);
      return y;
    }
    double confidence() const noexcept {
      // A single panned source is rank one even if it has a large side.
      double independence = unit(1 - ms * ms / (mm * ss + 1e-24));
      double share = ss / (mm + ss + 1e-18);
      return independence * unit((share - .002) / .028) *
             unit((.39 - share) / .25) * unit((mm + ss) * 1e8);
    }
  } lower, upper;
  double slow = 0, quick = 0, rise = 0, fall = 0, step = 0;
  double midPower = 0, sidePower = 0, instant = 0, wet = 0;
  int countdown = 0, interval = 1, quiet = 0;
  double reserve = 1;
  static double unit(double x) noexcept { return std::clamp(x, 0., 1.); }
  void clearHistory() noexcept {
    lower.mid = lower.side = upper.mid = upper.side = {};
    midPower = sidePower = instant = 0;
    lower.mm = lower.ss = lower.ms = lower.amount = lower.target = 0;
    upper.mm = upper.ss = upper.ms = upper.amount = upper.target = 0;
    countdown = 0;
    reserve = 1;
  }

public:
  void start(int hz) noexcept {
    *this = Space{};
    double rate = std::max(8000, hz);
    auto coeff = [rate](double seconds) {
      return -std::expm1(-1 / (seconds * rate));
    };
    slow = coeff(.085);
    quick = coeff(.002);
    rise = coeff(.095);
    fall = coeff(.012);
    interval = std::max(1, hz / 1000);
    step = 1 / (.035 * rate);
    lower.tune(780, rate, .92);
    upper.tune(std::min(3300., .36 * rate), rate, .95);
  }
  void process(float *data, int frames, bool on) noexcept {
    if (!on && wet == 0)
      return;
    for (int i = 0; i < frames; ++i, data += 2) {
      double l = data[0], r = data[1], m = .5 * (l + r), s = .5 * (l - r);
      wet = unit(wet + (on ? step : -step));
      if (!on && wet == 0) {
        clearHistory();
        return;
      }
      // Avoid subnormal filter tails on long digital pauses.
      if (l == 0 && r == 0) {
        if (quiet >= interval * 40)
          continue;
        if (++quiet == interval * 40) {
          clearHistory();
          continue;
        }
      } else
        quiet = 0;
      double lo = lower.analyze(m, s, slow), hi = upper.analyze(m, s, slow);
      midPower += slow * (m * m - midPower);
      sidePower += slow * (s * s - sidePower);
      instant += quick * (m * m + s * s - instant);
      if (--countdown <= 0) {
        countdown = interval;
        double power = midPower + sidePower;
        double width = sidePower / (power + 1e-18);
        double room = unit((.42 - width) / .24);
        double steady = unit((3.5 - instant / (power + 1e-15)) * .5);
        lower.target = .19 * room * steady * lower.confidence();
        upper.target = .25 * room * steady * upper.confidence();
      }
      for (auto b : {&lower, &upper})
        b->amount +=
            (b->target - b->amount) * (b->target > b->amount ? rise : fall);
      double correction =
          wet * wet * (3 - 2 * wet) * (lo * lower.amount + hi * upper.amount);
      // Withdraw only the addition as sample headroom disappears. Never
      // attenuate the dry signal or drive an upstream overload harder.
      double margin = 1 - std::max(std::abs(l), std::abs(r));
      // Back off on abrupt attacks and recover slowly so consecutive
      // peaks do not repeatedly switch the effect in and out.
      double crest =
          unit(2 - (m * m + s * s) / (16 * (midPower + sidePower) + 1e-12));
      reserve =
          std::min({unit(margin * 8), crest, reserve + rise * (1 - reserve)});
      correction *= reserve * unit((m * m + s * s) * 1e12);
      correction =
          std::clamp(correction, -std::max(0., margin), std::max(0., margin));
      data[0] = float(l + correction);
      data[1] = float(r - correction);
    }
  }
};
} // namespace acoustics
