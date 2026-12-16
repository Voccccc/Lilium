// SPDX-License-Identifier: GPL-3.0-only
#include "dsp.hpp"
#include "live.hpp"
#include <array>
#include <cstdio>
#include <cstdlib>

using acoustics::Processor;
using acoustics::Settings;

static void check(bool ok, const char *message) {
  if (!ok) {
    std::fprintf(stderr, "%s\n", message);
    std::exit(EXIT_FAILURE);
  }
}

static float tone(int frame, int hz) {
  return float(.1 * std::sin(2 * std::numbers::pi * hz * frame / 96000));
}

static double response(Settings s, int hz, bool full = false) {
  Processor p(96000, s);
  double input = 0, output = 0, difference = 0;
  for (int i = 0; i < 96000; ++i) {
    float x = tone(i, hz) + (full ? tone(i, 19000) : 0.f);
    float pair[]{x, x * .5f};
    p.process(pair, 1);
    if (s.balance)
      check(pair[1] == .5f * pair[0], "stereo balance");
    if (i >= 72000) {
      input += x * x;
      output += pair[0] * pair[0];
      difference += (pair[0] - x) * (pair[0] - x);
    }
  }
  return std::sqrt((s.restore ? difference : output) / input);
}

static void checkToneControls() {
  Settings bass{.depth = true};
  std::printf("Depth at 75 Hz (dB), steps 0 through 10:");
  for (int step = 0; step <= 10; ++step) {
    bass.depthAmount = float(step);
    const double gain = 20 * std::log10(response(bass, 75));
    std::printf(" %.3f", gain);
    check(std::abs(gain - .9 * step) < .01, "depth response");
  }
  std::puts("");
  check(response(bass, 1000) < 1.03, "depth midrange leakage");

  Settings graphic{.graphic = true};
  constexpr int hz[]{31, 62, 125, 250, 500, 1000, 2000, 4000, 8000, 16000};
  for (int i = 0; i < 10; ++i) {
    graphic.bands[i] = 15;
    const double boost = 20 * std::log10(response(graphic, hz[i]));
    graphic.bands[i] = -15;
    const double cut = 20 * std::log10(response(graphic, hz[i]));
    std::printf("Graphic %d Hz (dB): %.3f %.3f\n", hz[i], cut, boost);
    check(std::abs(boost - 12) < .01 && std::abs(cut + 12) < .01,
          "graphic response and clamp");
    graphic.bands[i] = 0;
  }
  graphic.eq = true;
  graphic.gain = -6;
  graphic.bands[5] = 6;
  check(std::abs(response(graphic, 1000) - 1) < .001, "combined EQ");

  for (int rate : {8000, 16000, 32000, 44100, 48000, 96000, 192000}) {
    Settings neutral{.depth = true, .depthAmount = 0, .graphic = true};
    for (int i = 0; i < 10; ++i)
      if (2 * hz[i] >= rate)
        neutral.bands[i] = 12;
    float untouched[]{1.f, -.75f};
    Processor(rate, neutral).process(untouched, 1);
    check(untouched[0] == 1 && untouched[1] == -.75f, "neutral and Nyquist");

    Processor p(rate, bass);
    double peak = 0, energy = 0, sine = 0, cosine = 0;
    for (int i = 0; i < rate; ++i) {
      const double phase = 2 * std::numbers::pi * 75 * i / rate;
      const float x = float(std::sin(phase));
      float pair[]{-.5f * x, x};
      p.process(pair, 1);
      check(pair[0] == -.5f * pair[1], "linked gain");
      const double y = pair[1];
      check(std::abs(y) <= .986, "depth headroom");
      peak = std::max(peak, std::abs(y));
      if (i >= rate / 2) {
        energy += y * y;
        sine += y * std::sin(phase);
        cosine += y * std::cos(phase);
      }
    }
    // Project the last 37.5 cycles onto the fundamental.
    const double residual = std::sqrt(std::max(
        0., 1 - 4 * (sine * sine + cosine * cosine) / (rate * energy)));
    std::printf("%d Hz rate: peak %.6f, settled residual %.3g RMS ratio\n",
                rate, peak, residual);
    check(energy > rate * .2 && residual < .0001, "steady bass distortion");
  }
}

int main() {
  checkToneControls();
  std::array<float, 512> block{};
  Settings all{true, true, true, true, true, true};
  all.gain = 24;
  all.q = 20;
  all.replayDb = 12;
  all.graphic = true;
  all.bands.fill(12);
  Processor stress(96000, all);
  stress.process(block.data(), 256);
  for (float x : block)
    check(x == 0, "silence");
  for (int i = 0; i < 512; ++i)
    block[i] = tone(i, 1000);
  const auto original = block;
  Processor(96000, {}).process(block.data(), 256);
  check(block == original, "bypass");
  for (int k = 0; k < 500; ++k) {
    for (int i = 0; i < 256; ++i) {
      block[2 * i] = 10 * tone(k * 256 + i, 1000);
      block[2 * i + 1] = 10 * tone(k * 256 + i, 75);
    }
    stress.process(block.data(), 256);
    for (float x : block)
      check(std::isfinite(x) && std::abs(x) <= 1, "overload");
  }
  check(std::abs(response({.replay = true, .replayDb = 6}, 1000) - 1.99526) <
            .001,
        "track gain");
  check(std::abs(response({.eq = true, .gain = -6}, 1000) - .501187) < .001,
        "EQ gain");
  check(response({.depth = true}, 75) > 1.5, "bass boost");
  check(response({.clarity = true}, 3600) > 1.2, "presence");
  check(response({.balance = true}, 1000) > 1.1, "leveling");
  check(response({.restore = true}, 6300) > .005, "treble generation");
  check(response({.restore = true}, 6300, true) == 0, "full-band preservation");
  acoustics::Live live;
  live.start(48000, {});
  check(live.change({.depth = true}), "enqueue");
  std::array<float, 2048> toneBlock{};
  toneBlock.fill(.15f);
  live.process(toneBlock.data(), 1024);
  check(live.mask() == 2, "transition");
  for (int i = 2; i < 2048; ++i)
    check(std::abs(toneBlock[i] - toneBlock[i - 2]) < .005f,
          "discontinuous change");
  check(live.change({}), "disable");
  live.process(toneBlock.data(), 1024);
  check(live.mask() == 0, "restored bypass");
  check(live.change({.graphic = true}), "graphic enqueue");
  live.process(toneBlock.data(), 1024);
  check(live.mask() == 16, "graphic transition");
  return 0;
}
