// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <fstream>
using Bytes = vector<BYTE>;
inline Bytes fixture(unsigned rate, unsigned bits, W path, unsigned length = 0,
                     uint32_t seed = 0x1ac0f70d) {
  // Deterministic decorrelated noise, at most one quantization step from
  // digital zero.
  unsigned frames = length ? length : rate * 5 / 2 + 137,
           block = 2 * (bits / 8), bytes = frames * block;
  Bytes raw(bytes);
  uint32_t x = seed;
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
