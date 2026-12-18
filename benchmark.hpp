// SPDX-License-Identifier: GPL-3.0-only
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
// Exercise SQLite's own SQLITE_FULL and automatic rollback on a private
// temporary database. The page cap applies only to this connection.
inline int checkSessionFull() {
  try {
    prefs.open(L"");
    restore();
    current = -1;
    queueList.push_back({L"original.flac", L"Original", L"", L""});
    player.volume = 23;
    persist();
    prefs.sql("PRAGMA max_page_count=1");
    restartFirst = false;
    player.volume = 49;
    for (int i = 0; i < 1024; ++i)
      queueList.push_back({to_wstring(i), L"New", L"", L""});
    try {
      persist();
      return 1;
    } catch (const SessionFull &) {
    }
    if (!sqlite3_get_autocommit(prefs.db))
      return 2;
    auto value = [](const char *query) {
      W result;
      prefs.sql(query, {}, [&](auto r) { result = r[0]; });
      return result;
    };
    if (value("PRAGMA integrity_check") != L"ok" ||
        value("SELECT count(*) FROM queue") != L"1" ||
        value("SELECT path FROM queue") != L"original.flac" ||
        value("SELECT v FROM options WHERE k='volume'") != L"23")
      return 3;
    prefs.sql("PRAGMA max_page_count=4096");
    persist();
    queueList.clear();
    options.clear();
    player.volume = 0;
    restartFirst = true;
    restore();
    if (restartFirst || queueList.size() != 1025 || queueList.path(1024) != L"1023" ||
        player.volume != 49 || value("PRAGMA integrity_check") != L"ok")
      return 4;
    return 0;
  } catch (...) {
    return 5;
  }
}
inline int benchmark(ULONGLONG start, bool soak = false, W output = {},
                     bool spaceLibrary = false, bool endurance = false,
                     bool scroll = false,bool signatureTest=false) {
  ofstream log(signatureTest?"signature-benchmark.txt":scroll ? "scroll-benchmark.txt"
               : player.visualize ? "vector-benchmark.txt"
               : soak           ? "soak.txt"
                                : "measurements.txt");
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
    catalog.start(win, soak ? L"bench-" + to_wstring(GetTickCount64()) + L".db"
                            : W(L":memory:"));
    restore();
    device = output;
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
    auto removalStart = secondsNow();
    picking.all(true);
    removeSelection();
    confirmLibraryRemoval();
    reload();
    if (library.size() != 0 || queueList.size() != 4)
      return 14;
    undoSelection();
    if (library.size() != 4 || queueList.size() != 4)
      return 15;
    for (size_t i = 0; i < library.size(); ++i)
      if (!fs::exists(library.path(i)))
        return 16;
    log << "Library removal, reload and undo ms (4 files) "
        << (secondsNow() - removalStart) * 1000 << endl;
    current = 0;
    player.volume = 0;
    if (!soak) {
      // Retire the current file and its prefetched neighbour mid-playback.
      auto expected = queueList.path(2);
      play(0);
      auto deadline = secondsNow() + 6;
      while (!player.finished && player.position < 200 &&
             secondsNow() < deadline)
        Sleep(10);
      if (player.finished || player.position < 200) {
        player.cancel();
        log << "Playback failed to advance: " << utf(player.error) << endl;
        return 17;
      }
      int before = player.position;
      for (int i = 0; i < int(rows.size()); ++i)
        if (rows[i] < 2)
          picking.select(i);
      removeSelection();
      prompt.alsoQueue = true;
      confirmLibraryRemoval();
      if (!finishing || player.position < before || queueList.size() != 2)
        return 18;
      while (!player.finished && !player.advance && secondsNow() < deadline)
        Sleep(10);
      log << "Live removal, in-stream transitions " << player.advance << endl;
      if (player.finished || player.advance != 1 || player.drops)
        return 19;
      SendMessage(win, WM_TIMER, 1, 0);
      if (!active || finishing || now().path != expected)
        return 20;
      player.cancel();
      active = false;
      KillTimer(win, 1);
      syncVector();
      undoSelection();
      if (current != 2 || queueList.size() != 4 || library.size() != 4)
        return 21;
      current = 0;
      player.position = 0;
    }
    effects.depth = true;
    effects.depthAmount = 7;
    effects.graphic = true;
    effects.space = true;
    effects.bands = profiles[2];
    auto &t=effects.tuning;
    t.source=hp::find(L"Sony WH-1000XM5");
    t.goal=hp::find(L"Sennheiser HD 600");
    t.selected=true;t.amount=63;t.refresh();
    auto stored=t;
    persist();
    // Fail the third replacement row after the old queue and settings have
    // been overwritten inside the transaction. Verify rollback then retry.
    prefs.sql("CREATE TEMP TRIGGER fail_save BEFORE INSERT ON queue WHEN "
              "(SELECT count(*) FROM queue)=2 BEGIN SELECT "
              "RAISE(ABORT,'injected write failure'); END");
    auto firstPath = queueList.path(0);
    swap(queueList.records[0], queueList.records[1]);
    player.volume = 37;
    bool failed = false;
    try {
      persist();
    } catch (...) {
      failed = true;
    }
    if (!failed || !sqlite3_get_autocommit(prefs.db))
      return 22;
    prefs.sql("DROP TRIGGER fail_save");
    effects = {};
    options.clear();
    queueList.clear();
    restore();
    if (device != output || queueList.size() != 4 || current != 0 ||
        player.volume != 0 || queueList.path(0) != firstPath)
      return 3;
    if (effects.tuning!=stored || !effects.space || !effects.graphic || !effects.depth ||
        effects.depthAmount != 7 || effects.bands != profiles[2])
      return 9;
    persist();
    log << "Session rollback and retry passed" << endl;
    effects = {};
    effects.space = spaceLibrary;
    if (!soak) {
      // Send power messages to the test window only. Never suspend Windows
      // or reconfigure a real endpoint. All playback here is muted.
      play(0, 175);
      auto waitForProgress = [](int start) {
        double end = secondsNow() + 5;
        while (!player.finished && player.position <= start &&
               secondsNow() < end)
          Sleep(5);
        return !player.finished && player.position > start;
      };
      if (!waitForProgress(175))
        return 31;
      SendMessage(win, WM_POWERBROADCAST, PBT_APMSUSPEND, 0);
      int saved = resumeMs;
      SendMessage(win, WM_POWERBROADCAST, PBT_APMRESUMEAUTOMATIC, 0);
      if (active || saved <= 175 || player.position != saved)
        return 32;
      device = L"{0.0.0.00000000}.{00000000-0000-0000-0000-000000000000}";
      toggle();
      auto deadline = secondsNow() + 5;
      while (!player.finished && secondsNow() < deadline)
        Sleep(5);
      if (!player.finished || !player.outputLost)
        return 33;
      SendMessage(win, WM_TIMER, 1, 0);
      if (active || resumeMs != saved || notice != outputHint)
        return 34;
      // Simulate an endpoint rejecting Initialize after a retry. The
      // failed worker above has been joined by interruptOutput.
      active = true;
      resumeMs = 0;
      player.outputLost = false;
      player.error = L"Output is in use by another application";
      SendMessage(win, WM_TIMER, 1, 0);
      if (active || resumeMs != saved || notice != player.error)
        return 36;
      device = output;
      toggle();
      if (!waitForProgress(saved) || current != 0)
        return 35;
      log << "Output retry advanced from " << saved << " to "
          << player.position << " ms" << endl;
      interruptOutput(L"");
      resumeMs = 0;
    }
    auto loadLargeLibrary = [&] {
      catalog.db.sql(
          "WITH RECURSIVE tracks(i) AS (VALUES(1) UNION ALL SELECT i+1 FROM "
          "tracks WHERE i<100000) INSERT INTO songs SELECT 'D:/Music/Artist "
          "'||(i%300)||'/Album '||(i%15000)||'/Track '||i||'.flac','Title "
          "'||i,'Artist '||(i%300),'Album '||(i%15000),240000,0 FROM tracks");
      catalog.db.sql("PRAGMA wal_checkpoint(TRUNCATE)");
      auto timer = chrono::steady_clock::now();
      reload();
      log << "Disk-backed load + sort ms "
          << chrono::duration<double, milli>(chrono::steady_clock::now() -
                                             timer)
                 .count()
          << " songs " << library.size() << " working set KiB " << memoryKB()
          << endl;
    };
    if (spaceLibrary)
      loadLargeLibrary();
    if(signatureTest){
      effects.tuning.selected=true;
      effects.tuning.source=hp::find(L"Sony WH-1000XM5");
      effects.tuning.refresh();
      effects.space=effects.clarity=effects.depth=effects.balance=true;
      panel=View::Equalizer;
    }
    if(scroll){
      auto song = now();
      song.title = L"Concerto for Violin and Orchestra in D Major, Op. 35 — I. Allegro moderato";
      song.artist = L"Chamber Orchestra and Soloists";
      song.album = L"Live at the Concert Hall · Anniversary Edition";
      current = int(queueList.size());
      queueList.push_back(song);
    }
    vector<W> next(soak ? 0 : 5, now().path);
    if (endurance)
      next.assign(299, L"test.flac");
    active = true;
    auto begin = GetTickCount64();
    double cpu = cpuTime();
    player.play(endurance ? L"test.flac" : soak ? L"minute.flac" : now().path,
                device, false, 0, 0, 0, next, effects);
    size_t peak = 0;
    Bitmap display(1040, 700, PixelFormat32bppPARGB);
    {
      Graphics g(&display);
      paint(g, 1040, 700);
    }
    FrameClock cadence;
    int paints = 0;
    double drawBegin = secondsNow();
    if (player.visualize || scroll)
      cadence.start(5);
    if (scroll) {
      if (!rolling.title.moving() || !rolling.credits.moving()) {
        player.cancel();
        return 37;
      }
      rolling.title.epoch = rolling.credits.epoch = drawBegin - 2;
    }
    int last = 0;
    while (!player.finished &&
           GetTickCount64() - begin < (endurance ? 320000 : soak ? 68000 : 10000)) {
      {
        Graphics g(&display);
        if (last != player.advance) {
          last = player.advance;
          paint(g, 1040, 700);
        } else {
          if (scroll)
            rolling.draw(g,1040,700,true);
          if (!scroll || paints % 12 == 0)
            progress(g, 1040, 700);
        }
      }
      peak = max(peak, memoryKB());
      ++paints;
      if (player.visualize || scroll)
        cadence.waitSample();
      else
        Sleep(200);
    }
    double drawSeconds = secondsNow() - drawBegin;
    if(signatureTest && player.live.mask()!=103){player.cancel();return 39;}
    player.cancel();
    double seconds = (GetTickCount64() - begin) * .001;
    if (player.visualize || scroll)
      log << "Offscreen frames per second " << paints / drawSeconds << endl;
    int cores = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    log << "Elapsed seconds " << seconds << "\nSampled playback peak KiB "
        << peak << "\nCPU % of " << cores << " logical CPUs "
        << (cpuTime() - cpu) * 100 / seconds / cores
        << "\nStarvation observations " << player.drops.load()
        << "\nTransitions " << player.advance.load() << "\n"
        << utf(player.error) << endl;
    frame(true);
    if (scroll) {
      CLSID png;
      CLSIDFromString(L"{557CF406-1A04-11D3-9A73-0000F81EF32E}", &png);
      if (display.Save(signatureTest?L"signature-playback.png":L"scroll.png", &png, nullptr) != Ok ||
          player.advance != 5 || !player.error.empty() || player.drops)
        return 38;
      return 0;
    }
    if (soak) {
      if (!player.finished || !player.error.empty() ||
          player.position != (endurance ? 1000 : 60000) ||
          player.advance != (endurance ? 299 : 0))
        return 7;
      if (spaceLibrary) {
        if (!(player.live.mask() & 32) || player.drops)
          return 23;
        log << "Space enabled during large-library playback" << endl;
      } else
        loadLargeLibrary();
      query = L"artist 24";
      auto timer = chrono::steady_clock::now();
      filterRows();
      log << "Filter ms "
          << chrono::duration<double, milli>(chrono::steady_clock::now() -
                                             timer)
                 .count()
          << " matches " << rows.size() << endl;
      return library.size() == 100004 && rows.size() == 3664 ? 0 : 8;
    }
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
    if (rows.empty())
      return 5;
    active = false;
    current = -1;
    page = 3;
    query.clear();
    queueList = library;
    timer = chrono::steady_clock::now();
    picking.begin(1);
    filterRows(true);
    int albums = rows.size();
    picking.all(true);
    removeMarked();
    if (queueList.size())
      return 12;
    undoRemoval();
    log << "Queue group, select all, remove and undo ms "
        << chrono::duration<double, milli>(chrono::steady_clock::now() - timer)
               .count()
        << " albums " << albums << " tracks " << queueList.size() << endl;
    timer = chrono::steady_clock::now();
    persist();
    log << "Queue save ms (in-memory SQLite) "
        << chrono::duration<double, milli>(chrono::steady_clock::now() - timer)
               .count()
        << endl;
    int savedRows = 0;
    prefs.sql("SELECT count(*) FROM queue", {},
              [&](auto r) { savedRows = _wtoi(r[0].c_str()); });
    return queueList.size() == library.size() && !lastRemoval &&
                   savedRows == int(queueList.size())
               ? 0
               : 13;
  } catch (...) {
    return 6;
  }
}
