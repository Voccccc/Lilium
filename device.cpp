#include "audio.hpp"
#include <cstdio>
int wmain() {
  Player p;
  p.volume = 0;
  p.play(L"test.wav", L"", false, 0, 0, 0, {L"test.wav"});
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
  return !p.error.empty() || p.advance != 1 || p.position != 1000;
}
