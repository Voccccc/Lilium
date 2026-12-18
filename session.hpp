// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <map>
#include <unordered_map>
int resumeMs = 0;
map<W, W> options;
W inputValue;
INT_PTR CALLBACK askProc(HWND h, UINT m, WPARAM w, LPARAM p) {
  if (m == WM_INITDIALOG) {
    SetWindowText(h, (LPCWSTR)p);
    SetDlgItemText(h, 100, inputValue.c_str());
    return TRUE;
  }
  if (m == WM_COMMAND) {
    if (LOWORD(w) == IDOK) {
      wchar_t text[1024];
      GetDlgItemText(h, 100, text, 1024);
      inputValue = text;
      EndDialog(h, 1);
      return TRUE;
    }
    if (LOWORD(w) == IDCANCEL) {
      EndDialog(h, 0);
      return TRUE;
    }
  }
  return FALSE;
}
W ask(W caption, W initial = {}) {
  inputValue = initial;
  return DialogBoxParam(GetModuleHandle(nullptr), MAKEINTRESOURCE(101), win,
                        askProc, (LPARAM)caption.c_str()) == 1
             ? inputValue
             : L"";
}
void refreshExclusions();
void restore() {
  prefs.sql("CREATE TABLE IF NOT EXISTS excluded(path TEXT PRIMARY KEY COLLATE "
            "NOCASE,recent INTEGER)");
  refreshExclusions();
  prefs.sql("CREATE TABLE IF NOT EXISTS options(k TEXT PRIMARY KEY,v)");
  prefs.sql("CREATE TABLE IF NOT EXISTS "
            "queue(path,title,artist,album,duration,offset,segment)");
  prefs.sql("CREATE TABLE IF NOT EXISTS smart(name TEXT PRIMARY KEY,term)");
  prefs.sql("CREATE TABLE IF NOT EXISTS edits(path TEXT PRIMARY "
            "KEY,title,artist,album)");
  prefs.sql("SELECT * FROM options", {}, [](auto r) { options[r[0]] = r[1]; });
  prefs.sql("SELECT * FROM queue ORDER BY rowid", {}, [](auto r) {
    queueList.push_back({r[0], r[1], r[2], r[3], _wtoi(r[4].c_str()),
                         _wtoi(r[5].c_str()), bool(_wtoi(r[6].c_str()))});
  });
  if (options.empty())
    return;
  auto val = [](W k) { return _wtoi(options[k].c_str()); };
  auto &fx = options[L"effects"];
  if (!fx.empty()) {
    int flags;
    float f, q, g;
    if (swscanf(fx.c_str(), L"%d %f %f %f", &flags, &f, &q, &g) == 4)
      effects = {bool(flags & 1),
                 bool(flags & 2),
                 bool(flags & 4),
                 bool(flags & 8),
                 bool(flags & 16),
                 bool(flags & 32),
                 f,
                 q,
                 g,
                 0};
  }
  effects.space = val(L"space") != 0;
  if (options.contains(L"headphones")) {
    auto &t = effects.tuning;
    t.source = acoustics::contour::find(options[L"headphones"]);
    t.goal = acoustics::contour::find(options[L"targetCurve"]);
    if (acoustics::contour::compatible(t.source, t.goal)) {
      t.selected = val(L"signature") != 0;
      t.amount = val(L"correction");
      t.refresh();
    } else
      t = {};
  }
  effects.graphic = val(L"graphic") != 0;
  effects.depthAmount =
      options.contains(L"depthAmount") ? clamp(val(L"depthAmount"), 0, 10) : 5;
  for (int i = 0; i < 10; i++)
    effects.bands[i] = clamp(val(L"band" + to_wstring(i)), -12, 12);
  device = options[L"device"];
  pure = val(L"pure");
  light = val(L"light");
  dynamicColor = !options.contains(L"dynamicColor") || val(L"dynamicColor");
  player.visualize = val(L"vector");
  reactivity =
      options.contains(L"reactivity") ? clamp(val(L"reactivity"), 0, 2) : 1;
  online = val(L"online");
  searchReleases = val(L"releaseSearch");
  restartFirst = !options.contains(L"restartFirst") || val(L"restartFirst");
  shuffleOn = val(L"shuffle");
  repeatMode = val(L"repeat");
  player.volume = val(L"volume");
  current = val(L"track");
  if (current < 0 || current >= int(queueList.size()))
    current = -1;
  if (current >= 0) {
    resumeMs = val(L"position");
    player.position = resumeMs;
    artwork(now());
  }
}
struct SessionFull {};
void persist() {
  auto &s = effects;
  options[L"effects"] = to_wstring(s.restore + 2 * s.clarity + 4 * s.depth +
                                   8 * s.balance + 16 * s.eq + 32 * s.replay) +
                        L" " + to_wstring(s.frequency) + L" " +
                        to_wstring(s.q) + L" " + to_wstring(s.gain);
  options[L"space"] = to_wstring(s.space);
  if (acoustics::contour::compatible(s.tuning.source, s.tuning.goal)) {
    options[L"headphones"] = acoustics::contour::title(s.tuning.source);
    options[L"targetCurve"] = acoustics::contour::targetName(s.tuning.goal);
    options[L"signature"] = to_wstring(s.tuning.selected);
    options[L"correction"] = to_wstring(s.tuning.amount);
  }
  options[L"graphic"] = to_wstring(s.graphic);
  options[L"depthAmount"] = to_wstring(int(s.depthAmount));
  for (int i = 0; i < 10; i++)
    options[L"band" + to_wstring(i)] = to_wstring(int(s.bands[i]));
  options[L"device"] = device;
  options[L"pure"] = to_wstring(pure);
  options[L"online"] = to_wstring(online);
  options[L"releaseSearch"] = to_wstring(searchReleases);
  options[L"dynamicColor"] = to_wstring(dynamicColor);
  options[L"reactivity"] = to_wstring(reactivity);
  options[L"vector"] = to_wstring(player.visualize.load());
  options[L"light"] = to_wstring(light);
  options[L"restartFirst"] = to_wstring(restartFirst);
  options[L"shuffle"] = to_wstring(shuffleOn);
  options[L"repeat"] = to_wstring(repeatMode);
  options[L"volume"] = to_wstring(player.volume.load());
  options[L"track"] = to_wstring(current);
  options[L"position"] = to_wstring(active ? player.position.load() : resumeMs);
  try {
    prefs.sql("BEGIN IMMEDIATE");
    for (auto &[k, v] : options)
      prefs.sql("REPLACE INTO options VALUES(?,?)", {k, v});
    prefs.sql("DELETE FROM queue");
    // Compile once per save. An interrupted replacement must leave both the
    // previous queue and its matching playback settings intact.
    sqlite3_stmt *raw = nullptr;
    if (sqlite3_prepare_v2(prefs.db, "INSERT INTO queue VALUES(?,?,?,?,?,?,?)",
                           -1, &raw, nullptr) != SQLITE_OK)
      throw 1;
    unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> statement(
        raw, sqlite3_finalize);
    for (size_t i = 0; i < queueList.size(); ++i) {
      auto path = queueList.path(i);
      auto text = [&](int column, wstring_view value) {
        if (sqlite3_bind_text16(raw, column, value.data(),
                                int(value.size() * sizeof(wchar_t)),
                                SQLITE_TRANSIENT) != SQLITE_OK)
          throw 1;
      };
      text(1, path);
      text(2, queueList.title(i));
      text(3, queueList.artist(i));
      text(4, queueList.album(i));
      const auto &item = queueList.records[i];
      if (sqlite3_bind_int(raw, 5, item.duration) != SQLITE_OK ||
          sqlite3_bind_int(raw, 6, item.offset) != SQLITE_OK ||
          sqlite3_bind_int(raw, 7, item.segment) != SQLITE_OK ||
          sqlite3_step(raw) != SQLITE_DONE || sqlite3_reset(raw) != SQLITE_OK)
        throw 1;
    }
    prefs.sql("COMMIT");
  } catch (...) {
    const bool full = sqlite3_errcode(prefs.db) == SQLITE_FULL;
    if (!sqlite3_get_autocommit(prefs.db))
      sqlite3_exec(prefs.db, "ROLLBACK", nullptr, nullptr, nullptr);
    if (full)
      throw SessionFull{};
    throw;
  }
}
void reload(bool refreshQueue = true) {

  map<W, Database::Row> edits;
  prefs.sql("SELECT * FROM edits", {}, [&](auto r) {
    auto key = r[0];
    edits.emplace(std::move(key), std::move(r));
  });
  unordered_set<W> excluded;
  prefs.sql("SELECT path FROM excluded", {},
            [&](auto r) { excluded.insert(std::move(r[0])); });
  auto fresh = catalog.load(edits, excluded);
  if (refreshQueue && queueList.size()) {
    // Resolve current queue entries against the new library without retaining
    // stale blocks.
    auto original = fresh.size();
    unordered_multimap<size_t, int> byHash;
    for (int i = 0; i < int(queueList.size()); ++i)
      if (!queueList.records[i].segment)
        byHash.emplace(hash<W>{}(queueList.path(i)), i);
    vector<int> indices(queueList.size(), -1);
    for (size_t i = 0; i < fresh.size(); ++i) {
      auto path = fresh.path(i);
      auto [a, b] = byHash.equal_range(hash<W>{}(path));
      for (; a != b; ++a)
        if (queueList.path(a->second) == path)
          indices[a->second] = i;
    }
    for (size_t i = 0; i < indices.size(); ++i)
      if (indices[i] < 0) {
        indices[i] = int(fresh.size());
        fresh.push_back(queueList[i]);
      }

    lastRemoval.reset();
    queueList = fresh.subset(indices);
    fresh.records.resize(original);
  }
  library = std::move(fresh);
  filterRows();
}
#include "tags.hpp"
std::jthread writer;
atomic_bool writing = false;
// A library removal only changes the profile. Keep the scanner's index
// intact so watched folders cannot immediately re-add excluded paths.
bool libraryUndo = false;
int excludedCount = 0;
void refreshExclusions() {
  prefs.sql("SELECT count(*),max(recent) FROM excluded", {}, [](auto row) {
    excludedCount = _wtoi(row[0].c_str());
    libraryUndo = _wtoi(row[1].c_str()) != 0;
  });
}
void restoreMusic(bool all = false) {
  try {
    prefs.sql(all ? "DELETE FROM excluded"
                  : "DELETE FROM excluded WHERE recent=1");
    refreshExclusions();
    reload(false);
  } catch (...) {
    MessageBox(win, L"Could not restore the library. Try again.", L"Lilium",
               MB_ICONERROR);
  }
}
void dismissPrompt() {
  prompt = {};
  if (searchBox && !compact)
    ShowWindow(searchBox, SW_SHOW);
  SetFocus(win);
  redraw();
}
void removeLibrarySelection() {
  if (page == 3 || !picking.count || writing || prompt.open)
    return;
  unordered_set<W> paths;
  for (size_t i = 0; i < library.size(); ++i)
    if (picking.marked[i])
      paths.insert(lower(library.path(i)));
  prompt.queued.resize(queueList.size());
  for (size_t i = 0; i < queueList.size(); ++i)
    if (paths.contains(lower(queueList.path(i)))) {
      prompt.queued[i] = 1;
      ++prompt.matches;
    }
  prompt.open = true;
  if (searchBox)
    ShowWindow(searchBox, SW_HIDE);
  SetFocus(win);
  redraw();
}
void confirmLibraryRemoval() {
  if (!prompt.open)
    return;
  if (page == 3 || !picking.count || writing)
    return;
  int old = selected;
  try {
    prefs.sql("BEGIN IMMEDIATE");
    prefs.sql("UPDATE excluded SET recent=0 WHERE recent=1");
    sqlite3_stmt *raw = nullptr;
    if (sqlite3_prepare_v2(prefs.db,
                           "INSERT OR REPLACE INTO excluded VALUES(?,1)", -1,
                           &raw, nullptr) != SQLITE_OK)
      throw 1;
    unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> stmt(
        raw, sqlite3_finalize);
    for (int i = 0; i < int(library.size()); ++i)
      if (picking.marked[i]) {
        auto path = library.path(i);
        if (sqlite3_bind_text16(raw, 1, path.c_str(), -1, SQLITE_TRANSIENT) !=
                SQLITE_OK ||
            sqlite3_step(raw) != SQLITE_DONE || sqlite3_reset(raw) != SQLITE_OK)
          throw 1;
      }
    prefs.sql("COMMIT");
  } catch (...) {
    sqlite3_exec(prefs.db, "ROLLBACK", nullptr, nullptr, nullptr);
    MessageBox(win, L"Could not update the library. Your files are unchanged.",
               L"Lilium", MB_ICONERROR);
    return;
  }
  if (lastRemoval)
    lastRemoval->combined = false;
  if (prompt.alsoQueue && prompt.matches &&
      prompt.queued.size() == queueList.size())
    removeQueueEntries(prompt.queued, true);
  dismissPrompt();
  libraryUndo = true;
  excludedCount += picking.count;
  size_t keep = 0;
  for (size_t i = 0; i < library.size(); ++i)
    if (!picking.marked[i])
      library.records[keep++] = library.records[i];
  library.records.resize(keep);
  if (!keep)
    library.clear();
  filterRows();
  selected = min(old, max(0, int(rows.size()) - 1));
  scrollRow = max(0, selected - visible + 1);
}
void removeSelection() {
  if (page == 3)
    removeMarked();
  else
    removeLibrarySelection();
}
void undoSelection() {
  if (page == 3)
    undoRemoval();
  else if (libraryUndo) {
    bool both = lastRemoval && lastRemoval->combined;
    restoreMusic();
    if (both && !libraryUndo)
      undoRemoval();
  }
}

vector<W> written;
INT_PTR CALLBACK tagsProc(HWND h, UINT m, WPARAM w, LPARAM l) {
  auto *p = (metadata::Changes *)GetWindowLongPtr(h, DWLP_USER);
  if (m == WM_INITDIALOG) {
    p = (metadata::Changes *)l;
    SetWindowLongPtr(h, DWLP_USER, l);
    EnableWindow(GetDlgItem(h, 200), !p->batch);
    SetDlgItemText(h, 200, p->batch ? L"Multiple tracks" : p->title.c_str());
    SetDlgItemText(h, 201, p->artist.c_str());
    SetDlgItemText(h, 202, p->album.c_str());
    return TRUE;
  }
  if (m == WM_COMMAND && LOWORD(w) == IDCANCEL) {
    EndDialog(h, 0);
    return TRUE;
  }
  if (m == WM_COMMAND && LOWORD(w) == IDOK) {
    wchar_t text[1024];
    auto read = [&](int id) {
      GetDlgItemText(h, id, text, 1024);
      return W(text);
    };
    p->title = p->batch ? L"" : read(200);
    p->artist = read(201);
    p->album = read(202);
    p->write = IsDlgButtonChecked(h, 203) == BST_CHECKED;
    EndDialog(h, 1);
    return TRUE;
  }
  return FALSE;
}
void editTags(bool batch) {
  if (grouped()) {
    MessageBox(win, L"Open an album or artist to edit tracks.", L"Lilium", 0);
    return;
  }
  if (page == 3 || selected >= int(rows.size()))
    return;
  if (writing) {
    MessageBox(win, L"A tag update is already running.", L"Lilium", MB_OK);
    return;
  }
  auto t = library[rows[selected]];
  metadata::Changes change;
  change.batch = batch;
  if (!batch) {
    change.title = t.title;
    change.artist = t.artist;
    change.album = t.album;
  }
  if (DialogBoxParam(GetModuleHandle(nullptr), MAKEINTRESOURCE(102), win,
                     tagsProc, (LPARAM)&change) != 1)
    return;
  if (change.title.empty() && change.artist.empty() && change.album.empty())
    return;
  vector<W> paths;
  for (int index : rows)
    if (batch || index == rows[selected])
      paths.push_back(library[index].path);
  if (change.write) {
    if (MessageBox(win,
                   (L"Write tags to " + to_wstring(paths.size()) +
                    L" file(s)? Each original will be kept alongside its "
                    L"replacement as a .bak file.")
                       .c_str(),
                   L"Save to music files", MB_OKCANCEL | MB_DEFBUTTON2) != IDOK)
      return;
    writing = true;
    notice = L"Saving and checking audio…";
    redraw();
    writer = std::jthread([paths = std::move(paths), change](stop_token stop) {
      int failed = 0;
      for (auto &p : paths) {
        if (stop.stop_requested())
          break;
        try {
          metadata::saveFile(p, change);
          written.push_back(p);
          catalog.enqueue(p);
        } catch (...) {
          failed++;
        }
      }
      PostMessage(win, indexed + 2, failed, 0);
    });
    return;
  }
  prefs.sql("BEGIN");
  try {
    for (int i : rows) {
      auto v = library[i];
      if (!batch && i != rows[selected])
        continue;
      prefs.sql("REPLACE INTO edits VALUES(?,?,?,?)",
                {v.path, change.title.empty() ? v.title : change.title,
                 change.artist.empty() ? v.artist : change.artist,
                 change.album.empty() ? v.album : change.album});
    }
    prefs.sql("COMMIT");
  } catch (...) {
    prefs.sql("ROLLBACK");
    throw;
  }
  reload();
}
void loadList(fs::path path) {
  ifstream f(path);
  string raw;
  vector<Track> list;
  Track file;
  W title;
  bool cue = lower(path.extension().wstring()) == L".cue";
  while (getline(f, raw)) {
    if (raw.starts_with("\xef\xbb\xbf"))
      raw.erase(0, 3);
    if (!raw.empty() && raw.back() == '\r')
      raw.pop_back();
    auto line = wide(raw);
    line.erase(0, line.find_first_not_of(L" \t"));
    if (line.empty() || line[0] == '#')
      continue;
    auto read = [&](W name) {
      auto p = (path.parent_path() / name).lexically_normal();
      if (!fs::is_regular_file(p))
        throw 1;
      return readTrack(p);
    };
    if (!cue) {
      list.push_back(read(line));
      continue;
    }
    auto quoted = [&] {
      auto a = line.find('"'), b = line.rfind('"');
      return line.substr(a + 1, b - a - 1);
    };
    if (line.starts_with(L"FILE "))
      file = read(quoted());
    if (line.starts_with(L"TITLE "))
      title = quoted();
    int m, s, frame;
    if (swscanf(line.c_str(), L"INDEX 01 %d:%d:%d", &m, &s, &frame) == 3) {
      int start = (m * 60 + s) * 1000 + frame * 1000 / 75;
      if (file.path.empty() || start >= file.duration || start < 0)
        throw 1;
      if (!list.empty() && list.back().path == file.path) {
        if (start <= list.back().offset)
          throw 1;
        list.back().duration = start - list.back().offset;
      }
      Track t = file;
      t.segment = true;
      t.offset = start;
      t.duration -= start;
      if (!title.empty())
        t.title = title;
      list.push_back(t);
    }
  }
  if (list.empty())
    throw 1;
  lastRemoval.reset();
  for (auto &t : list)
    queueList.push_back(t);
  page = 3;
  SetWindowText(searchBox, L"");
  filterRows();
}
void exportList() {
  wchar_t path[32768] = L"Lilium.m3u8";
  OPENFILENAME of{sizeof(of)};
  of.hwndOwner = win;
  of.lpstrFile = path;
  of.nMaxFile = 32768;
  of.lpstrDefExt = L"m3u8";
  of.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR;
  if (GetSaveFileName(&of)) {
    ofstream f(fs::path(path), ios::binary);
    f << "#EXTM3U\n";
    for (size_t idx = 0; idx < queueList.size(); ++idx)
      f << utf(queueList[idx].path) << "\n";
    if (!f)
      throw 1;
  }
}
void queueEdit(int cmd) {
  if (selected >= int(rows.size()))
    return;
  int i = rows[selected];
  if (cmd == 1) {
    lastRemoval.reset();
    if (grouped()) {
      for (int j : groups[i])
        queueList.push_back(library[j]);
    } else
      queueList.push_back(source()[i]);
  } else if (page == 3) {
    if (cmd == 2) {
      if (!picking.editing())
        picking.select(selected);
      removeMarked();
      return;
    } else {
      int j = i + (cmd == 3 ? -1 : 1);
      if (j < 0 || j >= int(queueList.size()))
        return;
      lastRemoval.reset();
      swap(queueList.records[i], queueList.records[j]);
      if (current == i)
        current = j;
      else if (current == j)
        current = i;
    }
  }
  if (cmd > 1 && active) {
    bool paused = player.paused;
    play(current, player.position);
    if (paused) {
      player.pause(true);
      KillTimer(win, 1);
      desktop::update(now().title, now().artist, false);
    }
  }
  auto old = selected;
  filterRows();
  selected = clamp(old + (cmd == 3   ? -1
                          : cmd == 4 ? 1
                                     : 0),
                   0, max(0, int(rows.size()) - 1));
  scrollRow = max(0, selected - visible + 1);
  redraw();
}
