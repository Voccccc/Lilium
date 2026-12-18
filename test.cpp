// SPDX-License-Identifier: GPL-3.0-only
#include "audio.hpp"
#include <cstdio>
int wmain(int argc, wchar_t **argv) {
  try {
    acoustics::Settings tuned;
    tuned.tuning.source = acoustics::contour::find(L"Sony WH-1000XM5");
    tuned.tuning.selected = true;
    tuned.tuning.refresh();
    acoustics::Live live;
    live.start(44100, tuned);
    if (live.mask() != 64)
      return 22;
    for (int bits : {16, 24, 32})
      for (int channels : {1, 2}) {
        int block = channels * bits / 8;
        auto fmt = endpoint::format(44100, channels, bits, true, true);
        if (fmt.Format.nBlockAlign != block ||
            fmt.Samples.wValidBitsPerSample != bits ||
            fmt.Format.nAvgBytesPerSec != 44100 * block)
          return 20;
        vector<BYTE> ring(31 * block), out(32 * block);
        for (int i = 0; i < ring.size(); ++i)
          ring[i] = BYTE(i * 17);
        for (int at = 0; at < 31; at++) {
          endpoint::packet(out.data(), ring.data(), 31, at, 31, 32, block, true,
                           0, &live);
          for (int j = 0; j < 32 * block; j++)
            if (out[j] !=
                (j >= 31 * block ? 0 : ring[(j + at * block) % ring.size()]))
              return 21;
        }
      }
    vector<int16_t> samples(88200);
    for (int i = 0; i < 88200; i++)
      samples[i] = i * 37;
    FILE *f = fopen("test.wav", "wb");
    unsigned h[] = {0x46464952, 176436, 0x45564157, 0x20746d66, 16,    131073,
                    44100,      176400, 1048580,    0x61746164, 176400};
    fwrite(h, 1, 44, f);
    fwrite(samples.data(), 2, samples.size(), f);
    fclose(f);
    Media m;
    m.open(L"test.wav");
    atomic_bool stop = false;
    int off = 0;
    m.decode(true, 0, stop, [&](BYTE *b, int n) {
      if (memcmp(b, samples.data() + off, n * 4))
        throw 1;
      off += n * 2;
    });
    if (off != 88200)
      return 3;
    for (int i = 1; i < argc; i++) {
      Media file;
      file.open(argv[i]);
      auto ext = fs::path(argv[i]).extension();
      if (ext == L".opus" || ext == L".ogg" || ext == L".mp3" ||
          ext == L".aac") {
        int count = 0;
        file.decode(false, 0, stop, [&](BYTE *b, int n) {
          for (int j = 0; j < n * 2; j++)
            if (!isfinite(((float *)b)[j]))
              throw 1;
          count += n;
        });
        if (abs(count - file.rate) > 4096)
          return 8;
        continue;
      }
      off = 44100;
      file.decode(true, 500, stop, [&](BYTE *b, int n) {
        if (off + 2 * n > 88200 || memcmp(b, samples.data() + off, n * 4))
          throw 1;
        off += n * 2;
      });
      if (off != 88200)
        return 4;
    }
    if (argc > 1)
      return 0;
    Media seek;
    seek.open(L"test.wav");
    off = 44100;
    seek.decode(true, 500, stop, [&](BYTE *b, int n) {
      if (off + 2 * n > 88200 || memcmp(b, samples.data() + off, n * 4))
        throw 1;
      off += n * 2;
    });
    if (off != 88200)
      return 5;
    Media resample;
    resample.open(L"test.wav");
    int frames = 0;
    resample.decode(false, 0, stop, [&](BYTE *, int n) { frames += n; }, 88200);
    if (frames != 88200)
      return 6;
    vector<BYTE> pcm(88200 * 3);
    for (size_t j = 0; j < pcm.size(); ++j)
      pcm[j] = BYTE(j * 43 + 7);
    h[1] = 36 + pcm.size();
    h[7] = 44100 * 6;
    h[8] = 24 * 65536 + 6;
    h[10] = pcm.size();
    f = fopen("packed.wav", "wb");
    fwrite(h, 1, 44, f);
    fwrite(pcm.data(), 1, pcm.size(), f);
    fclose(f);
    Media packed;
    packed.open(L"packed.wav");
    off = 0;
    packed.decode(true, 0, stop, [&](BYTE *data, int n) {
      if (off + 6 * n > pcm.size() || memcmp(data, pcm.data() + off, n * 6))
        throw 1;
      off += n * 6;
    });
    if (off != pcm.size())
      return 7;
    return 0;
  } catch (...) {
    return 2;
  }
}
