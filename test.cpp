#include "audio.hpp"
#include <cstdio>
int wmain(int argc, wchar_t **argv) {
  try {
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
    return 0;
  } catch (...) {
    return 2;
  }
}
