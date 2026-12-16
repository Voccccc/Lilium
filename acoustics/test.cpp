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

int main() {
  std::array<float, 512> block{};
  Settings all{true, true, true, true, true, true};
  all.gain = 24;
  all.q = 20;
  all.replayDb = 12;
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
  return 0;
}
