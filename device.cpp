// SPDX-License-Identifier: GPL-3.0-only
#include "audio.hpp"
#include <cstdio>
int wmain(int argc, wchar_t **argv) {
  if (argc == 2 && W(argv[1]) == L"--exclusive-silence") {
    // Write only digital zero to a dedicated fixture. Never play user files.
    for (unsigned rate : {48000u, 44100u}) {
      vector<int16_t> zero(rate, 0);
      FILE *f = fopen("zero.wav", "wb");
      if (!f)
        return 1;
      unsigned bytes = rate * 2;
      unsigned header[] = {0x46464952, 36 + bytes, 0x45564157, 0x20746d66,
                           16,         131073,     rate,       rate * 4,
                           1048580,    0x61746164, bytes};
      if (fwrite(header, 1, 44, f) != 44 ||
          fwrite(zero.data(), 1, bytes, f) != bytes || fclose(f))
        return 1;
      Player pure;
      pure.play(L"zero.wav", L"", true, 0);
      for (int i = 0; i < 300 && !pure.finished; i++)
        Sleep(10);
      pure.cancel();
      wprintf(L"%u Hz %ls %ls position %d starvation %d\n", rate,
              pure.signal.c_str(), pure.error.c_str(), pure.position.load(),
              pure.drops.load());
      if (pure.ready && pure.position != 500)
        return 2;
    }
    return 0;
  }
  W output;
  if (argc == 3 && W(argv[1]) == L"--device" && argv[2][0])
    output = argv[2];
  else if (argc != 1)
    return 1;
  Player p;
  p.volume = 0;
  p.play(L"test.wav", output, false, 0, 0, 0, {L"test.wav"});
  for (int i = 0; i < 200 && !p.position && !p.finished; i++)
    Sleep(10);
  p.pause(true);
  Sleep(100);
  int at = p.position;
  Sleep(120);
  if (p.position != at)
    return 4;
  p.pause(false);
  for (int i = 0; i < 500 && !p.finished; i++)
    Sleep(10);
  p.cancel();
  wprintf(L"%ls %ls position %d advance %d starvation %d\n", p.signal.c_str(),
          p.error.c_str(), p.position.load(), p.advance.load(), p.drops.load());
  if (!p.error.empty() || p.advance != 1 || p.position != 1000)
    return 5;
  p.play(L"test.wav", output, false, 0, 0, 1000, {}, {}, {250, 500, 750});
  for (int i = 0; i < 300 && !p.finished; i++)
    Sleep(10);
  p.cancel();
  if (!p.error.empty() || p.advance != 3 || p.position != 250 ||
      p.tail != 44100)
    return 6;
  p.play(L"test.wav", output, false, 0, 0, 1000, {}, {}, {400, 600, 800});
  for (int i = 0; i < 200 && !p.done && !p.finished; ++i)
    Sleep(2);
  p.omit({0, 2});
  for (int i = 0; i < 300 && !p.finished; ++i)
    Sleep(10);
  p.cancel();
  if (!p.error.empty() || p.advance != 1 || p.tail != 26460 ||
      p.position != 200 || p.drops)
    return 8;
  p.play(L"test.wav", output, false, 0, 0, 0,
         {L"test.aiff", L"test.flac", L"test.m4a"});
  for (int i = 0; i < 600 && !p.finished; i++)
    Sleep(10);
  p.cancel();
  wprintf(L"Mixed codec frames %llu, transitions %d\n",
          (unsigned long long)p.tail.load(), p.advance.load());
  return !p.error.empty() || p.advance != 3 || p.tail != 176400;
}
