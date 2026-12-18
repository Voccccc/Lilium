// SPDX-License-Identifier: GPL-3.0-only
#include "live.hpp"
#include <cstdlib>
#include <iostream>
#include <vector>
using namespace acoustics;
using namespace acoustics::contour;
void check(bool b, const char *what) {
  if (!b) {
    std::cerr << what << std::endl;
    std::exit(1);
  }
}
int main() {
  double before = 0, after = 0, worst = 0;
  int samples = 0, changed = 0;
  for (int i = 0; valid(i); i++) {
    check(find(title(i)) == i, "unique model");
    int j = models[i].direct ? Neutral : Harman;
    auto p = fit(i, j, 100);
    check(p.count <= 8 && fit(i, i, 100).count == 0 && fit(i, j, 0).count == 0,
          "bounds");
    double a = 0, b = 0;
    for (int k = 4; k < 50; k++) {
      double e = .1 * models[i].db10[k] - target(i, j, k);
      a += e * e;
      b += std::pow(e + p.correction[k], 2);
      worst = std::max(worst, p.correction[k]);
      samples++;
    }
    if (b < a)
      changed++;
    before += a;
    after += b;
  }
  std::cout << "Profiles improved " << changed << " RMS "
            << sqrt(before / samples) << " -> " << sqrt(after / samples)
            << " maximum boost " << worst << std::endl;
  check(after < .30 * before && worst < 6.01 &&
            changed == int(std::size(models)),
        "fit");
  // Exercise every preference plus both measured and estimated emulation.
  int cases = 0;
  for (int i = 0; valid(i); i++) {
    int other = models[i].direct ? find(L"Focal Stellia · SBAF")
                                 : find(L"Sony WH-1000XM5");
    for (int j : {int(Harman), int(Neutral), int(Warm), int(Bass), int(Bright),
                  other}) {
      if (!compatible(i, j))
        continue;
      auto plan = fit(i, j, 100);
      for (double x : plan.correction)
        check(std::isfinite(x) && x <= 6.01 && x >= -10.01,
              "bounded correction");
      cases++;
    }
  }
  std::cout << cases << " bounded fits" << std::endl;
  Settings s;
  auto &t = s.tuning;
  t.source = find(L"Sony WH-1000XM5");
  t.goal = find(L"Sennheiser HD 600");
  t.selected = true;
  t.amount = 100;
  t.refresh();
  check(t.enabled() && t.plan.count &&
            !compatible(t.source, find(L"Sennheiser HD 600 · SBAF")),
        "rig separation");
  // Verify actual filtered signal vs reference at each design frequency.
  double deviation = 0;
  for (int k = 0; k < 55; k++) {
    auto measure = [&](bool dry) {
      auto fx = s;
      fx.tuning.compare = dry;
      Processor proc(48000, fx);
      std::vector<float> x(48000);
      double w = 2 * std::numbers::pi * hz(k) / 48000;
      for (int n = 0; n < 24000; n++) {
        x[2 * n] = .05 * cos(w * n);
        x[2 * n + 1] = .05 * sin(w * n);
      }
      proc.process(x.data(), 24000);
      return hypot(x[47998], x[47999]);
    };
    deviation = std::max(deviation,
                         std::abs(20 * log10(measure(false) / measure(true)) -
                                  t.plan.correction[k]));
  }
  std::cout << "Response error " << deviation << " dB" << std::endl;
  check(deviation < .02, "render");
  for (int rate : {8000, 44100, 48000, 96000, 192000}) {
    Live live;
    s.depth = s.clarity = s.space = s.balance = s.eq = s.graphic = true;
    s.gain = 24;
    s.bands.fill(12);
    s.depthAmount = 10;
    t.compare = false;
    live.start(rate, s);
    check(live.mask() == 103, "exclusive manual bypass");
    std::vector<float> v(rate * 2);
    for (int i = 0; i < rate * 2; i++)
      v[i] = float(3 * sin((i / 2) * .01) * (i % 2 ? -.7 : 1));
    live.process(v.data(), rate);
    for (float x : v)
      check(std::isfinite(x) && std::abs(x) <= 1, "combined peak");
    t.compare = true;
    check(live.change(s), "queue");
    live.process(v.data(), rate / 25);
    check(live.mask() == 167, "reference");
    // Crossfade back, keeping linked protection active on both sides.
    t.compare = false;
    check(live.change(s), "enable");
    std::fill(v.begin(), v.end(), 4.f);
    live.process(v.data(), rate / 50);
    for (int i = 0; i < 2 * (rate / 50); i++)
      check(std::abs(v[i]) <= 1, "fade overload");
    check(live.mask() == 103, "fade length");
    live.start(rate, {});
    auto original = v;
    live.process(v.data(), rate);
    check(v == original, "pure bypass");
  }
}
