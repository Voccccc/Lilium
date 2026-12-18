// SPDX-License-Identifier: GPL-3.0-only
#include "live.hpp"
#include <cstdio>
#include <cstdlib>
#include <vector>

using Audio = std::vector<float>;
void expect(bool ok, const char *msg) {
  if (!ok) {
    std::fprintf(stderr, "%s\n", msg);
    std::exit(1);
  }
}
double tone(int i, double hz, int rate) {
  return std::sin(2 * std::numbers::pi * i * hz / rate);
}
Audio source(int rate, double hz, double ratio) {
  Audio v(2 * rate);
  for (int i = 0; i < rate; i++) {
    double m = .25 * tone(i, hz, rate);
    double s = ratio * .25 * tone(i, hz * 1.07, rate);
    v[2 * i] = float(m + s);
    v[2 * i + 1] = float(m - s);
  }
  return v;
}
Audio apply(Audio v, int hz, int block) {
  acoustics::Live live;
  live.start(hz, {.space = true});
  expect(live.mask() == 32, "path");
  for (int i = 0; i < hz; i += block)
    live.process(v.data() + i * 2, std::min(block, hz - i));
  return v;
}
double change(const Audio &a, const Audio &b) {
  double before = 0, after = 0;
  for (size_t i = a.size() / 2; i < a.size(); i += 2) {
    double s = a[i] - a[i + 1], t = b[i] - b[i + 1];
    before += s * s;
    after += t * t;
    expect(std::abs((a[i] + a[i + 1]) - (b[i] + b[i + 1])) < 1e-6, "mid");
  }
  return 10 * std::log10(after / before);
}
int main() {
  for (int hz : {8000, 44100, 48000, 96000, 192000}) {
    auto v = source(hz, 780, .35);
    auto w = apply(v, hz, 127);
    expect(w == apply(v, hz, 1), "block invariance");
    auto mirrored = v;
    for (int i = 0; i < hz; i++)
      std::swap(mirrored[2 * i], mirrored[2 * i + 1]);
    mirrored = apply(mirrored, hz, 61);
    for (int i = 0; i < hz; i++)
      expect(mirrored[2 * i] == w[2 * i + 1] && mirrored[2 * i + 1] == w[2 * i],
             "channel bias");
    double delta = change(v, w);
    auto bass = source(hz, 55, .35), wide = source(hz, 780, .98);
    auto db = change(bass, apply(bass, hz, 13));
    printf("%d Hz: side delta %.4f dB, bass %.4f dB\n", hz, delta, db);
    expect(delta > 3.5 && delta < 5.5, "band response");
    expect(std::abs(db) < .04, "bass");
    expect(wide == apply(wide, hz, 123), "already wide");
    for (float pan : {1.f, .5f, 0.f, -1.f}) {
      Audio p = v;
      for (int i = 0; i < hz; i++)
        p[2 * i + 1] = p[2 * i] * pan;
      expect(p == apply(p, hz, 89), "coherent image moved");
    }
    Audio imp(2 * hz);
    imp[hz] = 1;
    imp[hz + 1] = -.375f;
    expect(imp == apply(imp, hz, 29), "impulse or silence");
    for (size_t i = 0; i < v.size(); i++) {
      v[i] = std::clamp(v[i] * 3.4f, -1.f, 1.f);
    }
    auto loud = apply(v, hz, 111);
    for (float sample : loud)
      expect(std::isfinite(sample) && std::abs(sample) <= 1, "headroom");
    for (size_t i = 0; i < v.size(); i += 2)
      expect(std::abs(v[i] + v[i + 1] - loud[i] - loud[i + 1]) < 3e-7,
             "overload fold-down");
  }
  auto x = source(48000, 780, .35), dry = x;
  auto attack = source(48000, 3000, .32);
  expect(change(attack, apply(attack, 48000, 111)) > 4, "upper band");
  auto hits = dry;
  for (int i = 1000; i < 48000; i += 2400)
    hits[2 * i] = hits[2 * i + 1] = .92f;
  expect(change(hits, apply(hits, 48000, 113)) > 3, "peaks suppress detail");
  attack[72000] = 1;
  attack[72001] = -.75f;
  std::fill(attack.begin() + 72002, attack.end(), 0);
  auto rendered = apply(attack, 48000, 103);
  expect(std::equal(attack.begin() + 72000, attack.end(),
                    rendered.begin() + 72000),
         "attack or silent tail changed");
  auto render = [&](int end) {
    Audio result = dry;
    acoustics::Live live;
    live.start(48000, {});
    for (int i = 0; i < 48000; i += 120) {
      if (i == end) {
        live.process(result.data() + 2 * i, 1);
        return result;
      }
      if (i == 6000 || i == 30120)
        expect(live.change({.space = true}), "enable");
      if (i == 30000 || i == 36000)
        expect(live.change({}), "disable");
      live.process(result.data() + 2 * i, 120);
    }
    expect(live.mask() == 0, "still active");
    return result;
  };
  x = render(48000);
  expect(x != dry, "no effect");
  // Compare the same frame with and without each toggle to remove the music's
  // slope.
  for (int i : {6000, 30000, 30120, 36000}) {
    auto reference = render(i);
    for (int c : {0, 1})
      expect(std::abs(x[2 * i + c] - reference[2 * i + c]) < .0001f,
             "toggle discontinuity");
  }
  expect(std::equal(x.begin() + 76000, x.end(), dry.begin() + 76000),
         "dry recovery");

  // A Space-only change must not restart an already warm EQ.
  acoustics::Live control, switched;
  acoustics::Settings s{.depth = true, .graphic = true};
  s.bands[0] = 6;
  control.start(48000, s);
  switched.start(48000, s);
  Audio original = source(48000, 50, 0), toggled = original;
  control.process(original.data(), 48000);
  switched.process(toggled.data(), 24000);
  s.space = true;
  expect(switched.change(s), "toggle alongside EQ");
  switched.process(toggled.data() + 48000, 24000);
  expect(toggled == original, "existing EQ reset");
}
