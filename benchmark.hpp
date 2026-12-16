#pragma once
#include <psapi.h>
inline size_t memoryKB() {
  PROCESS_MEMORY_COUNTERS m{sizeof(m)};
  GetProcessMemoryInfo(GetCurrentProcess(), &m, sizeof(m));
  return m.WorkingSetSize / 1024;
}
inline double cpuTime() {
  FILETIME a, b, c, d;
  GetProcessTimes(GetCurrentProcess(), &a, &b, &c, &d);
  auto secs = [](FILETIME t) {
    return (double(t.dwHighDateTime) * 4294967296. + t.dwLowDateTime) * 1e-7;
  };
  return secs(c) + secs(d);
}
inline int benchmark(ULONGLONG start) {
  ofstream log("measurements.txt");
  auto frame = [](bool save) {
    Bitmap bmp(1040, 700);
    {
      Graphics g(&bmp);
      paint(g, 1040, 700);
    }
    if (save) {
      CLSID png;
      CLSIDFromString(L"{557CF406-1A04-11D3-9A73-0000F81EF32E}", &png);
      bmp.Save(L"library.png", &png, nullptr);
    }
  };
  try {
    prefs.open(L":memory:");
    catalog.start(win, L":memory:");
    restore();
    reload();
    frame(false);
    log << "Init through first frame (ms after wWinMain) "
        << GetTickCount64() - start << "\nIdle working set KiB " << memoryKB()
        << endl;
    for (auto file : {L"test.wav", L"test.aiff", L"test.flac", L"test.m4a"})
      catalog.index(fs::absolute(file));
    reload();
    if (library.size() != 4)
      return 2;
    queueList = library;
    current = 0;
    player.volume = 0;
    persist();
    queueList.clear();
    restore();
    if (queueList.size() != 4 || current != 0 || player.volume != 0)
      return 3;
    vector<W> next(5, now().path);
    active = true;
    auto begin = GetTickCount64();
    double cpu = cpuTime();
    player.play(now().path, L"", false, 0, 0, 0, next);
    size_t peak = 0;
    Bitmap display(1040, 700);
    {
      Graphics g(&display);
      paint(g, 1040, 700);
    }
    int last = 0;
    while (!player.finished && GetTickCount64() - begin < 10000) {
      {
        Graphics g(&display);
        if (last != player.advance) {
          last = player.advance;
          paint(g, 1040, 700);
        } else
          progress(g, 1040, 700);
      }
      peak = max(peak, memoryKB());
      Sleep(200);
    }
    player.cancel();
    double seconds = (GetTickCount64() - begin) * .001;
    int cores = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    log << "Elapsed seconds " << seconds << "\nSampled playback peak KiB "
        << peak << "\nCPU % of " << cores << " logical CPUs "
        << (cpuTime() - cpu) * 100 / seconds / cores
        << "\nStarvation observations " << player.drops.load()
        << "\nTransitions " << player.advance.load() << "\n"
        << utf(player.error) << endl;
    frame(true);
    if (player.advance != 5 || !player.error.empty())
      return 4;
    for (int i = 0; i < 100000; i++) {
      auto id = to_wstring(i);
      library.push_back({id, L"Title " + id, L"Artist " + to_wstring(i % 300),
                         L"Album " + to_wstring(i % 15000), 240000});
    }
    auto timer = chrono::steady_clock::now();
    filterRows();
    log << "Sort 100k ms "
        << chrono::duration<double, milli>(chrono::steady_clock::now() - timer)
               .count()
        << endl;
    query = L"artist 24";
    timer = chrono::steady_clock::now();
    filterRows();
    log << "Filter and sort ms "
        << chrono::duration<double, milli>(chrono::steady_clock::now() - timer)
               .count()
        << " hits " << rows.size() << endl;
    return rows.size() ? 0 : 5;
  } catch (...) {
    return 6;
  }
}
