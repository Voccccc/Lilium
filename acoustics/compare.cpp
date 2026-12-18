// SPDX-License-Identifier: GPL-3.0-only
// Offline evaluation only. 44.1 kHz, interleaved stereo float32.
#include "space.hpp"
#include <cstdio>
#include <fstream>
#include <vector>
using Audio = std::vector<float>;
double db(double power) { return 10 * std::log10(std::max(1e-24, power)); }
struct Stats {
  double power = 0, mid = 0, side = 0, bass = 0, peak = 0, midError = 0,
         over = 0;
  Stats(const Audio &x, const Audio &original) {
    double lpf = 0;
    for (size_t i = 0; i < x.size(); i += 2) {
      double l = x[i], r = x[i + 1], m = (l + r) * .5, s = (l - r) * .5;
      mid += m * m;
      side += s * s;
      lpf += .017 * (s - lpf);
      bass += lpf * lpf;
      peak = std::max({peak, std::abs(l), std::abs(r)});
      over += std::abs(l) > 1 || std::abs(r) > 1;
      midError = std::max(
          midError, std::abs(m - .5 * (double(original[i]) + original[i + 1])));
    }
    power = mid + side;
  }
};
int main(int argc, char **argv) {
  if (argc < 2)
    return 1;
  puts("clip,mode,side_pct,rms_db,side_db,bass_side_db,peak,over,mono_error");
  for (int a = 1; a < argc; a++) {
    std::string name(argv[a]);
    std::ifstream f(name, std::ios::binary | std::ios::ate);
    if (!f || f.tellg() <= 0 || f.tellg() % 8)
      return 2;
    Audio dry(size_t(f.tellg()) / 4);
    f.seekg(0);
    if (!f.read(reinterpret_cast<char *>(dry.data()), dry.size() * 4))
      return 3;
    Stats base(dry, dry);
    for (int mode = 0; mode < 3; mode++) {
      auto wet = dry;
      if (mode == 2) {
        acoustics::Space space;
        space.start(44100);
        space.process(wet.data(), int(wet.size() / 2), true);
      } else {
        // Competing hypotheses: broadband side boost and low-band crossfeed.
        double low = 0;
        for (size_t i = 0; i < wet.size(); i += 2) {
          double s = .5 * (wet[i] - wet[i + 1]);
          low += .095 * (s - low);
          double delta = mode == 0 ? .2 * s : -.2 * low;
          wet[i] += float(delta);
          wet[i + 1] -= float(delta);
        }
      }
      Stats st(wet, dry);
      auto change = [](double x, double y) { return db(x) - db(y); };
      printf("%s,%s,%.2f,%.4f,%.4f,%.4f,%.6f,%.0f,%.2g\n", name.c_str(),
             mode == 0   ? "fixed"
             : mode == 1 ? "cross"
                         : "space",
             100 * base.side / base.power, change(st.power, base.power),
             change(st.side, base.side), change(st.bass, base.bass), st.peak,
             st.over, st.midError);
      if (mode == 2) {
        std::ofstream o(name + ".space", std::ios::binary);
        if (!o.write(reinterpret_cast<char *>(wet.data()), wet.size() * 4))
          return 4;
      }
    }
  }
}
