// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "art.hpp"
#include "lilium_version.h"
#include <array>
#include <bcrypt.h>
namespace updates {
constexpr UINT message = WM_APP + 22;
constexpr wchar_t current[] = L"v" LILIUM_VERSION;

constexpr wchar_t repository[] = L"/repos/Voccccc/Lilium/releases";
constexpr wchar_t asset[] = L"Lilium-win64.zip";
constexpr size_t limit = 32 * 1024 * 1024;
// Core version, maturity (alpha < beta < stable), numeric preview number.
using Version = array<int, 5>;
inline Version version(const W &tag) {
  Version v{};
  size_t i = 1;
  if (tag.empty() || tag[0] != L'v')
    throw 1;
  auto number = [&]() {
    int n = 0;
    size_t start = i;
    while (i < tag.size() && tag[i] >= L'0' && tag[i] <= L'9') {
      if (i - start >= 6)
        throw 1;
      n = 10 * n + (tag[i++] - L'0');
    }
    if (i == start || (i - start > 1 && tag[start] == L'0'))
      throw 1;
    return n;
  };
  for (int j = 0; j < 3; j++) {
    v[j] = number();
    if (j < 2 && (i >= tag.size() || tag[i++] != L'.'))
      throw 1;
  }
  v[3] = 2;
  if (i < tag.size()) {
    if (tag.compare(i, 7, L"-alpha.") == 0) {
      v[3] = 0;
      i += 7;
    } else if (tag.compare(i, 6, L"-beta.") == 0) {
      v[3] = 1;
      i += 6;
    } else {
      throw 1;
    }
    v[4] = number();
    if (!v[4] || i != tag.size())
      throw 1;
  }
  return v;
}
struct Release {
  W tag, digest;
  size_t bytes = 0;
};
struct Feed {
  Version installed, best{};
  W json, tag;
  explicit Feed(const W &local) : installed(version(local)) {}
  int page(const W &data) {
    Database db;
    db.open(L":memory:");
    int count = -1;
    db.sql("SELECT json_array_length(?1) WHERE json_type(?1)='array'",
           {data}, [&](auto row) { count = stoi(row[0]); });
    if (count < 0)
      throw 1;
    db.sql("SELECT value,json_extract(value,'$.tag_name'),"
           "json_type(value,'$.prerelease') FROM json_each(?1) "
           "WHERE type='object' AND json_type(value,'$.draft')='false' "
           "AND json_type(value,'$.tag_name')='text'", {data}, [&](auto row) {
      Version v;
      try {
        v = version(row[1]);
      } catch (int) {
        return;
      }
      if (v[3] < installed[3] || v < best ||
          row[2] != (v[3] == 2 ? L"false" : L"true"))
        return;
      best = v;
      json = row[0];
      tag = row[1];
    });
    return count;
  }
};
// Never fall back to an older download when the newest package is invalid.
inline Release packageFor(const Feed &feed) {
  if (feed.tag.empty())
    throw 1;
  Release r{feed.tag, L"", 0};
  if (feed.best <= feed.installed)
    return r;
  Database db;
  db.open(L":memory:");
  const W &json = feed.json;
  int count = 0;
  db.sql("SELECT json_extract(value,'$.digest'),json_extract(value,'$.size') "
         "FROM json_each(?1,'$.assets') WHERE json_extract(value,'$.name')=?2 "
         "AND json_extract(value,'$.state')='uploaded' AND "
         "json_type(value,'$.size')='integer'",
         {json, asset}, [&](auto row) {
           ++count;
           r.digest = row[0];
           r.bytes = stoull(row[1]);
         });
  if (count != 1 || !r.bytes || r.bytes > limit || r.digest.size() != 71 ||
      !r.digest.starts_with(L"sha256:") ||
      r.digest.find_first_not_of(L"0123456789abcdef", 7) != W::npos)
    throw 2;
  return r;
}
inline W sha(vector<BYTE> &data) {
  BYTE bytes[32];
  BCRYPT_ALG_HANDLE provider = nullptr;
  if (BCryptOpenAlgorithmProvider(&provider, BCRYPT_SHA256_ALGORITHM, nullptr,
                                  0) < 0)
    throw 1;
  auto result = BCryptHash(provider, nullptr, 0, data.data(),
                           ULONG(data.size()), bytes, sizeof(bytes));
  BCryptCloseAlgorithmProvider(provider, 0);
  if (result < 0)
    throw 1;
  W s = L"sha256:";
  for (auto b : bytes) {
    s += L"0123456789abcdef"[b >> 4];
    s += L"0123456789abcdef"[b & 15];
  }
  return s;
}
inline fs::path folder() {
  wchar_t path[32768];
  auto n = GetModuleFileNameW(nullptr, path, 32768);
  if (!n || n >= 32768)
    throw 1;
  return fs::path(path).parent_path();
}
inline bool run(const fs::path &exe, W args, const fs::path &cwd,
                bool wait = true) {
  STARTUPINFOW si{sizeof(si)};
  PROCESS_INFORMATION pi{};
  W command = L"\"" + exe.wstring() + L"\" " + args;
  if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE,
                      CREATE_NO_WINDOW, nullptr, cwd.c_str(), &si, &pi))
    return false;
  CloseHandle(pi.hThread);
  DWORD code = 0;
  if (wait && (WaitForSingleObject(pi.hProcess, 60000) != WAIT_OBJECT_0 ||
               !GetExitCodeProcess(pi.hProcess, &code)))
    code = 1;
  CloseHandle(pi.hProcess);
  return !code;
}
// Upgrade only the known portable distribution. Leave adjacent music and other
// files alone.
constexpr const wchar_t *files[] = {L"avcodec-62.dll",
                                    L"avformat-62.dll",
                                    L"avutil-60.dll",
                                    L"swresample-6.dll",
                                    L"verify_pcm.exe",
                                    L"LICENSE",
                                    L"README.md",
                                    L"STATUS.md",
                                    L"ACOUSTICS.md",
                                    L"SPACE.md",
                                    L"SIGNATURE.md",
                                    L"BENCHMARKS.md",
                                    L"bootstrap.ps1",
                                    L"codecs.ps1",
                                    L"FFmpeg-LGPL-2.1.txt",
                                    L"FFmpeg-license.md",
                                    L"TagLib-LGPL-2.1.txt",
                                    L"TagLib-authors.txt",
                                    L"utfcpp-Boost.txt",
                                    L"LLVM.txt",
                                    L"BETA.md",
                                    L"GUIDE.md",
                                    L"BUILD.md",
                                    L"FFmpeg-build.txt",
                                    L"Lilium.exe"};
inline fs::path stage(const fs::path &root, Release r, vector<BYTE> &data) {
  if (data.size() != r.bytes || sha(data) != r.digest)
    throw 3;
  GUID guid{};
  wchar_t id[40];
  if (FAILED(CoCreateGuid(&guid)) || !StringFromGUID2(guid, id, 40))
    throw 1;
  auto dir = root / (W(L".lilium-") + id);
  if (!fs::create_directory(dir))
    throw 1;
  auto zip = dir / L"update.zip";
  ofstream out(zip, ios::binary);
  out.write((char *)data.data(), data.size());
  out.close();
  if (!out)
    throw 1;
  wchar_t system[MAX_PATH];
  auto n = GetSystemDirectoryW(system, MAX_PATH);
  if (!n || n >= MAX_PATH)
    throw 1;
  W args = L"-xf update.zip";
  for (auto name : files)
    args += W(L" Lilium/") + name;
  if (!run(fs::path(system) / L"tar.exe", args, dir))
    throw 1;
  auto app = dir / L"Lilium";
  if (GetFileAttributesW(app.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT)
    throw 1;
  for (auto name : files) {
    auto p = app / name;
    if ((GetFileAttributesW(p.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT) ||
        !fs::is_regular_file(p) || !fs::file_size(p))
      throw 1;
  }

  fs::remove(zip);
  return app;
}
inline bool install(const fs::path &app, bool restart) {
  auto dir = app.parent_path(), root = dir.parent_path(),
       backup = dir / L"previous";
  if (!fs::is_regular_file(root / L"FFmpeg-build.txt") ||
      app.filename() != L"Lilium" ||
      !dir.filename().wstring().starts_with(L".lilium-{") ||
      !fs::is_regular_file(root / L"Lilium.exe") ||
      !fs::create_directory(backup))
    return false;
  size_t moved = 0;
  try {
    for (auto name : files) {
      auto dest = root / name;
      if (fs::exists(dest)) {
        if (!fs::is_regular_file(dest) ||
            (GetFileAttributesW(dest.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT))
          throw 1;
        fs::rename(dest, backup / name);
      }
      ++moved;
      fs::copy_file(app / name, dest);
    }
    if (!run(root / L"Lilium.exe", L"--verify-controls", root))
      throw 1;
    if (restart && !run(root / L"Lilium.exe", L"", root, false))
      throw 1;
    return true;
  } catch (...) {
    while (moved) {
      auto name = files[--moved];
      error_code ec;
      fs::remove(root / name, ec);
      if (fs::exists(backup / name, ec))
        fs::rename(backup / name, root / name, ec);
    }
    return false;
  }
}
inline int apply(W args) {
  try {
    DWORD pid = stoul(args);
    HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, pid);
    if (process) {
      auto result = WaitForSingleObject(process, 60000);
      CloseHandle(process);
      if (result != WAIT_OBJECT_0)
        throw 1;
    } else if (GetLastError() != ERROR_INVALID_PARAMETER)
      throw 1;
    if (install(folder(), true))
      return 0;
  } catch (...) {
  }
  MessageBoxW(nullptr,
              L"Close other copies of Lilium and try again. Check the update "
              L"folder for backup files.",
              L"Update could not finish", MB_OK | MB_ICONERROR);
  return 1;
}
enum class State {
  Idle,
  Checking,
  Empty,
  Current,
  Available,
  Downloading,
  Ready,
  Offline,
  Missing,
  Failed,
  Corrupt
};
struct Result {
  State state = State::Idle;
  Release release;
  fs::path app;
};
inline Result ui, pending;
inline thread job;
inline bool busy() {
  return ui.state == State::Checking || ui.state == State::Downloading;
}
inline Result lookup(const W &installed = current) {
  try {
    Feed feed(installed);
    for (int page = 1; page <= 30; ++page) {
      auto data = fetch(L"api.github.com", W(repository) +
                        L"?per_page=30&page=" + to_wstring(page), 4000000);
      if (data.empty())
        return {State::Offline};
      if (feed.page(wide(string(data.begin(), data.end()))) < 30) {
        if (feed.tag.empty())
          return {State::Empty};
        auto r = packageFor(feed);
        return {r.bytes ? State::Available : State::Current, r};
      }
    }
    return {State::Offline};
  } catch (int error) {
    return {error == 2 ? State::Missing : State::Offline};
  } catch (...) {
    return {State::Offline};
  }
}
inline Result download(Release r, const fs::path &root = folder()) {
  try {
    auto data = fetch(
        L"github.com",
        L"/Voccccc/Lilium/releases/download/" + r.tag + L"/" + asset, r.bytes);
    if (data.empty())
      return {State::Failed};
    return {State::Ready, r, stage(root, r, data)};
  } catch (int error) {
    return {error == 3 ? State::Corrupt : State::Failed};
  } catch (...) {
    return {State::Failed};
  }
}
inline void finish() {
  if (job.joinable()) {
    job.join();
    ui = std::move(pending);
  }
}
inline void act(HWND hwnd, bool writing) {
  if (busy())
    return;
  if (ui.state == State::Ready) {
    if (writing) {
      MessageBoxW(hwnd, L"Wait for your music tags to finish saving.",
                  L"Lilium", MB_OK);
      return;
    }
    if (!run(ui.app / L"Lilium.exe", L"--check-version " + ui.release.tag,
             ui.app) ||
        !run(ui.app / L"Lilium.exe",
             L"--apply-update " + to_wstring(GetCurrentProcessId()), ui.app,
             false)) {
      ui.state = State::Failed;
      InvalidateRect(hwnd, nullptr, FALSE);
      return;
    }
    SendMessage(hwnd, WM_CLOSE, 0, 0);
    return;
  }
  bool get = ui.state == State::Available;
  ui.state = get ? State::Downloading : State::Checking;
  try {
    job = thread([hwnd, get, r = ui.release] {
      pending = get ? download(r) : lookup();
      PostMessage(hwnd, message, 0, 0);
    });
  } catch (...) {
    ui.state = State::Failed;
  }
  InvalidateRect(hwnd, nullptr, FALSE);
}
struct Copy {
  W title, detail, button;
};
inline Copy copy() {
  switch (ui.state) {
  case State::Checking:
    return {L"Checking for updates…",
            L"Checking your release channel on GitHub.", L""};
  case State::Empty:
    return {L"No matching releases", L"Check back later.",
            L"Check again"};
  case State::Current:
    return {L"You're up to date", L"You have the latest version of Lilium.",
            L"Check again"};
  case State::Available:
    return {L"Lilium " + ui.release.tag + L" is available",
            L"Keep listening while the update downloads.", L"Download update"};
  case State::Downloading:
    return {L"Getting your update…", L"Downloading and checking the files.",
            L""};
  case State::Ready:
    return {L"Ready to install",
            L"Playback will stop. Your library and settings stay.",
            L"Restart and update"};
  case State::Missing:
    return {L"Waiting for Windows files",
            L"This release has no compatible verified package.",
            L"Check again"};
  case State::Corrupt:
    return {L"Download didn't match",
            L"The files failed verification. Nothing was installed.",
            L"Try again"};
  case State::Failed:
    return {L"Couldn't prepare update",
            L"Check your connection and folder permissions.", L"Try again"};
  case State::Offline:
    return {L"Couldn't reach GitHub",
            L"Check your connection or try again later.", L"Try again"};
  default:
    return {L"Keep Lilium up to date",
            version(current)[3] == 2 ? L"Check GitHub for stable releases."
                                     : L"Check GitHub for previews and stable releases.",
            L"Check for updates"};
  }
}
} // namespace updates
