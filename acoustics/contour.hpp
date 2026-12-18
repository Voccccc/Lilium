// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string>

namespace acoustics::contour {
using Curve = std::array<double, 55>;
struct Model {
  const wchar_t *brand, *series, *name;
  bool direct;
  std::array<short, 55> db10;
};
inline constexpr Model models[] = {
#include "profiles.inc"
};
inline bool valid(int i) { return i >= 0 && i < int(std::size(models)); }
inline std::wstring title(int i) {
  if (!valid(i))
    return L"Choose headphones";
  auto &m = models[i];
  return std::wstring(m.brand) + L" " + m.name + (m.direct ? L" · SBAF" : L"");
}
enum { Harman = -1, Neutral = -2, Warm = -3, Bass = -4, Bright = -5 };
inline const wchar_t *preferences[] = {L"Harman", L"Neutral", L"Warm",
                                       L"Bass lift", L"Bright"};
inline bool compatible(int i, int j) {
  return valid(i) && (valid(j) ? models[i].direct == models[j].direct
                               : j >= Bright && j <= Harman &&
                                     !(models[i].direct && j == Harman));
}
inline std::wstring targetName(int j) {
  return j >= Bright && j <= Harman ? preferences[-1 - j] : title(j);
}
inline int find(const std::wstring &s) {
  for (int j = Bright; j < int(std::size(models)); ++j)
    if (targetName(j) == s)
      return j;
  return -99;
}
inline double hz(int i) { return 20 * std::exp2(i / 6.); }
inline double target(int i, int j, int k) {
  if (valid(j))
    return models[j].db10[k] * .1;
  const double f = hz(k), bass = 1 / (1 + std::pow(f / 110, 3)),
               air = 1 / (1 + std::pow(2300 / f, 2));
  // SBAF's compensated zero already represents its own neutral reference.
  const double neutral = models[i].direct ? 0 : -5.5 * bass;
  switch (j) {
  case Harman:
    return 0;
  case Warm:
    return neutral + 4 / (1 + std::pow(f / 240, 2)) - 1.5 * air;
  case Bass:
    return neutral + 7 * bass;
  case Bright:
    return neutral + 2 * air;
  default:
    return neutral;
  }
}
struct Peak {
  double frequency = 0, q = 1, db = 0;
  bool operator==(const Peak &) const = default;
  // Exact digital peaking response in the bilinear transform domain.
  double response(double tangent, double center) const {
    double x = q * (tangent / center - center / tangent);
    double a = std::pow(10., db / 20);
    return 10 * std::log10((x * x + a) / (x * x + 1 / a));
  }
};
struct Plan {
  std::array<Peak, 8> peaks{};
  int count = 0;
  Curve correction{};
  bool operator==(const Plan &) const = default;
};
inline double tangent(double f, double rate = 48000) {
  return std::tan(std::numbers::pi * f / rate);
}
// Select a sparse bank by weighted matching pursuit. Fit the exact cascaded
// response on the last passes. Reduce confidence above the pinna region.
inline Plan fit(int source, int goal, int amount) {
  Plan plan;
  if (!compatible(source, goal) || goal == source || amount <= 0)
    return plan;
  Curve error{}, w{}, grid{};
  for (int k = 0; k < 55; k++) {
    double f = hz(k);
    double limit = f > 6000 ? 2 : f > 4200 ? 4 : 6;
    error[k] = std::clamp(target(source, goal, k) - .1 * models[source].db10[k],
                          -9., limit) *
               std::min(amount, 100) / 100.;
    w[k] = f > 8000 ? .12 : f > 5000 ? .45 : 1;
    grid[k] = tangent(f);
  }
  auto update = [&](Peak p, double sign) {
    double t = tangent(p.frequency);
    for (int k = 0; k < 55; k++)
      error[k] -= sign * p.response(grid[k], t);
  };
  for (int n = 0; n < 8; n++) {
    Peak best;
    double score = .03;
    for (int i = 1; i <= 51; i++) {
      for (double q : {.5, 1., 1.75, 2.8}) {
        if (i >= 46 && q > 1.75)
          continue;
        double dot = 0, power = .08;
        for (int k = 0; k < 55; k++) {
          double x = q * (grid[k] / grid[i] - grid[i] / grid[k]),
                 v = 1 / (1 + x * x);
          dot += w[k] * v * error[k];
          power += w[k] * v * v;
        }
        double g = std::clamp(dot / power, -8., 5.);
        double improvement = g * (2 * dot - g * power);
        if (improvement > score) {
          score = improvement;
          best = {hz(i), q, g};
        }
      }
    }
    if (!best.frequency)
      break;
    plan.peaks[plan.count++] = best;
    update(best, 1);
  }
  for (int pass = 0; pass < 4; pass++) {
    for (int i = 0; i < plan.count; i++) {
      auto &p = plan.peaks[i];
      update(p, -1);
      double dot = 0, power = .025, t = tangent(p.frequency);
      for (int k = 0; k < 55; k++) {
        double x = p.q * (grid[k] / t - t / grid[k]), v = 1 / (1 + x * x);
        dot += w[k] * v * error[k];
        power += w[k] * v * v;
      }
      p.db = std::clamp(dot / power, -8., 5.);
      update(p, 1);
    }
  }
  for (int pass = 0; pass < 3; pass++) {
    plan.correction.fill(0);
    double scale = 1;
    for (int k = 0; k < 55; k++) {
      double &v = plan.correction[k];
      for (int i = 0; i < plan.count; i++) {
        auto &p = plan.peaks[i];
        v += p.response(grid[k], tangent(p.frequency));
      }
      if (v > 5.9)
        scale = std::min(scale, 5.9 / v);
      if (v < -9.9)
        scale = std::min(scale, -9.9 / v);
    }
    if (scale == 1 || pass == 2)
      break;
    for (auto &p : plan.peaks)
      p.db *= scale;
  }
  return plan;
}
struct Selection {
  int source = -1, goal = Harman, amount = 80;
  bool selected = false, compare = false;
  Plan plan{};
  bool operator==(const Selection &) const = default;
  bool enabled() const { return selected && compatible(source, goal); }
  void refresh() {
    amount = std::clamp(amount, 0, 100);
    plan = fit(source, goal, amount);
  }
};
} // namespace acoustics::contour
