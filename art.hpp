#pragma once
#include "catalog.hpp"
#include <gdiplus.h>
#include <regex>
#include <shlwapi.h>
#include <winhttp.h>
using namespace Gdiplus;
struct Http {
  HINTERNET h;
  ~Http() {
    if (h)
      WinHttpCloseHandle(h);
  }
};
inline vector<BYTE> fetch(W host, W path) {
  Http session{WinHttpOpen(L"Lilium/0.1 (Windows desktop player)",
                           WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr,
                           0)};
  WinHttpSetTimeouts(session.h, 3500, 3500, 3500, 5000);
  Http con{WinHttpConnect(session.h, host.c_str(), 443, 0)};
  Http req{WinHttpOpenRequest(con.h, L"GET", path.c_str(), nullptr, nullptr,
                              nullptr, WINHTTP_FLAG_SECURE)};
  if (!req.h || !WinHttpSendRequest(req.h, nullptr, 0, nullptr, 0, 0, 0) ||
      !WinHttpReceiveResponse(req.h, nullptr))
    return {};
  DWORD status = 0, len = sizeof(status);
  WinHttpQueryHeaders(req.h,
                      WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                      nullptr, &status, &len, nullptr);
  if (status != 200)
    return {};
  vector<BYTE> v;
  BYTE buf[16384];
  DWORD n;
  while (WinHttpReadData(req.h, buf, sizeof(buf), &n) && n) {
    if (v.size() + n > 6000000)
      return {};
    v.insert(v.end(), buf, buf + n);
  }
  return v;
}
inline unique_ptr<Bitmap> thumbnail(Image &img) {
  if (img.GetLastStatus() != Ok || !img.GetWidth() || !img.GetHeight() ||
      uint64_t(img.GetWidth()) * img.GetHeight() > 50000000)
    return {};
  auto out = make_unique<Bitmap>(640, 640);
  Graphics g(out.get());
  g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
  if (g.DrawImage(&img, 0, 0, 640, 640) != Ok)
    return {};
  return out;
}
inline unique_ptr<Bitmap> decodeImage(BYTE *data, int n) {
  ComPtr<IStream> stream;
  stream.Attach(SHCreateMemStream(data, n));
  if (!stream)
    return {};
  Bitmap img(stream.Get());
  return thumbnail(img);
}
inline unique_ptr<Bitmap> discover(Track song, W manual, bool online,
                                   fs::path cache) {
  auto dir = fs::path(song.path).parent_path();
  if (!manual.empty()) {
    Bitmap img(manual.c_str());
    if (auto b = thumbnail(img))
      return b;
  }
  Media m;
  m.open(song.path);
  for (unsigned j = 0; j < m.f->nb_streams; j++) {
    auto &s = *m.f->streams[j];
    if (s.disposition & AV_DISPOSITION_ATTACHED_PIC)
      if (auto b = decodeImage(s.attached_pic.data, s.attached_pic.size))
        return b;
  }
  for (auto name : {L"cover.jpg", L"folder.jpg", L"cover.png", L"front.jpg",
                    L"folder.png"}) {
    Bitmap img((dir / name).c_str());
    if (auto b = thumbnail(img))
      return b;
  }
  auto id = m.tag("musicbrainz_albumid");
  if (id.empty())
    id = m.tag("MusicBrainz Album Id");
  if (!regex_match(
          id, wregex(L"[a-fA-F0-9]{8}(-[a-fA-F0-9]{4}){3}-[a-fA-F0-9]{12}")))
    return {};
  auto path = cache / (id + L".jpg");
  {
    Bitmap img(path.c_str());
    if (auto b = thumbnail(img))
      return b;
  }
  if (!online)
    return {};
  static auto last = 0ull;
  if (GetTickCount64() - last < 1100)
    Sleep(1100);
  last = GetTickCount64();
  if (fetch(L"musicbrainz.org", L"/ws/2/release/" + id + L"?fmt=json").empty())
    return {};
  auto data = fetch(L"coverartarchive.org", L"/release/" + id + L"/front-500");
  if (data.empty())
    return {};
  auto b = decodeImage(data.data(), data.size());
  if (b) {
    fs::create_directories(cache);
    vector<fs::directory_entry> files;
    for (auto &f : fs::directory_iterator(cache))
      if (f.path().extension() == L".jpg")
        files.push_back(f);
    sort(files.begin(), files.end(), [](auto &a, auto &b) {
      return a.last_write_time() < b.last_write_time();
    });
    while (files.size() >= 64) {
      fs::remove(files.front());
      files.erase(files.begin());
    }
    ofstream(path, ios::binary).write((char *)data.data(), data.size());
  }
  return b;
}
