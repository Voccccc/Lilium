// SPDX-License-Identifier: GPL-3.0-only
#include "catalog.hpp"
#include <cstdio>

// Use a private database and wait for the same completion messages as the UI.
int wmain() {
  HWND target = CreateWindowW(L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE,
                              nullptr, nullptr, nullptr);
  if (!target)
    return 1;
  auto complete = [&](bool once, bool failure = false) {
    auto end = GetTickCount64() + 8000;
    do {
      MSG msg{};
      if (PeekMessage(&msg, target, indexed, indexed, PM_REMOVE))
        return bool(msg.lParam) == once && bool(msg.wParam) == failure;
      Sleep(5);
    } while (GetTickCount64() < end);
    return false;
  };
  try {
    auto work =
        fs::current_path() / (L"import-test-" + to_wstring(GetTickCount64()));
    if (!fs::create_directory(work))
      return 2;
    auto root = work / L"Été 音楽.cue", album = root / L"Disc 1";
    fs::create_directories(album);
    fs::copy_file("test.wav", root / L"First.WAV");
    fs::copy_file("test.wav", album / L"Deuxième.wav");
    ofstream(album / L"cover.jpg") << "ignored";
    ofstream(album / L"list.m3u") << "First.WAV";
    auto db = (work / L"library.db").wstring();
    auto roots = [](Catalog &cat) {
      int count = 0;
      cat.db.sql("SELECT path FROM roots", {}, [&](auto) { ++count; });
      return count;
    };
    {
      Catalog cat;
      cat.start(target, db);
      cat.enqueue(root.wstring(), true);
      if (!complete(true) || roots(cat) || cat.load({}, {}).size() != 2)
        return 3;
      cat.enqueue(root.wstring(), true);
      if (!complete(true) || cat.load({}, {}).size() != 2)
        return 4;
      if (cat.load({}, {(album / L"Deuxième.wav").wstring()}).size() != 1)
        return 5;
      cat.enqueue((work / L"missing").wstring(), true);
      if (!complete(true, true))
        return 6;
    }
    fs::copy_file("test.wav", album / L"New.wav");
    {
      Catalog cat;
      cat.start(target, db);
      if (roots(cat) || cat.load({}, {}).size() != 2)
        return 7;
      ofstream(album / L"broken.flac") << "invalid";
      cat.enqueue(root.wstring(), true);
      if (!complete(true, true) || cat.load({}, {}).size() != 3 || roots(cat))
        return 8;
      cat.enqueue(root.wstring());
      if (!complete(false, true) || roots(cat) != 1)
        return 9;
    }
    // A broken file must not keep a watched root from dropping stale paths.
    fs::rename(root / L"First.WAV", work / L"outside.wav");
    fs::copy_file("test.wav", album / L"After restart.wav");
    {
      Catalog cat;
      cat.start(target, db);
      if (!complete(false, true) || cat.load({}, {}).size() != 3 ||
          roots(cat) != 1)
        return 10;
      auto tracks = cat.load({}, {});
      for (size_t i = 0; i < tracks.size(); ++i)
        if (!fs::exists(tracks.path(i)))
          return 12;
    }
    puts("Folder import, deduplication, exclusions, persistence, partial "
         "failures and watched rescan passed");
    return 0;
  } catch (...) {
    return 11;
  }
}
