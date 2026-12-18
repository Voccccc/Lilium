// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "audio.hpp"
#include <condition_variable>
#include <deque>
#include <fstream>
#include <map>
#include <mutex>
#include <set>
#include <sqlite3.h>
#include <unordered_set>
struct Track {
  W path, title, artist, album;
  int duration = 0, offset = 0;
  bool segment = false;
};
#include "tracks.hpp"
inline Track readTrack(W path) {
  Media m;
  m.open(path);
  auto title = m.tag("title");
  if (title.empty())
    title = fs::path(path).stem().wstring();
  return {path, title, m.tag("artist"), m.tag("album"),
          int(max<int64_t>(0, m.f->duration / 1000))};
}
struct Database {
  sqlite3 *db = nullptr;
  ~Database() { sqlite3_close(db); }
  void open(W path) {
    if (sqlite3_open16(path.c_str(), &db) != SQLITE_OK)
      throw 1;
    sqlite3_busy_timeout(db, 3000);
  }
  using Row = vector<W>;
  void sql(const char *q, Row args = {}, function<void(Row)> callback = {}) {
    sqlite3_stmt *p = nullptr;
    if (sqlite3_prepare_v2(db, q, -1, &p, nullptr) != SQLITE_OK)
      throw 1;
    unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> stmt(
        p, sqlite3_finalize);
    int i = 0;
    for (auto &s : args)
      sqlite3_bind_text16(p, ++i, s.c_str(), -1, SQLITE_STATIC);
    int r;
    while ((r = sqlite3_step(p)) == SQLITE_ROW)
      if (callback) {
        Row row;
        for (int j = 0; j < sqlite3_column_count(p); j++) {
          auto s = (const wchar_t *)sqlite3_column_text16(p, j);
          row.emplace_back(s ? s : L"");
        }
        callback(row);
      }
    if (r != SQLITE_DONE)
      throw 1;
  }
};
constexpr UINT indexed = WM_APP + 1;
struct Catalog {
  Database db;
  HWND target;
  mutex lock;
  condition_variable cv;
  struct Job {
    W path;
    bool once;
    bool operator==(const Job &) const = default;
  };
  deque<Job> jobs;
  thread scanner;
  vector<thread> watchers;
  set<W> roots;
  HANDLE quit = CreateEvent(nullptr, TRUE, FALSE, nullptr);
  ~Catalog() {
    {
      lock_guard guard(lock);
      SetEvent(quit);
    }
    cv.notify_all();
    if (scanner.joinable())
      scanner.join();
    for (auto &t : watchers)
      t.join();
    CloseHandle(quit);
  }
  bool ending() { return WaitForSingleObject(quit, 0) == 0; }
  void enqueue(W path, bool once = false) {
    {
      lock_guard guard(lock);
      Job request{std::move(path), once};
      if (find(jobs.begin(), jobs.end(), request) == jobs.end())
        jobs.push_back(std::move(request));
    }
    cv.notify_one();
  }
  void watch(W path) {
    if (!roots.insert(path).second)
      return;
    watchers.emplace_back([this, path] {
      HANDLE event = FindFirstChangeNotification(
          path.c_str(), TRUE,
          FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME |
              FILE_NOTIFY_CHANGE_LAST_WRITE);
      if (event == INVALID_HANDLE_VALUE)
        return;
      HANDLE events[] = {quit, event};
      while (WaitForMultipleObjects(2, events, FALSE, INFINITE) ==
             WAIT_OBJECT_0 + 1) {
        if (!FindNextChangeNotification(event) ||
            WaitForSingleObject(quit, 600) == 0)
          break;
        enqueue(path);
      }
      FindCloseChangeNotification(event);
    });
  }
  void scan(const Job &job) {
    auto &path = job.path;
    error_code ec;
    auto file = fs::path(path);
    if (!fs::is_directory(file, ec)) {
      if (job.once)
        throw 1;
      index(file);
      return;
    }
    if (!job.once) {
      db.sql("INSERT OR IGNORE INTO roots VALUES(?)", {path});
      watch(path);
    }
    bool incomplete = false;
    fs::recursive_directory_iterator it(
        file, fs::directory_options::skip_permission_denied, ec),
        end;
    if (ec)
      throw 1;
    for (; it != end; it.increment(ec)) {
      if (ec)
        incomplete = true;
      const auto &entry = *it;
      if (ending())
        return;
      if (!entry.is_regular_file(ec)) {
        incomplete |= bool(ec);
        continue;
      }
      W ext = entry.path().extension().wstring();
      CharLowerBuff(ext.data(), ext.size());
      static const set<W> types{L".mp3",  L".flac", L".wav", L".opus",
                                L".ogg",  L".aac",  L".m4a", L".aif",
                                L".aiff", L".alac", L".oga"};
      if (types.contains(ext))
        try {
          index(entry.path());
        } catch (...) {
          incomplete = true;
        }
    }
    if (ec || (job.once && incomplete))
      throw 1;
    // A one-time import only adds or refreshes files. Missing entries are
    // reconciled exclusively by the watcher for a registered root.
    if (job.once)
      return;
    vector<W> gone;
    db.sql("SELECT path FROM songs WHERE substr(path,1,length(?))=?",
           {path + L"\\", path + L"\\"}, [&](auto r) {
             if (!fs::exists(r[0], ec) && !ec)
               gone.push_back(r[0]);
           });
    for (auto &p : gone)
      db.sql("DELETE FROM songs WHERE path=?", {p});
    if (incomplete)
      throw 1;
  }
  void index(fs::path file) {
    W path = file.wstring(),
      time = to_wstring(
          (long long)fs::last_write_time(file).time_since_epoch().count());
    bool cached = false;
    db.sql("SELECT 1 FROM songs WHERE path=? AND modified=?", {path, time},
           [&](auto) { cached = true; });
    if (cached)
      return;
    auto t = readTrack(path);
    db.sql("REPLACE INTO songs VALUES(?,?,?,?,?,?)",
           {path, t.title, t.artist, t.album, to_wstring(t.duration), time});
  }
  TrackList load(const map<W, Database::Row> &edits,
                 const unordered_set<W> &excluded) {
    TrackList list;
    db.sql("SELECT count(*) FROM songs", {},
           [&](auto r) { list.reserve(_wtoi(r[0].c_str())); });
    db.sql("SELECT path,title,artist,album,duration FROM songs", {},
           [&](auto r) {
             if (!excluded.empty() && excluded.contains(r[0]))
               return;
             if (!edits.empty()) {
               auto it = edits.find(r[0]);
               if (it != edits.end())
                 for (int k = 1; k <= 3; k++)
                   r[k] = it->second[k];
             }
             list.push_back({std::move(r[0]), std::move(r[1]), std::move(r[2]),
                             std::move(r[3]), _wtoi(r[4].c_str())});
           });
    // The UI browses the in-memory index after this sequential scan.
    sqlite3_db_release_memory(db.db);
    return list;
  }
  void start(HWND window, W path) {
    target = window;
    db.open(path);
    db.sql("PRAGMA journal_mode=WAL");
    db.sql("CREATE TABLE IF NOT EXISTS songs(path TEXT PRIMARY KEY COLLATE "
           "NOCASE,title,artist,album,duration,modified)");
    db.sql("CREATE TABLE IF NOT EXISTS roots(path TEXT PRIMARY KEY)");
    db.sql("SELECT path FROM roots", {}, [&](auto r) { enqueue(r[0]); });
    scanner = thread([this] {
      while (!ending()) {
        deque<Job> batch;
        {
          unique_lock guard(lock);
          cv.wait(guard, [&] { return ending() || !jobs.empty(); });
          batch.swap(jobs);
        }
        if (ending())
          return;
        bool failed = false, imported = false;
        try {
          db.sql("BEGIN");
          for (auto &p : batch) {
            if (ending())
              break;
            try {
              imported |= p.once;
              scan(p);
            } catch (...) {
              failed = true;
            }
          }
          db.sql("COMMIT");
        } catch (...) {
          sqlite3_exec(db.db, "ROLLBACK", nullptr, nullptr, nullptr);
          failed = true;
        }
        PostMessage(target, indexed, failed, imported);
      }
    });
  }
};
