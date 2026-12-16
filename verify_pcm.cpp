// SPDX-License-Identifier: GPL-3.0-only
#define LILIUM_PACKET_TEST
#include "audio.hpp"
#include <fstream>
#include <iostream>
using Bytes = vector<BYTE>;
namespace {
Bytes readPcm(Media &m) {
  Bytes pcm;
  atomic_bool stop = false;
  m.decode(true, 0, stop, [&](BYTE *b, int n) {
    pcm.insert(pcm.end(), b, b + size_t(n) * m.ch * (m.bits / 8));
  });
  return pcm;
}
// Digital capture must preserve rate, channel order and integer packing.
// Match a complete source with arbitrary frame-aligned latency, never a prefix
// alone.
bool compare(const Bytes &reference, const Bytes &capture, int stride) {
  if (reference.size() < size_t(128 * stride) ||
      capture.size() < reference.size() ||
      none_of(reference.begin(), reference.end(),
              [](BYTE x) { return x != 0; }))
    return false;
  size_t anchor = 0;
  while (anchor + stride < reference.size() &&
         all_of(
             reference.begin() + anchor, reference.begin() + anchor + stride,
             [](BYTE x) { return !x; }))
    anchor += stride;
  auto size = min<size_t>(128 * stride, reference.size() - anchor);
  for (size_t delay = 0; delay <= capture.size() - reference.size();
       delay += stride) {
    if (memcmp(reference.data() + anchor, capture.data() + anchor + delay,
               size))
      continue;
    if (!memcmp(reference.data(), capture.data() + delay, reference.size())) {
      printf("Exact match: %zu frames, %zu frames of leading delay\n",
             reference.size() / stride, delay / stride);
      return true;
    }
  }
  return false;
}
Bytes fixture(unsigned rate, unsigned bits, W path) {
  // Deterministic decorrelated noise, at most one quantization step from
  // digital zero.
  unsigned frames = rate * 5 / 2 + 137, block = 2 * (bits / 8),
           bytes = frames * block;
  Bytes raw(bytes);
  uint32_t x = 0x1ac0f70d;
  for (size_t i = 0; i < bytes; i += bits / 8) {
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    int32_t sample = int32_t(x % 3) - 1;
    memcpy(raw.data() + i, &sample, bits / 8);
  }
  uint32_t header[] = {
      0x46464952, 36 + bytes,   0x45564157,           0x20746d66, 16,   131073,
      rate,       rate * block, (bits << 16) | block, 0x61746164, bytes};
  ofstream out(fs::path(path), ios::binary);
  out.write((char *)header, 44);
  out.write((char *)raw.data(), bytes);
  out.close();
  if (!out)
    throw 1;
  return raw;
}
} // namespace
int wmain(int argc, wchar_t **argv) {
  try {
    if (argc == 3) {
      Media ref, cap;
      ref.open(argv[1]);
      cap.open(argv[2]);
      if (ref.rate != cap.rate || ref.ch != cap.ch || ref.bits != cap.bits) {
        puts("Format mismatch");
        return 2;
      }
      auto a = readPcm(ref), b = readPcm(cap);
      if (compare(a, b, ref.ch * ref.bits / 8))
        return 0;
      puts("No exact match");
      return 3;
    }
    bool hardware = argc == 2 && W(argv[1]) == L"--exclusive-check";
    if (argc > 1 && !hardware)
      return 1;
    int passed = 0;
    for (unsigned bits : {16, 24, 32})
      for (unsigned hz : {44100, 48000}) {
        W path = L"probe-" + to_wstring(hz) + L"-" + to_wstring(bits) + L".wav";
        auto raw = fixture(hz, bits, path);
        int stride = bits / 4;
        Media m;
        m.open(path);
        auto decoded = readPcm(m);
        if (decoded != raw)
          return 4;
        Bytes shifted(197 * stride);
        shifted.insert(shifted.end(), raw.begin(), raw.end());
        if (!compare(raw, shifted, stride))
          return 5;
        shifted.back() ^= 1;
        if (compare(raw, shifted, stride))
          return 6;
        if (!hardware)
          continue;
        Player p;
        p.volume = 0;
        p.visualize = true;
        // An unaligned boundary exposes any padding inserted between files.
        raw.insert(raw.end(), decoded.begin(), decoded.end());
        p.observed.resize(raw.size() + hz * stride, 0xcd);
        acoustics::Settings fx{true, true, true, true, true, true};
        fx.graphic = true;
        fx.bands.fill(12);
        fx.depthAmount = 10;
        fx.gain = 12;
        fx.replayDb = -12;
        p.play(path, L"", true, 0, 0, 0, {path}, fx);
        for (int i = 0; i < 700 && !p.finished; ++i)
          Sleep(10);
        p.cancel();
        printf("%u Hz %u-bit ", hz, bits);
        if (!p.ready) {
          printf("unsupported or unavailable: %s\n", utf(p.error).c_str());
          continue;
        }
        if (p.advance != 1 || !p.finished || !p.error.empty() || p.drops ||
            p.recorded < raw.size() || p.recorded > p.observed.size() ||
            !equal(raw.begin(), raw.end(), p.observed.begin()) ||
            !all_of(p.observed.begin() + raw.size(),
                    p.observed.begin() + p.recorded,
                    [](BYTE x) { return x == 0; })) {
          puts("FAILED packet comparison");
          return 7;
        }
        printf("%zu frames exact across two tracks, %zu frames of trailing "
               "digital zero\n",
               raw.size() / stride, (p.recorded - raw.size()) / stride);
        passed++;
      }
    return hardware && !passed ? 8 : 0;
  } catch (...) {
    puts("Unable to verify integer PCM");
    return 9;
  }
}
