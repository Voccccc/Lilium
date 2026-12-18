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
      // A wide band can coexist with a narrow mix. Keep some information
      // from that band, but never expand a mostly anti-phase region.
      return unit(independence * 1.45) * unit((share - .0005) / .009) *
             unit((.68 - share) / .34) * unit((mm + ss) * 1e8);
    }
  } lower, upper;
  double slow = 0, quick = 0, rise = 0, fall = 0, step = 0, scene = 0;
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
    slow = coeff(.14);
    scene = coeff(.48);
    quick = coeff(.004);
    rise = coeff(.065);
    fall = coeff(.045);
    interval = std::max(1, hz / 1000);
    step = 1 / (.035 * rate);
    lower.tune(920, rate, .93);
    upper.tune(std::min(3900., .36 * rate), rate, .72);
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
      midPower += scene * (m * m - midPower);
      sidePower += scene * (s * s - sidePower);
      instant += quick * (m * m + s * s - instant);
      if (--countdown <= 0) {
        countdown = interval;
        double power = midPower + sidePower;
        double width = sidePower / (power + 1e-18);
        double room = unit((.42 - width) / .21);
        room = room * room * (3 - 2 * room);
        // Ease back on attacks without resetting the width on every hit.
        double steady = 1 - .32 * unit((instant / (power + 1e-15) - 3) * .25);
        lower.target = .56 * room * steady * lower.confidence();
        upper.target = .76 * room * steady * upper.confidence();
      }
      for (auto b : {&lower, &upper})
        b->amount +=
            (b->target - b->amount) * (b->target > b->amount ? rise : fall);
      double correction =
          wet * wet * (3 - 2 * wet) * (lo * lower.amount + hi * upper.amount);
      // Withdraw only the addition as sample headroom disappears. Never
      // attenuate the dry signal or drive an upstream overload harder.
      const double margin =
          std::max(0., 1 - std::max(std::abs(l), std::abs(r)));
      reserve += rise * (1 - reserve);
      const double demand = std::abs(correction);
      if (demand > 0 && margin < 1.25 * demand)
        reserve = std::min(reserve, .8 * margin / demand);
      correction *= reserve * unit((m * m + s * s) * 1e12);
      data[0] = float(l + correction);
      data[1] = float(r - correction);
    }
  }
};
} // namespace acoustics
