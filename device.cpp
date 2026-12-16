#include "audio.hpp"
#include <cstdio>
int wmain() {
  Player p;
  p.volume = 0;
  p.play(L"test.wav", L"", false, 0, 0, 0, {L"test.wav"});
  for (int i = 0; i < 500 && !p.finished; i++)
    Sleep(10);
  p.cancel();
  wprintf(L"%ls %ls position %d advance %d starvation %d\n", p.signal.c_str(),
          p.error.c_str(), p.position.load(), p.advance.load(), p.drops.load());
  return !p.error.empty() || p.advance != 1 || p.position != 1000;
}
