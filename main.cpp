// SPDX-License-Identifier: GPL-3.0-only
#include "audio.hpp"
#include "windows_session.hpp"
#include <gdiplus.h>
#include <map>
#include <oleacc.h>
#include <optional>
#include <random>
#include <shlobj.h>
#include <windowsx.h>
using namespace Gdiplus;
#include "art.hpp"
#include "catalog.hpp"
Catalog catalog;
Database prefs;
fs::path home;
bool online = false, searchReleases = false;
unsigned artGeneration = 0;
thread artThread;
mutex artMutex;
condition_variable artCV;
bool exiting = false;
struct Request {
  Track track;
  W overridePath;
  bool network, search;
  unsigned id;
};
Request pending;
unique_ptr<Bitmap> incoming;
void artLoop() {
  CoInitialize(nullptr);
  for (;;) {
    Request job;
    {
      unique_lock guard(artMutex);
      artCV.wait(guard, [] { return exiting || pending.id; });
      if (exiting)
        break;
      job = pending;
      pending.id = 0;
    }
    try {
      auto result = discover(job.track, job.overridePath, job.network,
                             job.search, home / L"covers");
      lock_guard guard(artMutex);
      incoming = std::move(result);
      PostMessage(catalog.target, indexed + 1, job.id, 0);
    } catch (...) {
      lock_guard guard(artMutex);
      incoming.reset();
      PostMessage(catalog.target, indexed + 1, job.id, 0);
    }
  }
  CoUninitialize();
}
HWND win, searchBox;
Player player;
acoustics::Settings effects;
TrackList library, queueList;
vector<int> rows;
int current = -1, selected = 0, scrollRow = 0, page = 0, repeatMode = 0;
bool light = false, pure = false, shuffleOn = false, compact = false,
     active = false;
W device, notice, query;
float dpi = 1;
unique_ptr<Bitmap> cover, fallback;
Color tint(88, 43, 145);
// A playing file can outlive its queue entry. The cursor points to its
// successor.
optional<Track> finishing;
int successor = 0;
bool hasSong() { return current >= 0 || finishing.has_value(); }
Track now() {
  return finishing ? *finishing : current >= 0 ? queueList[current] : Track{};
}
W stamp(int ms) {
  wchar_t s[32];
  swprintf(s, 32, L"%d:%02d", ms / 60000, ms / 1000 % 60);
  return s;
}
void lily(Graphics &, float, float, float, Color);
#include "visual.hpp"
void redraw() {
  if (win)
    InvalidateRect(win, nullptr, FALSE);
}
W artworkPath;
void artwork(Track song, bool refresh = true) {
  if (!refresh && artworkPath == song.path)
    return;
  artworkPath = song.path;
  cover.reset();
  if (searchBox)
    InvalidateRect(searchBox, nullptr, TRUE);
  tint = Color(88, 43, 145);
  if (!artThread.joinable())
    return;
  W path;
  prefs.sql("SELECT image FROM covers WHERE path=?", {song.path},
            [&](auto r) { path = r[0]; });
  {
    lock_guard guard(artMutex);
    pending = {song, path, online, searchReleases, ++artGeneration};
  }
  artCV.notify_one();
}
int visible = 1, firstTrack = 0;
extern int resumeMs;
void play(int i, int ms = 0) {
  if (i >= 0)
    finishing.reset();
  if ((i < 0 && !finishing) || i >= int(queueList.size()))
    return;
  current = i;
  resumeMs = 0;
  notice.clear();
  auto song = now();
  artwork(song, false);
  SetWindowTextW(win, (song.title + L"   •   Lilium").c_str());
  desktop::update(song.title, song.artist, true);
  firstTrack = finishing ? successor - 1 : current;
  size_t following = 0;
  vector<int> marks;
  int length = song.segment ? song.duration : 0;
  if (!shuffleOn && (repeatMode != 2 || finishing)) {
    for (int j = firstTrack + 1; j < int(queueList.size()); j++) {
      auto &next = queueList.records[j];
      if (song.segment) {
        if (!next.segment || queueList.path(j) != song.path ||
            next.offset != song.offset + length)
          break;
        marks.push_back(length);
        length += next.duration;
      } else {
        if (next.segment)
          break;
        ++following;
      }
    }
  }
  player.play(song.path, device, pure, ms, song.offset, length, {}, effects,
              std::move(marks), following,
              queueList.paths(firstTrack + 1, following));
  active = true;
  {
    SetTimer(win, 1, 200, nullptr);
    syncVector();
  }
  redraw();
}
bool restartFirst = true;
bool shouldRestart(int step, bool automatic, int elapsed) {
  return restartFirst && step < 0 && !automatic && elapsed >= 3000;
}
void nextSong(int step, bool automatic = false) {
  if (hasSong() && shouldRestart(step, automatic,
                                 active ? player.position.load() : resumeMs)) {
    if (active && !player.paused)
      play(current);
    else {
      // A paused seek must never briefly open an audible Pure stream.
      if (active) {
        player.cancel();
        active = false;
        KillTimer(win, 1);
        syncVector();
      }
      resumeMs = player.position = 0;
      redraw();
    }
    return;
  }
  int n = queueList.size();
  if (!n)
    return;
  int i = current + step;
  if (finishing) {
    i = successor + (step < 0 ? -1 : 0);
    if (shuffleOn)
      i = rand() % n;
    else if (automatic && i >= n && repeatMode != 1)
      return;
  } else if (automatic && repeatMode == 2)
    i = current;
  else if (shuffleOn && n > 1)
    i = (current + 1 + rand() % (n - 1)) % n;
  else if (automatic && i >= n && !repeatMode)
    return;
  // Skip unavailable paths during automatic advancement, bounded to one pass.
  for (int tried = 0; tried < n; ++tried, ++i) {
    if (automatic && i >= n && repeatMode != 1)
      return;
    int index = (i + n) % n;
    error_code ec;
    if (!automatic || fs::exists(queueList.path(index), ec)) {
      play(index);
      return;
    }
  }
}
W lower(W s) {
  CharLowerBuff(s.data(), s.size());
  return s;
}
TrackList &source() { return page == 3 ? queueList : library; }
map<int, vector<int>> groups;
optional<W> drill;
int drillPage = 0;
bool descending = false;
bool grouped() { return (page == 1 || page == 2) && !drill; }
W groupKey(const Track &t) { return page == 1 ? t.album : t.artist; }
struct LibraryPrompt {
  bool open = false, alsoQueue = false;
  int matches = 0;
  vector<unsigned char> queued;
} prompt;
#include "queue.hpp"
void filterRows(bool keepSelection) {
  if (prompt.open) {
    prompt = {};
    if (searchBox && !compact)
      ShowWindow(searchBox, SW_SHOW);
  }
  if (!keepSelection)
    picking = {};
  groups.clear();
  if (page != drillPage)
    drill.reset();
  rows.clear();
  auto &v = source();
  auto key = [&](int i) { return page == 1 ? v.album(i) : v.artist(i); };
  for (int i = 0; i < int(v.size()); i++)
    if ((!drill || key(i) == *drill) &&
        (query.empty() || lower(W(v.title(i))
                                    .append(L" ")
                                    .append(v.artist(i))
                                    .append(L" ")
                                    .append(v.album(i)))
                                  .find(query) != W::npos))
      rows.push_back(i);
  picking.groupRows();
  if (page != 3)
    stable_sort(rows.begin(), rows.end(), [&](int i, int j) {
      return page == 1 || page == 2 ? key(i) < key(j) : v.title(i) < v.title(j);
    });
  if (grouped()) {
    vector<int> reps;
    for (int i : rows) {
      if (reps.empty() || key(i) != key(reps.back()))
        reps.push_back(i);
      groups[reps.back()].push_back(i);
    }
    rows.swap(reps);
  }
  if (descending && page != 3)
    reverse(rows.begin(), rows.end());
  scrollRow = selected = 0;
  redraw();
}
#include "session.hpp"
void chooseRow() {
  if (selected >= int(rows.size()))
    return;
  if (grouped()) {
    drillPage = page;
    drill = groupKey(library[rows[selected]]);
    filterRows();
    return;
  }
  if (page == 3)
    play(rows[selected]);
  else {
    lastRemoval.reset();
    queueList = library.subset(rows);
    play(selected);
  }
}
void toggle() {
  if (active) {
    player.pause(!player.paused);
    desktop::update(now().title, now().artist, !player.paused);
    if (player.paused) {
      KillTimer(win, 1);
      frames.stop(5);
    } else {
      SetTimer(win, 1, 200, nullptr);
      syncVector();
    }
  } else if (hasSong())
    play(current, resumeMs);
  else
    chooseRow();
  redraw();
}
W picker(bool picture = false) {
  vector<wchar_t> buf(32768);
  OPENFILENAME of{sizeof(of)};
  of.hwndOwner = win;
  of.lpstrFile = buf.data();
  of.nMaxFile = buf.size();
  of.lpstrFilter = L"Music\0*.mp3;*.m4a;*.aac;*.wav;*.flac;*.aif;*.aiff;*.ogg;*"
                   L".opus;*.alac;*.cue;*.m3u;*.m3u8\0All\0*.*\0";
  if (picture)
    of.lpstrFilter = L"Album artwork\0*.png;*.jpg;*.jpeg;*.bmp\0";
  of.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
  return GetOpenFileName(&of) ? buf.data() : L"";
}
void add(W path) {
  if (!path.empty()) {
    auto ext = lower(fs::path(path).extension().wstring());
    if (ext == L".m3u" || ext == L".m3u8" || ext == L".cue") {
      try {
        loadList(path);
      } catch (...) {
        MessageBox(win, L"Unable to read playlist or a referenced file",
                   L"Lilium", 0);
      }
      return;
    }
    if (excludedCount) {
      try {
        prefs.sql("DELETE FROM excluded WHERE path=?", {path});
        refreshExclusions();
      } catch (...) {
        notice = L"Could not restore this track.";
        redraw();
        return;
      }
    }
    catalog.enqueue(path);
    notice = L"Indexing music…";
    redraw();
  }
}
W importNotice;
bool folder(bool once) {
  ComPtr<IFileOpenDialog> dialog;
  if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL,
                              IID_PPV_ARGS(&dialog))))
    return false;
  if (FAILED(dialog->SetOptions(FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM |
                                FOS_PATHMUSTEXIST | FOS_NOCHANGEDIR)))
    return false;
  dialog->SetTitle(once ? L"Import a music folder" : L"Watch a music folder");
  dialog->SetOkButtonLabel(once ? L"Import folder" : L"Watch folder");
  ComPtr<IShellItem> item;
  PWSTR path;
  if (SUCCEEDED(dialog->Show(win)) && SUCCEEDED(dialog->GetResult(&item)) &&
      SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
    W selectedFolder(path);
    CoTaskMemFree(path);
    catalog.enqueue(std::move(selectedFolder), once);
    notice = L"Indexing music…";
    redraw();
    return true;
  }
  return false;
}
#include "panels.hpp"
struct Hit {
  RectF box;
  function<void(float)> fn;
  W name;
  long role = ROLE_SYSTEM_PUSHBUTTON;
  int parameterIndex = 0;
  int check = 0;
  Guide guide = Guide::None;
};
vector<Hit> hits;
int hot = -1;
#include "access.hpp"
void lily(Graphics &g, float x, float y, float size, Color ink) {
  auto state = g.Save();
  g.TranslateTransform(x, y);
  g.ScaleTransform(size / 100, size / 100);
  SolidBrush fill(ink);
  for (int sign : {1, -1}) {
    g.ScaleTransform(float(sign), 1.f);
    GraphicsPath path;
    path.AddBezier(0, 36, 1, -4, 24, -10, 43, -44);
    path.AddBezier(43, -44, 43, -1, 20, 24, 0, 36);
    g.FillPath(&fill, &path);
    GraphicsPath leaf;
    leaf.AddBezier(0, 40, 25, 29, 28, 12, 55, 13);
    leaf.AddBezier(55, 13, 39, 22, 36, 40, 0, 40);
    g.FillPath(&fill, &leaf);
    g.ScaleTransform(float(sign), 1.f);
  }
  GraphicsPath bud;
  bud.AddBezier(0, -52, -18, -22, 0, -11, 0, 6);
  bud.AddBezier(0, 6, 0, -11, 18, -22, 0, -52);
  g.FillPath(&fill, &bud);
  g.Restore(state);
}
W details(const Track &t) {
  W type = fs::path(t.path).extension().wstring();
  if (!type.empty())
    type.erase(0, 1);
  CharUpperBuff(type.data(), type.size());
  return (t.artist.empty() ? L"Unknown artist" : t.artist) + W(L"   ·   ") +
         (t.album.empty() ? type : t.album);
}
#include "rolling.hpp"
void transport(Graphics &g, float x, float y, bool playing, bool hover) {
  SolidBrush fill(opacity(displayed[PlayFace], hover ? 255 : 235)),
      ink(displayed[PlayGlyph]);
  float radius = 33 + playLift * 2;
  g.FillEllipse(&fill, x - radius, y - radius, 2 * radius, 2 * radius);
  if (playing) {
    for (float dx : {-9.f, 4.f})
      g.FillRectangle(&ink, x + dx, y - 11, 5.f, 22.f);
  } else {
    // Center the triangle by its centroid, independent of font metrics.
    PointF triangle[] = {{x - 7, y - 13}, {x + 14, y}, {x - 7, y + 13}};
    g.FillPolygon(&ink, triangle, 3);
  }
}
#include "tuning_view.hpp"
void paint(Graphics &g, float w, float h) {
  hits.clear();
  g.SetSmoothingMode(SmoothingModeAntiAlias);
  g.SetTextRenderingHint(TextRenderingHintAntiAlias);
  Color bg = surface(), ink = light ? Color(41, 31, 55) : Color(250, 247, 255),
        sub = light ? Color(92, 82, 108) : Color(176, 166, 194),
        accent = highlight(), white(255, 255, 255), soft = displayed[5];
  g.Clear(bg);
  float right = compact ? w : clamp(w * .44f, 370.f, 600.f), left = w - right,
        x = w - right / 2;
  LinearGradientBrush glow(PointF(left, 0), PointF(w, h), glowStart(),
                           glowEnd());
  g.FillRectangle(&glow, left, 0.f, right, h);
  auto label = [&](W str, float a, float b, float width, float size, Color c,
                   bool center = false, bool strong = false,
                   bool icon = false) {
    drawLabel(g, str, a, b, width, size, c, center, strong, icon);
  };
  auto hit = [&](float a, float b, float width, float height,
                 function<void()> fn) {
    RectF rect(a, b, width, height);
    if (int(hits.size()) == hot) {
      SolidBrush hover(opacity(
          a >= left ? displayed[ModeActive] : displayed[PanelHover], 32));
      g.FillRectangle(&hover, rect);
    }
    hits.push_back({rect, [fn](float) { fn(); }});
  };
  auto icon = [&](float a, float b, W glyph, float size, Color c,
                  function<void()> fn) {
    hit(a - 21, b - 21, 42, 42, fn);
    hits.back().name = glyph == L"\xE72B"   ? L"Back"
                       : glyph == L"\xE711" ? L"Close"
                       : glyph == L"\xE713" ? L"Settings"
                       : glyph == L"\xE8A7" ? L"Toggle compact player"
                       : glyph == L"\xE8B1"
                           ? (shuffleOn ? L"Shuffle on" : L"Shuffle off")
                           : (repeatMode == 2 ? L"Repeat song"
                              : repeatMode    ? L"Repeat queue"
                                              : L"Repeat off");
    label(glyph, a - 22, b, 44, size, c, true, false, true);
  };
  if (!compact && panel != View::Library) {
    auto entrance = g.Save();
    g.TranslateTransform(0.f, slide * easeRemaining());
    auto title = buildOptions();
    icon(36, 38, L"\xE72B", 18, accent, backPanel);
    double elapsed = verse::elapsed();
    bool leaving =
        panel == View::About && logoClicks >= 7 && elapsed < verse::fadeOut;
    label(leaving ? L"About" : title, 68, 38, left - 128, 24, ink, false, true);
    icon(left - 35, 38, L"\xE711", 15, sub, [] { openPanel(View::Library); });
    if (panel == View::About) {
      float center = left / 2;
      if (logoClicks < 7 || leaving) {
        float y = h * .34f;
        lily(g, center, y, 98, accent);
        hit(center - 60, y - 60, 120, 120, [] {
          if (logoClicks < 7 && ++logoClicks == 7)
            verse::begin();
          redraw();
        });
        hits.back().name = L"Lilium logo";
        label(L"Lilium", 0, y + 91, left, 31, ink, true, true);
        label(updates::current, 0, y + 126, left, 14, accent, true, true);
        label(L"Lilium was made for people who love music.", 0, y + 179, left,
              15, ink, true);
        label(L"A player can sound exceptional and run lightly", 0, y + 207,
              left, 15, sub, true);
        label(L"while staying beautiful and easy to use.", 0, y + 232, left, 15,
              sub, true);
        label(L"Free and open source   ·   GPL v3", 0, h - 44, left, 13, sub,
              true);
      } else {
        auto lines = germanPoem ? verse::german : verse::english;
        auto pageText = verse::layout(elapsed, germanPoem);
        if (verse::started) {
          verse::nextPaint =
              elapsed < verse::reveal ? 0 : verse::started + pageText.next;
          if (pageText.attribution >= 1)
            verse::finish();
        }
        label(left < 455   ? L"Eduard Mörike"
              : germanPoem ? L"Eduard Mörike   ·   Original"
                           : L"Eduard Mörike   ·   English adaptation",
              28, 82, left - 213, 13,
              mixColor(bg, accent, pageText.attribution));
        // Keep the touch targets larger than the visible language selector.
        auto pill = [&](float x, float width, float height, BYTE opacity) {
          Pen fill(Color(opacity, accent.GetR(), accent.GetG(), accent.GetB()),
                   height);
          fill.SetStartCap(LineCapRound);
          fill.SetEndCap(LineCapRound);
          g.DrawLine(&fill, x + height / 2, 82.f, x + width - height / 2, 82.f);
        };
        float selector = left - 180;
        pill(selector, 154, 28, 21);
        for (bool de : {true, false}) {
          float x = selector + 2 + (de ? 0 : 75);
          bool selected = de == germanPoem;
          if (selected || hot == int(hits.size()))
            pill(x, 75, 24, selected ? 42 : 20);
          label(de ? L"Deutsch" : L"English", x, 82, 75, 12,
                selected ? accent : sub, true, selected);
          W name = de ? L"German original" : L"English adaptation";
          if (selected)
            name += L", selected";
          hits.push_back({RectF(x, 65, 75, 34),
                          [de](float) {
                            germanPoem = de;
                            verse::finish();
                            redraw();
                          },
                          name});
        }
        float step = min(25.f, (h - 125) / 22),
              size = min({17.f, step * .79f, left * .033f});
        float width = min(left * .30f, (h - 117 - 14 * step) / 1.45f);
        moonLily(g, left - width - 10, h - width * 1.45f - 5, width, bg, accent,
             light);
        if (verse::started)
          hits.push_back({RectF(0, 100, left, h - 100),
                          [](float) {
                            verse::finish();
                            redraw();
                          },
                          L"Show full poem"});
        for (int i = 0; i < 23 && pageText.visible[i]; ++i) {
          float indent =
              germanPoem && (i == 1 || i == 3 || i == 22) ? 42.f : 0.f;
          label(W(lines[i], pageText.visible[i]), 28 + indent, 111 + i * step,
                left - 33 - indent, size, ink);
        }
      }
      if (verse::started && elapsed < verse::reveal) {
        float a = leaving ? motionEase(elapsed / verse::fadeOut)
                          : 1 - motionEase((elapsed - verse::fadeOut) /
                                           (verse::reveal - verse::fadeOut));
        SolidBrush veil(opacity(bg, BYTE(255 * a)));
        g.FillRectangle(&veil, 60.f, 10.f, left - 120, 52.f);
        g.FillRectangle(&veil, 0.f, 62.f, left, h - 62);
      }
    } else if (panel == View::Updates) {
      auto info = updates::copy();
      float mid = left / 2, y = clamp(h * .31f, 155.f, 245.f);
      for (int i = 0; i < 22; i++) {
        Pen wave(opacity(displayed[Ornament], 55), 1.f);
        g.DrawBezier(&wave, 22.f, y - 13 + i * 2, left * .38f, y + 120 - i * 6,
                     left * .6f, y - 105 + i * 7, left - 22, y + 15 - i * 2);
      }
      SolidBrush disk(bg);
      g.FillEllipse(&disk, mid - 58, y - 58, 116.f, 116.f);
      Pen outline(opacity(displayed[Ornament], 96), 1.5f);
      g.DrawEllipse(&outline, mid - 56, y - 56, 112.f, 112.f);
      lily(g, mid, y, 64, accent);
      label(info.title, 12, y + 101, left - 24, left < 450 ? 21 : 24, ink, true,
            true);
      label(info.detail, 10, y + 139, left - 20, left < 450 ? 13 : 15, sub,
            true);
      if (!info.button.empty()) {
        hit(mid - 115, y + 178, 230, 46, [] { updates::act(win, writing); });
        hits.back().name = info.button;
        Color fill = accent;
        Pen pill(fill, 44);
        pill.SetStartCap(LineCapRound);
        pill.SetEndCap(LineCapRound);
        g.DrawLine(&pill, mid - 92, y + 201, mid + 92, y + 201);
        label(info.button, mid - 115, y + 201, 230, 15, bg, true, true);
      }
      label(W(L"Installed   ·   Lilium ") + updates::current, 12, h - 78,
            left - 24, 13, sub, true);
      hit(mid - 115, h - 61, 230, 42, [] {
        ShellExecuteW(win, L"open",
                      L"https://github.com/Voccccc/Lilium/releases", nullptr,
                      nullptr, SW_SHOWNORMAL);
      });
      hits.back().name = L"View GitHub releases";
      label(L"View GitHub releases   ↗", mid - 115, h - 40, 230, 14, accent,
            true, true);
    } else if (panel ==
               View::Equalizer) { // Graphic equalizer shares its hit targets
                                  // with keyboard and MSAA navigation.
      const float margin = left < 460 ? 15 : 28, header = 99;
      for (int j = 0; j < 2; j++) {
        bool selected = effects.tuning.selected == (j == 0);
        W name = j ? L"Manual EQ" : L"Signature";
        float bx = margin + j * 110;
        hit(bx, header - 21, 108, 42, [j] {
          phones.show(Headphones::Home);
          auto &t = effects.tuning;
          if (t.selected != (j == 0))
            t.compare = false;
          t.selected = j == 0;
          if (t.selected)
            phones.glide();
          hot = keyboard = -1;
          applyTone();
        });
        hits.back().name = name;
        label(name, bx, header, 108, 16, selected ? accent : sub, true,
              selected);
        if (selected) {
          Pen bar(accent, 2);
          g.DrawLine(&bar, bx + 9, header + 19, bx + 99, header + 19);
        }
      }
      if (effects.tuning.selected)
        tuningView(g, left, h, ink, sub, accent, hit, label);
      else {
        if (pure)
          label(L"Pure bypasses all EQ", left - 228, 40, 155, 13, sub, true);
        auto toggleEq = []() {
          effects.graphic = !effects.graphic;
          applyTone();
        };
        hit(left - margin - 55, header - 21, 60, 42, toggleEq);
        hits.back().name = effects.graphic ? L"Equalizer on" : L"Equalizer off";
        Pen rail(effects.graphic ? accent : sub, 22);
        rail.SetStartCap(LineCapRound);
        rail.SetEndCap(LineCapRound);
        g.DrawLine(&rail, left - margin - 35, header, left - margin - 15,
                   header);
        SolidBrush thumb(effects.graphic && !light ? bg : white);
        g.FillEllipse(&thumb, left - margin - (effects.graphic ? 23 : 43),
                      header - 8, 16.f, 16.f);
        float cell = (left - 2 * margin) / 4;
        for (int k = 0; k < 4; k++) {
          float a = margin + cell * k;
          bool currentPreset = effects.bands == profiles[k];
          hit(a, 133, cell, 38, [k] {
            presetSlide.select(k, secondsNow(), motionAllowed());
            applyTone();
          });
          hits.back().name = profileNames[k];
          if (currentPreset) {
            SolidBrush activeBrush(opacity(displayed[Ornament], 42));
            g.FillRectangle(&activeBrush, a, 133.f, cell, 38.f);
          }
          label(profileNames[k], a, 152, cell, 14, currentPreset ? accent : sub,
                true, currentPreset);
        }
        float top = 225, bottom = h - 143, plotStart = margin + 29,
              step = (left - plotStart - margin) / 10;
        Pen grid(opacity(displayed[GridLine], 42), 1),
            zero(opacity(displayed[GridLine], 125), 1);
        for (int d = -12; d <= 12; d += 6) {
          float y = top + (bottom - top) * (12 - d) / 24;
          g.DrawLine(d ? &grid : &zero, plotStart, y, left - margin, y);
          label((d > 0 ? L"+" : L"") + to_wstring(d), margin - 5, y, 30, 11,
                sub, true);
        }
        label(L"dB", margin - 5, top - 26, 30, 11, sub, true);
        auto shownBands = presetSlide.values(secondsNow());
        for (int k = 0; k < 10; k++) {
          float center = plotStart + step * (k + .5f), v = effects.bands[k],
                y = top + (bottom - top) * (12 - shownBands[k]) / 24;
          Color tone = effects.graphic ? accent : sub;
          Pen base(opacity(displayed[GridLine], 75), 3), level(tone, 3);
          g.DrawLine(&base, center, top, center, bottom);
          g.DrawLine(&level, center, (top + bottom) / 2, center, y);
          W val = (v > 0 ? W(L"+") : W()) + to_wstring(int(v));
          label(val, center - step / 2, top - 26, step, 12, v ? tone : sub,
                true, true);
          label(bandLabels[k], center - step / 2, bottom + 25, step,
                left < 430 ? 11 : 13, ink, true);
          SolidBrush knob(tone), notch(bg);
          g.FillRectangle(&knob, center - 10, y - 6, 20.f, 12.f);
          g.FillRectangle(&notch, center - 7, y - .7f, 14.f, 1.4f);
          hits.push_back(
              {RectF(center - step / 2, top - 8, step, bottom - top + 16),
               [k](float f) {
                 adjust(k + 10, f);
                 applyTone();
               },
               W(bandLabels[k]) + L" Hz " + val + L" dB", ROLE_SYSTEM_SLIDER,
               10 + k});
        }
        label(L"Hz", margin - 5, bottom + 25, 30, 11, sub, true);
        label(L"Bass", plotStart, bottom + 54, step * 3, 12, sub, true);
        label(L"Midrange", plotStart + step * 3, bottom + 54, step * 4, 12, sub,
              true);
        label(L"Treble", plotStart + step * 7, bottom + 54, step * 3, 12, sub,
              true);
        g.DrawLine(&grid, margin, h - 62, left - margin, h - 62);
        hit(margin, h - 58, left - 2 * margin, 54,
            [] { openPanel(View::Parametric); });
        hits.back().name = L"Advanced parametric equalizer";
        label(L"Advanced", margin, h - 32, 100, 14, ink, false, true);
        label(effects.eq ? L"Parametric EQ on   ›" : L"Parametric EQ   ›",
              left - margin - 172, h - 32, 172, 14, accent, true);
      }
    } else {
      bool sound = panel == View::Sound || panel == View::Parametric;
      bool shortPanel = sound && h < 590;
      float start = shortPanel ? 106 : sound ? 151 : 84;
      if (sound) {
        if (!shortPanel || !pure)
          signature.paint(g, left, shortPanel);
        if (!shortPanel || pure)
          label(pure ? L"Pure bypasses these settings. Your choices are saved."
                     : L"Shape the sound to suit your music.",
                27, shortPanel ? 85 : 131, left - 54, 13, pure ? accent : sub);
      }
      int count = entries.size();
      float rowHeight =
          clamp((h - start - 20) / max(count, 1),
                sound || panel == View::Settings ? 54.f : 59.f, 80.f);
      int expanded = -1;
      if (sound && disclosure.selected != Guide::None)
        for (int i = 0; i < count; ++i)
          if (entries[i].guide == disclosure.selected)
            expanded = i;
      float extra = expanded < 0
                        ? 0.f
                        : explanationBlock(g, disclosure.selected, left, 0, ink,
                                           sub, 1, false);
      int capacity = max(1, int((h - start - 10) / rowHeight));
      int withNote = max(1, int((h - start - 10 - extra) / rowHeight));
      // Preserve the row's position unless more room is needed for its note.
      if (expanded >= 0 && disclosure.reveal) {
        panelTop = clamp(panelTop, max(0, expanded - withNote + 1), expanded);
        disclosure.reveal = false;
      }
      const int lastTop =
          min(count - withNote, max(count - capacity, expanded + 1));
      panelTop = clamp(panelTop, 0, max(0, lastTop));
      panelVisible = capacity;
      if (expanded >= panelTop && expanded < panelTop + capacity)
        panelVisible = max(withNote, expanded - panelTop);
      float openFraction = disclosure.progress();
      float shift = 0;
      Pen line(opacity(displayed[GridLine], 35));
      for (int j = 0; j < panelVisible && j + panelTop < count; ++j) {
        int i = j + panelTop;
        auto &o = entries[i];
        float top = start + j * rowHeight + shift, mid = top + rowHeight / 2;
        g.DrawLine(&line, 28.f, top, left - 28, top);
        bool slider = (panel == View::Parametric && i >= 1 && i <= 3) ||
                      (panel == View::Sound && effects.depth && i == 3);
        int id = panel == View::Sound ? 5 : i;
        if (o.action)
          hit(14, top, slider ? left * .49f : left - 28, rowHeight,
              [i] { invokeOption(i); });
        if (o.action)
          hits.back().name = o.name + L" " + o.detail +
                             (o.value == 1   ? L" On"
                              : o.value == 0 ? L" Off"
                                             : L"");
        if (o.action && o.value >= 0) {
          hits.back().role = ROLE_SYSTEM_CHECKBUTTON;
          hits.back().check = o.value;
        }
        if (i == panelFocus) {
          Pen focus(accent, 2);
          g.DrawLine(&focus, 18.f, mid - 16, 18.f, mid + 16);
        }
        float room = left - (o.value == -2            ? 56
                             : o.guide != Guide::None ? 155
                                                      : 117);
        if (slider)
          room = left * .5f - 30;
        label(o.name, 30, o.detail.empty() ? mid : mid - 11, room,
              o.value == -2 ? 14 : 17, ink, false, o.value != -2);
        label(o.detail, 30, mid + 13, room, 13, sub);
        if (o.guide != Guide::None) {
          auto type = o.guide;
          bool open = expanded == i;
          float cx = left - 103;
          bool hover = hot == int(hits.size());
          Color tone = open || hover ? accent : mixColor(sub, bg, .2f);
          if (open || hover) {
            SolidBrush shade(opacity(accent, open ? 29 : 17));
            g.FillEllipse(&shade, cx - 13, mid - 13, 26.f, 26.f);
          }
          Pen edge(tone, 1.28f);
          SolidBrush dot(tone);
          g.DrawEllipse(&edge, cx - 7.75f, mid - 7.75f, 15.5f, 15.5f);
          g.FillEllipse(&dot, cx - 1, mid - 4.25f, 2.f, 2.f);
          g.DrawLine(&edge, cx, mid - .5f, cx, mid + 4);
          hits.push_back(
              {RectF(cx - 18, mid - 18, 36, 36),
               [type](float) {
                 disclosure.toggle(type);
                 hot = keyboard = panelFocus = -1;
                 redraw();
               },
               W(open ? L"Hide information about " : L"About ") + o.name,
               ROLE_SYSTEM_PUSHBUTTON, 0, 0, type});
          if (open) {
            shift = extra * openFraction;
            auto clip = g.Save();
            g.SetClip(RectF(24, top + rowHeight, left - 48, shift),
                      CombineModeIntersect);
            explanationBlock(g, type, left, top + rowHeight, ink, sub,
                             openFraction, true);
            g.Restore(clip);
          }
        }
        if (slider) {
          float a = left * .55f, len = left - a - 37, f = normalized(id);
          Pen base(opacity(displayed[GridLine], 80), 3.f),
              progress(accent, 3.f);
          g.DrawLine(&base, a, mid, a + len, mid);
          g.DrawLine(&progress, a, mid, a + len * f, mid);
          SolidBrush dot(accent);
          g.FillEllipse(&dot, a + len * f - 6, mid - 6, 12.f, 12.f);
          hits.push_back({RectF(a, mid - 18, len, 36),
                          [id](float f) {
                            adjust(id, f);
                            applyTone();
                            redraw();
                          },
                          o.name, ROLE_SYSTEM_SLIDER, id});
        } else if (o.value >= 0) {
          Color c = o.value ? accent : displayed[MutedSwitch];
          Pen rail(c, 22);
          rail.SetStartCap(LineCapRound);
          rail.SetEndCap(LineCapRound);
          g.DrawLine(&rail, left - 61, mid, left - 41, mid);
          SolidBrush knob(o.value && !light ? bg : white);
          float t =
              i == animating
                  ? min(1.f, float((secondsNow() * 1000 - switched) / 135.f))
                  : 1.f;
          t = t * t * (3 - 2 * t);
          g.FillEllipse(&knob, left - 69 + 20 * (o.value ? t : 1 - t), mid - 8,
                        16.f, 16.f);
        } else if (o.value == -1)
          label(L"\xE76C", left - 64, mid, 34, 14, sub, true, false, true);
      }
      if (count > panelVisible) {
        Pen indicator(accent, 3);
        g.DrawLine(&indicator, left - 7, start + (h - start) * panelTop / count,
                   left - 7,
                   start + (h - start) * min(count, panelTop + panelVisible) /
                               count);
      }
    }
    g.Restore(entrance);
  } else if (!compact) {
    lily(g, 42, 37, 31, accent);
    bool librarySelect =
        page != 3 && !rows.empty() && !picking.editing() && !libraryUndo;
    float reserve = librarySelect ? 76.f : 0.f;
    if (librarySelect) {
      hit(left - 222, 14, 72, 44, [] {
        picking.begin(0);
        redraw();
      });
      hits.back().name = L"Select";
      label(L"Select", left - 222, 36, 72, 14, accent, true, true);
    }
    if (drill) {
      hit(64, 12, left - 218 - reserve, 50, [] {
        drill.reset();
        filterRows();
      });
      hits.back().name = L"Back to results";
      label(L"‹  " + (drill->empty() ? W(L"Unknown") : *drill), 68, 36,
            left - 222 - reserve, 18, ink, false, true);
    } else
      label(L"Lilium", 68, 36, 145, 25, ink, false, true);
    hit(left - 146, 14, 126, 44, [] { openPanel(View::Import); });
    hits.back().name = L"Add music";
    label(L"＋  Add music", left - 146, 36, 126, 15, accent, true, true);
    W tabs[] = {L"Tracks", L"Albums", L"Artists", L"Queue", L"Playlists"};
    for (int i = 0; i < 5; i++) {
      float a = 24 + i * (left - 48) / 5;
      hit(a, 74, (left - 48) / 5, 42, [i] {
        if (i == 4) {
          openPanel(View::Playlists);
          return;
        }
        drill.reset();
        startMotion(0);
        page = i;
        filterRows();
      });
      hits.back().name = tabs[i];
      label(tabs[i], a, 94, (left - 48) / 5, left < 460 ? 13 : 15,
            i == page ? accent : sub, true, i == page);
      if (i == page) {
        SolidBrush mark(accent);
        g.FillRectangle(
            &mark,
            a + 14 + (tabFrom - page) * easeRemaining() * (left - 48) / 5,
            114.f, (left - 48) / 5 - 28, 2.f);
      }
    }
    label(L"\xE721", 26, 148, 32, 17, sub, true, false, true);
    if (page != 3)
      hit(left - 112, 129, 96, 36, [] {
        descending = !descending;
        filterRows();
      });
    if (page != 3)
      hits.back().name = L"Reverse sorting";
    label(to_wstring(page == 3 ? picking.matches : rows.size()) +
              (grouped() ? (page == 1 ? L" album" : L" artist") : L" track") +
              ((page == 3 ? picking.matches : rows.size()) == 1 ? L"" : L"s") +
              (page == 3    ? L""
               : descending ? L" ↓"
                            : L" ↑"),
          left - 112, 148, 96, 13, sub, true);
    Pen line(opacity(displayed[GridLine], 45));
    g.DrawLine(&line, 26.f, 170.f, left - 26, 170.f);
    float rowTop = 181;
    if (page == 3 ? (queueList.size() || lastRemoval)
                  : (picking.editing() || libraryUndo)) {
      auto action = [&](float x, float y, float width, W text,
                        function<void()> fn, bool filled = false) {
        bool hover = hot == int(hits.size());
        if (filled || hover) {
          Pen bgPen(Color(filled ? 43 : 23, accent.GetR(), accent.GetG(),
                          accent.GetB()),
                    28);
          bgPen.SetStartCap(LineCapRound);
          bgPen.SetEndCap(LineCapRound);
          g.DrawLine(&bgPen, x + 14, y, x + width - 14, y);
        }
        label(text, x, y, width, 13, accent, true, true);
        hits.push_back(
            {RectF(x, y - 17, width, 34), [fn](float) { fn(); }, text});
      };
      float y = 195;
      if (!rows.empty()) {
        if (page == 3) {
          const wchar_t *views[] = {L"By track", L"By album", L"By artist"};
          for (int m = 0; m < 3; ++m) {
            float x = 20 + 68 * m;
            auto switchView = [m] {
              if (m || picking.editing())
                picking.begin(m);
              filterRows(true);
            };
            if (picking.mode == m)
              action(x, y, 68, views[m], switchView, true);
            else {
              hit(x, y - 17, 68, 34, switchView);
              hits.back().name = views[m];
              label(views[m], x, y, 68, 13, sub, true);
            }
          }
        }
        action(left - 90, y, 70, picking.editing() ? L"Done" : L"Select", [] {
          if (picking.editing())
            filterRows();
          else {
            picking.begin(0);
            redraw();
          }
        });
      }
      if (page != 3)
        label(picking.editing() ? L"Remove from library"
                                : L"Removed from library",
              26, y, left - 190, 13, sub);
      if ((page == 3 ? lastRemoval.has_value() : libraryUndo) &&
          !picking.editing())
        action(left - (rows.empty() ? 90 : 157), y, 64, L"Undo", undoSelection);
      rowTop = 218;
      if (picking.editing()) {
        bool all = picking.count == picking.matches;
        action(20, 237, 82, all ? L"Clear" : L"Select all",
               [all] { picking.all(!all); });
        label(to_wstring(picking.count) + (picking.count == 1
                                               ? L" track selected"
                                               : L" tracks selected"),
              105, 237, left - 223, 13, ink, true);
        if (picking.count)
          action(left - 112, 237, 92, L"Remove", removeSelection, true);
        else
          label(L"Remove", left - 112, 237, 92, 13, sub, true);
        rowTop = 260;
      }
    }
    visible = max(1, int((h - rowTop + 1) / 62));
    scrollRow = clamp(scrollRow, 0, max(0, int(rows.size()) - visible));
    if (rows.empty()) {
      lily(g, left / 2, h * .49f, 58, accent);
      label(query.empty() ? (page == 3 ? L"Your queue is empty"
                                       : L"Your music belongs here")
                          : L"No matching tracks",
            0, h * .49f + 64, left, 22, ink, true);
      label(page == 3 ? (query.empty() ? L"Press Q on a library track to add it"
                                       : L"Try a different search")
                      : L"Drop files here or choose Add music",
            0, h * .49f + 99, left, 15, sub, true);
    }
    for (int j = 0; j < visible && j + scrollRow < int(rows.size()); j++) {
      int i = j + scrollRow;
      auto t = source()[rows[i]];
      float y = rowTop + 62 * j;
      bool editing = picking.editing();
      bool batch = editing && picking.mode;
      int state = editing ? picking.checked(rows[i]) : 0;
      bool playing =
          current >= 0 && (page == 3 ? !batch && rows[i] == current
                                     : t.path == queueList.path(current));
      if (editing ? state != 0 : selected == i) {
        SolidBrush hi(Color(28, accent.GetR(), accent.GetG(), accent.GetB()));
        g.FillRectangle(&hi, 0.f, y, left, 61.f);
      }
      float removeSpace = page == 3 && !editing ? 46.f : 0.f;
      hit(0, y, left - removeSpace, 61, [i] {
        if ((picking.editing() || (GetKeyState(VK_CONTROL) & 0x8000) ||
             (GetKeyState(VK_SHIFT) & 0x8000))) {
          if (!picking.editing()) {
            picking.begin(0);
            picking.anchor = selected;
          }
          picking.select(i, (GetKeyState(VK_SHIFT) & 0x8000) != 0);
        } else {
          selected = i;
          redraw();
        }
      });
      hits.back().role =
          editing ? ROLE_SYSTEM_CHECKBUTTON : ROLE_SYSTEM_LISTITEM;
      hits.back().parameterIndex = i;
      W name = batch       ? (picking.mode == 1 ? t.album : t.artist)
               : grouped() ? groupKey(t)
                           : t.title;
      if (name.empty() && (batch || grouped()))
        name = (batch ? picking.mode : page) == 1 ? L"Unknown album"
                                                  : L"Unknown artist";
      W detail =
          batch || grouped()
              ? to_wstring(groups[rows[i]].size()) +
                    (groups[rows[i]].size() == 1 ? L" track" : L" tracks")
              : details(t);
      hits.back().name = name + L" " + detail;
      if (editing) {
        if (i == selected) {
          Pen focus(accent, 2.f);
          g.DrawLine(&focus, 3.f, y + 14, 3.f, y + 47);
        }
        hits.back().check = state;
        Pen outline(state ? accent : sub, 1.5f);
        g.DrawEllipse(&outline, 25.f, y + 21, 18.f, 18.f);
        if (state) {
          SolidBrush fill(accent);
          g.FillEllipse(&fill, 25.f, y + 21, 18.f, 18.f);
          Pen tick(bg, 2);
          if (state == 1) {
            PointF check[] = {{29, y + 30}, {33, y + 34}, {39, y + 26}};
            g.DrawLines(&tick, check, 3);
          } else
            g.DrawLine(&tick, 29.f, y + 30, 39.f, y + 30);
        }
      } else
        label(playing ? L"♫" : to_wstring(i + 1), 12, y + 30, 45, 14,
              playing ? accent : sub, true);
      label(name, 65, y + 19, left - 143 - removeSpace, 16,
            playing ? accent : ink, false, true);
      label(detail, 65, y + 42, left - 143 - removeSpace, 13, sub);
      if (!batch && !(editing && grouped()))
        label(grouped() ? L"›" : stamp(t.duration), left - 78 - removeSpace,
              y + 30, 65, 13, sub, true);
      if (removeSpace) {
        float x = left - 28;
        bool hover = hot == int(hits.size());
        if (hover) {
          SolidBrush fill(
              Color(38, accent.GetR(), accent.GetG(), accent.GetB()));
          g.FillEllipse(&fill, x - 14, y + 16, 28.f, 28.f);
        }
        Pen cross(hover ? accent : sub, 1.5f);
        g.DrawLine(&cross, x - 4, y + 26, x + 4, y + 34);
        g.DrawLine(&cross, x - 4, y + 34, x + 4, y + 26);
        hits.push_back({RectF(x - 18, y + 12, 36, 36),
                        [i](float) {
                          if (page != 3 || picking.editing() ||
                              i >= int(rows.size()))
                            return;
                          selected = i;
                          queueEdit(2);
                        },
                        L"Remove from queue: " + name});
      }
    }
  }
  white = displayed[4];
  label(L"N O W   P L A Y I N G", left + 50, 33, right - 100, 12, soft, true,
        true);
  icon(w - 33, 33, L"\xE713", 19, white, settings);
  icon(left + 33, 33, L"\xE8A7", 17, white, [] {
    openPanel(View::Library);
    compact = !compact;
    SetWindowPos(win, nullptr, 0, 0, (compact ? 410 : 1060) * dpi,
                 (compact ? 650 : 740) * dpi, SWP_NOMOVE | SWP_NOZORDER);
  });
  float side = min(right - 88, h - 319), top = 66 + (h - 319 - side) * .4f;
  RectF art(x - side / 2, top, side, side);
  for (int i = 12; i > 0; i--) {
    SolidBrush shadow(Color(5, 6, 0, 19));
    g.FillRectangle(&shadow, art.X - i, art.Y - i + 6, side + 2 * i,
                    side + 2 * i);
  }
  if (cover)
    g.DrawImage(cover.get(), art);
  else {
    const int pixels = clamp(int(ceilf(side * dpi)), 360, 1024);
    if (!fallback || int(fallback->GetWidth()) != pixels) {
      fallback = make_unique<Bitmap>(pixels, pixels);
      Graphics canvas(fallback.get());
      canvas.SetSmoothingMode(SmoothingModeAntiAlias);
      canvas.ScaleTransform(pixels / 360.f, pixels / 360.f);
      LinearGradientBrush sky(PointF(-1, -1), PointF(361, 361),
                              Color(218, 162, 241), Color(48, 15, 102));
      canvas.FillRectangle(&sky, 0, 0, 360, 360);
      for (int i = 0; i < 155; i++) {
        Pen wave(Color(65, 231, 187, 255), .72f);
        canvas.DrawBezier(&wave, -10.f, 155.f + i * .9f, 140.f,
                          320.f - i * 1.35f, 260.f, 330.f + i, 375.f,
                          60.f + i * 1.25f);
      }
      lily(canvas, 180, 157, 90, white);
    }
    g.DrawImage(fallback.get(), art);
  }
  auto song = now();
  rolling.draw(g, w, h);
  auto bar = [&](float a, float y, float len, float value,
                 function<void(float)> fn) {
    float end = a + len * clamp(value, 0.f, 1.f);
    rail(g, a, end, y, len, y == h - 145);
    hits.push_back({RectF(a, y - 10, len, 20), fn,
                    L"Seek " + stamp(player.position), ROLE_SYSTEM_SLIDER});
  };
  float y = h - 145;
  bar(left + 40, y, right - 80,
      dragKind == 0   ? dragFraction
      : song.duration ? float(player.position) / song.duration
                      : 0,
      [](float f) { play(current, now().duration * f); });
  label(stamp(dragKind == 0 ? int(dragFraction * song.duration)
                            : player.position.load()),
        left + 39, y + 19, 60, 12, soft);
  label(stamp(song.duration), w - 84, y + 19, 55, 12, soft, true);
  y = h - 86;
  playIndex = int(hits.size());
  transport(g, x, y, active && !player.paused, hot == int(hits.size()));
  hits.push_back({RectF(x - 33, y - 33, 66, 66), [](float) { toggle(); }});
  hits.back().name = active && !player.paused ? L"Pause" : L"Play";
  for (int direction : {-1, 1}) {
    float center = x + direction * 79;
    hit(center - 22, y - 22, 44, 44, [direction] { nextSong(direction); });
    hits.back().name = direction == 1 ? L"Next track" : L"Previous track";
    SolidBrush ink(white);
    PointF tri[] = {{center - 8 * direction, y - 9},
                    {center + 5 * direction, y},
                    {center - 8 * direction, y + 9}};
    g.FillPolygon(&ink, tri, 3);
    g.FillRectangle(&ink, center + (direction == 1 ? 5.f : -8.f), y - 9, 3.f,
                    18.f);
  }
  icon(x - 144, y, L"\xE8B1", 18,
       shuffleOn ? displayed[ModeActive] : displayed[ModeIdle], [] {
         shuffleOn = !shuffleOn;
         if (active)
           play(current, player.position);
         redraw();
       });
  icon(x + 144, y, repeatMode == 2 ? L"\xE8ED" : L"\xE8EE", 18,
       repeatMode ? displayed[ModeActive] : displayed[ModeIdle], [] {
         repeatMode = (repeatMode + 1) % 3;
         if (active)
           play(current, player.position);
         redraw();
       });
  // Shape also distinguishes enabled modes on low-saturation artwork.
  SolidBrush indicator(displayed[ModeActive]);
  if (shuffleOn)
    g.FillEllipse(&indicator, x - 146, y + 14, 4.f, 4.f);
  if (repeatMode)
    g.FillEllipse(&indicator, x + 142, y + 14, 4.f, 4.f);
  // Separate navigation from level adjustment with a divider and independent
  // targets.
  float split = left + right * .39f, base = h - 27;
  Pen divider(opacity(displayed[PlaybackDetail], 65), 1);
  g.DrawLine(&divider, split, base - 14, split, base + 14);
  float nav = left + (split - left) / 2;
  hit(nav - 60, base - 18, 120, 36, [] { openPanel(View::Sound); });
  hits.back().name = L"Lilium Acoustics";
  Color activeColor = panel == View::Sound || panel == View::Equalizer ||
                              panel == View::Parametric
                          ? displayed[ModeActive]
                          : white;
  for (int i = 0; i < 5; i++) {
    float half[] = {3, 6, 9, 5, 3};
    Pen level(activeColor, 1.8f);
    g.DrawLine(&level, nav - 48 + i * 4, base - half[i], nav - 48 + i * 4,
               base + half[i]);
  }
  label(L"Acoustics", nav - 26, base, 84, 14, activeColor, true, true);
  if (pure) {
    label(L"Pure   ·   Fixed volume", split + 6, base, w - split - 12, 13,
          white, true, true);
    hit(split + 6, base - 18, w - split - 12, 36,
        [] { openPanel(View::Path); });
    hits.back().name = L"Signal path. Pure, fixed volume";
  } else {
    float start = split + 24, end = w - 30, level = end - start;
    label(L"Volume", start, base - 9, 80, 13, white, false, true);
    label(to_wstring(player.volume.load()) + L"%", end - 45, base - 9, 52, 12,
          soft, true);
    bar(start, base + 9, level, player.volume / 100.f, [](float f) {
      player.volume = int(f * 100);
      redraw();
    });
    hits.back().parameterIndex = 4;
    hits.back().name = L"Volume " + to_wstring(player.volume.load()) + L"%";
  }
  if (prompt.open) {
    hits.clear();
    playIndex = -2;
    SolidBrush veil(Color(132, 9, 6, 18));
    g.FillRectangle(&veil, 0.f, 0.f, w, h);
    float width = min(454.f, w - 40), x = (w - width) / 2, y = (h - 268) / 2;
    auto roundBox = [&](float a, float b, float width, float height, float rad,
                        Color color) {
      GraphicsPath path;
      float d = 2 * rad;
      path.AddArc(a, b, d, d, 180, 90);
      path.AddArc(a + width - d, b, d, d, 270, 90);
      path.AddArc(a + width - d, b + height - d, d, d, 0, 90);
      path.AddArc(a, b + height - d, d, d, 90, 90);
      path.CloseFigure();
      SolidBrush brush(color);
      g.FillPath(&brush, &path);
    };
    roundBox(x, y + 6, width, 268, 21, Color(46, 0, 0, 0));
    roundBox(x, y, width, 268, 21,
             light ? Color(255, 255, 255)
                   : mixColor(bg, Color(255, 255, 255), .055f));
    lily(g, x + 37, y + 32, 21, accent);
    label(L"Music library", x + 55, y + 32, width - 80, 13, accent, false,
          true);
    W quantity = picking.count == 1 ? L"this track"
                                    : to_wstring(picking.count) + L" tracks";
    label(L"Remove " + quantity + L" from your library?", x + 24, y + 73,
          width - 48, 19, ink, false, true);
    label(L"Your music files will stay on disk.", x + 24, y + 102, width - 48,
          14, sub);
    if (prompt.matches) {
      bool hover = hot == int(hits.size());
      Color wash = mixColor(bg, accent, hover ? .19f : .10f);
      roundBox(x + 24, y + 128, width - 48, 44, 11, wash);
      roundBox(x + 38, y + 141, 18, 18, 5, prompt.alsoQueue ? accent : sub);
      if (!prompt.alsoQueue)
        roundBox(x + 39.5f, y + 142.5f, 15, 15, 3.5f, wash);
      else {
        Pen tick(bg, 2);
        PointF pts[] = {
            {x + 42, y + 150}, {x + 46, y + 154}, {x + 52, y + 146}};
        g.DrawLines(&tick, pts, 3);
      }
      W option = L"Also remove from queue";
      label(option, x + 65, y + 150, width - 190, 14, ink, false, true);
      label(to_wstring(prompt.matches) +
                (prompt.matches == 1 ? L" match" : L" matches"),
            x + width - 140, y + 150, 104, 13, sub, true);
      hits.push_back({RectF(x + 24, y + 128, width - 48, 44),
                      [](float) {
                        prompt.alsoQueue = !prompt.alsoQueue;
                        redraw();
                      },
                      option, ROLE_SYSTEM_CHECKBUTTON, 0,
                      int(prompt.alsoQueue)});
      if (prompt.alsoQueue && active && current >= 0 && prompt.queued[current])
        label(L"The current track will finish playing.", x + 25, y + 190,
              width - 50, 13, accent);
    } else
      label(L"None of these tracks are in the queue.", x + 24, y + 155,
            width - 48, 14, sub);
    auto button = [&](float a, W text, bool primary, void (*fn)()) {
      bool hover = hot == int(hits.size());
      roundBox(a, y + 210, 104, 38, 19,
               primary ? (hover ? mixColor(accent, ink, .15f) : accent)
                       : mixColor(bg, accent, hover ? .20f : .09f));
      label(text, a, y + 229, 104, 14, primary ? bg : ink, true, true);
      hits.push_back({RectF(a, y + 210, 104, 38),
                      [fn](float) {
                        keyboard = hot = -1;
                        fn();
                      },
                      text});
    };
    button(x + width - 240, L"Cancel", false, dismissPrompt);
    button(x + width - 126, L"Remove", true, confirmLibraryRemoval);
  }
  if (keyboard >= 0 && keyboard < int(hits.size())) {
    Pen focus(accent, 2);
    auto b = hits[keyboard].box;
    b.Inflate(-2, -2);
    g.DrawRectangle(&focus, b);
  }
}
// Only the clock and scrubber change between playback events.
void progress(Graphics &g, float w, float h) {
  float right = compact ? w : clamp(w * .44f, 370.f, 600.f), left = w - right,
        y = h - 145;
  g.SetSmoothingMode(SmoothingModeAntiAlias);
  g.SetTextRenderingHint(TextRenderingHintAntiAlias);
  LinearGradientBrush glow(PointF(left, 0), PointF(w, h), glowStart(),
                           glowEnd());
  // The enlarged play button starts at y + 24 between the two clocks.
  // Clear only the waveform and the separate time labels.
  g.FillRectangle(&glow, left + 24, y - 14, right - 48, 28.f);
  g.FillRectangle(&glow, left + 35, y + 7, 68.f, 25.f);
  g.FillRectangle(&glow, w - 88, y + 7, 63.f, 25.f);
  int length = finishing     ? finishing->duration
               : current < 0 ? 0
                             : queueList.records[current].duration;
  float start = left + 40,
        end =
            start +
            (right - 80) *
                (length ? clamp(float(player.position) / length, 0.f, 1.f) : 0);
  rail(g, start, end, y, right - 80, true);
  drawLabel(g, stamp(player.position), left + 39, y + 19, 60, 12, displayed[5]);
  drawLabel(g, stamp(length), w - 84, y + 19, 55, 12, displayed[5], true);
}
// Exercise the same controls used by mouse and keyboard.
bool verifyQueue() {
  page = 3;
  compact = false;
  panel = View::Library;
  queueList.push_back({L"one", L"One", L"A", L"First"});
  queueList.push_back({L"two", L"Two", L"B", L"Second"});
  queueList.push_back(queueList[0]);
  queueList.push_back({L"three", L"Three", L"A", L"Third"});
  queueList.push_back({L"four", L"Four", L"A", L"First"});
  current = firstTrack = 1;
  resumeMs = player.position = 1200;
  filterRows();
  auto click = [](W name) {
    Bitmap frame(790, 560);
    {
      Graphics g(&frame);
      paint(g, 790, 560);
    }
    auto it = find_if(hits.begin(), hits.end(),
                      [&](const Hit &h) { return h.name == name; });
    if (it == hits.end())
      return false;
    focusControl(int(it - hits.begin()), true);
    return true;
  };
  if (!click(L"Select") || !click(L"One A   ·   First") ||
      !click(L"By album") || picking.checked(0) != 2 ||
      !click(L"First 3 tracks") || picking.count != 3 || !click(L"By artist") ||
      picking.checked(0) != 2 || !click(L"A 4 tracks") || !click(L"Remove") ||
      queueList.size() != 1 || current != 0 || now().path != L"two" ||
      !click(L"Undo") || queueList.size() != 5 || current != 1 ||
      queueList.path(2) != L"one")
    return false;
  if (!click(L"Remove from queue: One"))
    return false;
  if (current != 0 || queueList.size() != 4 || queueList.path(1) != L"one")
    return false;
  undoRemoval();
  picking.select(1);
  picking.select(3, true);
  if (picking.count != 3)
    return false;
  filterRows();
  query = L"first";
  filterRows();
  picking.all(true);
  SendMessage(win, WM_KEYDOWN, VK_DELETE, 0);
  if (queueList.size() != 2 || queueList.path(1) != L"three" || current != 0)
    return false;
  query.clear();
  filterRows();
  undoRemoval();
  picking.all(true);
  removeMarked();
  if (queueList.size() || current != -1 || !click(L"Undo"))
    return false;
  if (current != 1 || resumeMs != 1200 || queueList.size() != 5 || lastRemoval)
    return false;
  prefs.open(L":memory:");
  catalog.start(win, L":memory:");
  restore();
  for (int i : {0, 1, 3, 4}) {
    auto t = queueList[i];
    catalog.db.sql("INSERT INTO songs VALUES(?,?,?,?,10000,1)",
                   {t.path, t.title, t.artist, t.album});
  }
  page = 1;
  reload();
  if (!click(L"Select") || !click(L"First 2 tracks") || picking.count != 2 ||
      !click(L"Remove") || !prompt.open || prompt.alsoQueue ||
      !click(L"Cancel") || library.size() != 4 || !click(L"Remove") ||
      !click(L"Remove"))
    return false;
  reload();
  if (library.size() != 2 || queueList.size() != 5 || current != 1 ||
      !click(L"Undo") || library.size() != 4)
    return false;
  page = 2;
  filterRows();
  picking.select(0);
  if (picking.count != 3)
    return false;
  removeSelection();
  confirmLibraryRemoval();
  page = 0;
  filterRows();
  SendMessage(win, WM_KEYDOWN, VK_DELETE, 1L << 30);
  if (library.size() != 1 || library.path(0) != L"two")
    return false;
  SendMessage(win, WM_KEYDOWN, VK_DELETE, 0);
  confirmLibraryRemoval();
  if (library.size() || excludedCount != 4 || now().path != L"two")
    return false;
  undoSelection();
  if (library.size() != 1 || excludedCount != 3)
    return false;
  restoreMusic(true);
  page = 0;
  filterRows();
  query = L"first";
  filterRows();
  picking.all(true);
  removeSelection();
  if (!click(L"Also remove from queue") || !click(L"Remove") ||
      queueList.size() != 2 || current != 0)
    return false;
  undoSelection();
  query.clear();
  filterRows();
  active = true;
  picking.all(true);
  removeSelection();
  if (!click(L"Also remove from queue") || !click(L"Remove") || !finishing ||
      !active || queueList.size() || now().path != L"two")
    return false;
  undoSelection();
  active = false;
  return !finishing && library.size() == 4 && !excludedCount &&
         queueList.size() == 5;
}
unique_ptr<Bitmap> back;
int locate(float a, float b) {
  // The information button sits inside a row that is otherwise clickable.
  if (panel == View::Sound || panel == View::Parametric)
    for (int i = 0; i < int(hits.size()); ++i)
      if (hits[i].guide != Guide::None && hits[i].box.Contains(a, b))
        return i;
  for (int i = 0; i < int(hits.size()); i++)
    if (hits[i].box.Contains(a, b))
      return i;
  return -1;
}
void syncPlayingTrack() {
  int i = firstTrack + player.advance.load();
  if ((finishing ? i >= successor : current != i) && i >= 0 &&
      i < int(queueList.size())) {
    finishing.reset();
    current = i;
    desktop::update(now().title, now().artist, true);
    redraw();
    artwork(now(), false);
    SetWindowText(win, (now().title + L"   •   Lilium").c_str());
  }
}
constexpr auto outputHint =
    L"Reconnect your output or choose another in Settings, then press play.";
void interruptOutput(const wchar_t *message) {
  if (!active)
    return;
  player.cancel();
  // A gapless transition may have completed since the previous UI tick.
  syncPlayingTrack();
  resumeMs = player.position;
  active = false;
  KillTimer(win, 1);
  frames.stop(5);
  notice = message;
  desktop::update(now().title, now().artist, false);
  redraw();
}
bool selectedOutputGone() {
  try {
    ComPtr<IMMDevice> endpoint;
    auto result = enumerator()->GetDevice(device.c_str(), &endpoint);
    DWORD state = 0;
    return result == E_NOTFOUND ||
           (SUCCEEDED(result) && SUCCEEDED(endpoint->GetState(&state)) &&
            state != DEVICE_STATE_ACTIVE);
  } catch (...) {
    return false;
  }
}
LRESULT CALLBACK proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  RECT r;
  GetClientRect(hwnd, &r);
  float w = r.right / dpi, h = (r.bottom - captionPixels()) / dpi;
  float a = GET_X_LPARAM(lp) / dpi,
        b = (GET_Y_LPARAM(lp) - captionPixels()) / dpi;
  if (prompt.open) {
    if (msg == WM_KEYDOWN) {
      if (wp == VK_ESCAPE) {
        keyboard = hot = -1;
        dismissPrompt();
        return 0;
      }
      if (wp != VK_TAB && wp != VK_SPACE && wp != VK_RETURN)
        return 0;
      if (wp != VK_TAB && keyboard < 0)
        return 0;
    }
    if (msg == desktop::transportKey || msg == WM_APPCOMMAND) {
      if (!hasSong() && !active)
        return 0;
    }
    if (msg == WM_MOUSEWHEEL || msg == WM_CONTEXTMENU ||
        msg == WM_LBUTTONDBLCLK)
      return 0;
    if (msg == WM_DROPFILES) {
      DragFinish((HDROP)wp);
      return 0;
    }
  }
  switch (msg) {
  case WM_NCACTIVATE:
    return DefWindowProc(hwnd, msg, wp, -1);
  case WM_NCCALCSIZE: {
    // Both forms start with the proposed window RECT. Keep the native
    // side and bottom resize borders, with our caption flush to the top.
    auto area = reinterpret_cast<RECT *>(lp);
    auto top = area->top;
    DefWindowProc(hwnd, msg, wp, lp);
    area->top = top + (IsZoomed(hwnd)
                           ? GetSystemMetricsForDpi(SM_CYSIZEFRAME,
                                                    GetDpiForWindow(hwnd)) +
                                 GetSystemMetricsForDpi(SM_CXPADDEDBORDER,
                                                        GetDpiForWindow(hwnd))
                           : 0);
    return 0;
  }
  case WM_NCHITTEST: {
    POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    ScreenToClient(hwnd, &pt);
    if (pt.y >= 0 && pt.y < captionPixels() && pt.x >= 0 && pt.x < r.right) {
      if (!IsZoomed(hwnd) && pt.y < 5 * dpi)
        return pt.x < 8 * dpi             ? HTTOPLEFT
               : pt.x > r.right - 8 * dpi ? HTTOPRIGHT
                                          : HTTOP;
      float d = (r.right - pt.x) / dpi;
      return d <= 46    ? HTCLOSE
             : d <= 92  ? HTMAXBUTTON
             : d <= 138 ? HTMINBUTTON
                        : HTCAPTION;
    }
    if (pt.x >= 0 && pt.x < r.right && pt.y >= 0 && pt.y < r.bottom)
      return HTCLIENT;
    break;
  }
  case WM_NCMOUSEMOVE:
  case WM_NCMOUSELEAVE: {
    int button = msg == WM_NCMOUSELEAVE ? -1
                 : wp == HTCLOSE        ? 0
                 : wp == HTMAXBUTTON    ? 1
                 : wp == HTMINBUTTON    ? 2
                                        : -1;
    if (button != captionHot) {
      captionHot = button;
      TRACKMOUSEEVENT track{sizeof(track), TME_NONCLIENT | TME_LEAVE, hwnd, 0};
      TrackMouseEvent(&track);
      redraw();
    }
    break;
  }
  case WM_NCLBUTTONDOWN:
    if (wp == HTCLOSE || wp == HTMAXBUTTON || wp == HTMINBUTTON) {
      captionPressed = int(wp);
      SetCapture(hwnd);
      return 0;
    }
    break;
  case WM_ERASEBKGND:
    return 1;
  case WM_GETOBJECT:
    if (LONG(lp) == OBJID_CLIENT && win && !hits.empty()) {
      auto obj = new Accessible(hwnd);
      auto result = LresultFromObject(IID_IAccessible, wp, obj);
      obj->Release();
      return result;
    }
    break;
  case accessInvoke:
    focusControl(int(wp), lp != 0);
    return 0;
  case indexed + 2:
    if (writer.joinable())
      writer.join();
    for (auto &p : written)
      prefs.sql("DELETE FROM edits WHERE path=?", {p});
    written.clear();
    writing = false;
    reload();
    MessageBox(win,
               wp ? (to_wstring(wp) +
                     L" file(s) could not be updated. Check format, "
                     L"permissions and available space.")
                        .c_str()
                  : L"Tags saved. Audio packet comparisons passed.",
               L"Music library", MB_OK);
    return 0;
  case indexed:
    try {
      auto before = library.size();
      reload();
      notice = wp ? L"Some paths could not be read" : L"";
      if (lp) {
        auto count = library.size() > before ? library.size() - before : 0;
        importNotice = count
                           ? to_wstring(count) + (count == 1 ? L" track added"
                                                             : L" tracks added")
                           : L"No new tracks found";
        if (wp)
          importNotice += L" · Some files couldn’t be read";
        notice = importNotice;
        SetTimer(win, 14, 4500, nullptr);
      }
    } catch (...) {
      notice = L"Index error";
    }
    redraw();
    return 0;
  case indexed + 1:
    if (wp == artGeneration) {
      lock_guard guard(artMutex);
      cover = std::move(incoming);
      if (cover) {
        int r = 0, g = 0, b = 0, total = 0;
        for (int i = 0; i < 640; i += 40)
          for (int j = 0; j < 640; j += 40) {
            Color c;
            cover->GetPixel(i, j, &c);
            int spread = max({c.GetR(), c.GetG(), c.GetB()}) -
                         min({c.GetR(), c.GetG(), c.GetB()});
            int weight = 4 + spread * spread / 128;
            r += weight * c.GetR();
            g += weight * c.GetG();
            b += weight * c.GetB();
            total += weight;
          }
        tint = Color(r / total, g / total, b / total);
        InvalidateRect(searchBox, nullptr, TRUE);
      }
      updatePalette();
      redraw();
    }
    return 0;
  case WM_GETMINMAXINFO:
    ((MINMAXINFO *)lp)->ptMinTrackSize = {LONG((compact ? 365 : 790) * dpi),
                                          LONG(600 * dpi)};
    return 0;
  case WM_DPICHANGED: {
    dpi = HIWORD(wp) / 96.f;
    refreshFont();
    auto bounds = (RECT *)lp;
    SetWindowPos(win, nullptr, bounds->left, bounds->top,
                 bounds->right - bounds->left, bounds->bottom - bounds->top,
                 SWP_NOZORDER);
    return 0;
  }
  case WM_SIZE:
    if (disclosure.selected != Guide::None)
      disclosure.reveal = true;
    syncVector();
    if (searchBox) {
      ShowWindow(searchBox, prompt.open || compact || panel != View::Library
                                ? SW_HIDE
                                : SW_SHOW);
      MoveWindow(searchBox, 62 * dpi, captionPixels() + 136 * dpi,
                 (w - clamp(w * .44f, 370.f, 600.f) - 180) * dpi, 26 * dpi,
                 TRUE);
    }
    redraw();
    return 0;
  case WM_COMMAND:
    if (HIWORD(wp) == EN_CHANGE) {
      wchar_t s[1024];
      GetWindowText(searchBox, s, 1024);
      query = lower(s);
      filterRows();
    }
    return 0;
  case WM_CTLCOLOREDIT: {
    auto dc = (HDC)wp;
    SetTextColor(dc, light ? RGB(41, 31, 55) : RGB(250, 247, 255));
    COLORREF c = surface().ToCOLORREF();
    SetBkColor(dc, c);
    SetDCBrushColor(dc, c);
    return (LRESULT)GetStockObject(DC_BRUSH);
  }
  case WM_DROPFILES: {
    HDROP drop = (HDROP)wp;
    for (UINT i = 0; i < DragQueryFile(drop, -1, nullptr, 0); i++) {
      wchar_t path[32768];
      DragQueryFile(drop, i, path, 32768);
      add(path);
    }
    DragFinish(drop);
    return 0;
  }
  case WM_MOUSELEAVE:
    if (hot == playIndex)
      animatePlay(false);
    hot = -1;
    redraw();
    return 0;
  case WM_CAPTURECHANGED:
    captionPressed = 0;
    if (dragKind > 0 && dragKind != 4)
      applyTone();
    dragKind = -1;
    redraw();
    return 0;
  case WM_LBUTTONUP:
    if (captionPressed) {
      int button = captionPressed;
      ReleaseCapture();
      POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
      ClientToScreen(hwnd, &pt);
      if (SendMessage(hwnd, WM_NCHITTEST, 0, MAKELPARAM(pt.x, pt.y)) == button)
        PostMessage(hwnd, WM_SYSCOMMAND,
                    button == HTCLOSE       ? SC_CLOSE
                    : button == HTMINBUTTON ? SC_MINIMIZE
                    : IsZoomed(hwnd)        ? SC_RESTORE
                                            : SC_MAXIMIZE,
                    0);
      return 0;
    }
    if (dragKind >= 0) {
      int kind = dragKind;
      auto f = sliderPosition(a, b);
      dragKind = -1;
      ReleaseCapture();
      if (!kind && hasSong()) {
        bool paused = active && player.paused;
        play(current, f * now().duration);
        if (paused) {
          player.pause(true);
          desktop::update(now().title, now().artist, false);
          {
            KillTimer(win, 1);
            frames.stop(5);
          }
        }
      }
      if (kind > 0 && kind != 4) {
        adjust(kind, f);
        applyTone();
      }
      if (kind == 4)
        player.volume = int(f * 100);
      redraw();
    }
    return 0;
  case WM_MOUSEMOVE: {
    if (captionPressed)
      return 0;
    if (dragKind >= 0) {
      dragFraction = sliderPosition(a, b);
      if (dragKind == 4)
        player.volume = int(dragFraction * 100);
      else if (dragKind > 0) {
        float before = normalized(dragKind);
        adjust(dragKind, dragFraction);
        // Audition during a drag without restarting playback if the queue is
        // busy.
        static ULONGLONG sent = 0;
        auto tick = GetTickCount64();
        if (before != normalized(dragKind) && active && !pure && player.ready &&
            !player.paused && tick - sent >= 65 && player.live.change(effects))
          sent = tick;
      }
      redraw();
      return 0;
    }
    TRACKMOUSEEVENT request{sizeof(request), TME_LEAVE, hwnd, 0};
    TrackMouseEvent(&request);
    int i = locate(a, b);
    if (i != hot) {
      if ((hot == playIndex) != (i == playIndex))
        animatePlay(i == playIndex);
      hot = i;
      redraw();
    }
    SetCursor(LoadCursor(nullptr, i < 0 ? IDC_ARROW : IDC_HAND));
    return 0;
  }
  case WM_LBUTTONDOWN:
  case WM_LBUTTONDBLCLK: {
    // The first click may move a different song under the cursor.
    static bool listAction = false;
    if (msg == WM_LBUTTONDBLCLK && listAction) {
      listAction = false;
      return 0;
    }
    listAction = false;
    keyboard = -1;
    SetFocus(win);
    int i = locate(a, b);
    if (i >= 0) {
      auto hit = hits[i];
      if (hit.role == ROLE_SYSTEM_SLIDER) {
        if (msg == WM_LBUTTONDBLCLK && hit.parameterIndex >= 10) {
          hit.fn(.5f);
          return 0;
        }
        dragBounds = hit.box;
        dragKind = hit.parameterIndex;
        SetCapture(win);
        SendMessage(win, WM_MOUSEMOVE, wp, lp);
        return 0;
      }
      listAction = panel == View::Library && !compact && b >= 170 &&
                   a < w - clamp(w * .44f, 370.f, 600.f) &&
                   hit.role != ROLE_SYSTEM_LISTITEM;
      hit.fn((a - hit.box.X) / hit.box.Width);
      if (msg == WM_LBUTTONDBLCLK && hit.role == ROLE_SYSTEM_LISTITEM &&
          !picking.editing())
        chooseRow();
    }
    return 0;
  }
  case WM_MOUSEWHEEL:
    keyboard = -1;
    if (panel == View::Equalizer && phones.page != Headphones::Home) {
      int lines = -GET_WHEEL_DELTA_WPARAM(wp) / 120;
      phones.first = clamp(phones.first + lines * 3, 0,
                           max(0, int(phones.list.size()) - phones.visible));
      phones.cursor = phones.first;
      redraw();
      return 0;
    }
    if (panel != View::Library) {
      panelTop = max(0, panelTop - GET_WHEEL_DELTA_WPARAM(wp) / 120);
      redraw();
      return 0;
    }
    scrollRow = clamp(scrollRow - 3 * GET_WHEEL_DELTA_WPARAM(wp) / 120, 0,
                      max(0, int(rows.size()) - visible));
    redraw();
    return 0;
  case desktop::transportKey:
    if (wp == desktop::Next)
      nextSong(1);
    if (wp == desktop::Previous)
      nextSong(-1);
    if ((wp == desktop::Play && (!active || player.paused)) ||
        (wp == desktop::Pause && active && !player.paused))
      toggle();
    return 0;
  case WM_POWERBROADCAST:
    if (wp == PBT_APMSUSPEND)
      interruptOutput(L"Playback paused for sleep. Press play to resume.");
    if (wp == PBT_APMRESUMEAUTOMATIC || wp == PBT_APMRESUMESUSPEND)
      PostMessage(hwnd, desktop::outputChanged, 0, 0);
    return TRUE;
  case desktop::outputChanged:
    if (panel == View::Settings || panel == View::Outputs) {
      outputs = devices();
      redraw();
    }
    if (active && !device.empty() && selectedOutputGone())
      interruptOutput(outputHint);
    else if (wp && device.empty() && active) {
      if (!pure)
        reconfigure();
      else
        interruptOutput(L"Output changed. Press play to resume Pure.");
    }
    return 0;
  case WM_APPCOMMAND:
    switch (GET_APPCOMMAND_LPARAM(lp)) {
    case APPCOMMAND_MEDIA_PLAY_PAUSE:
      toggle();
      return TRUE;
    case APPCOMMAND_MEDIA_NEXTTRACK:
      nextSong(1);
      return TRUE;
    case APPCOMMAND_MEDIA_PREVIOUSTRACK:
      nextSong(-1);
      return TRUE;
    }
    break;
  case WM_CONTEXTMENU: {
    if (panel != View::Library)
      return 0;
    if (picking.editing()) {
      if (picking.count) {
        HMENU menu = CreatePopupMenu();
        AppendMenu(menu, 0, 1,
                   page == 3 ? L"Remove selected from queue"
                             : L"Remove selected from library");
        POINT pt;
        GetCursorPos(&pt);
        int cmd =
            TrackPopupMenu(menu, TPM_RETURNCMD, pt.x, pt.y, 0, win, nullptr);
        DestroyMenu(menu);
        if (cmd)
          removeSelection();
      }
      return 0;
    }
    HMENU menu = CreatePopupMenu();
    AppendMenu(menu, 0, 1, L"Append to queue");
    if (page == 3) {
      AppendMenu(menu, 0, 2, L"Remove");
      AppendMenu(menu, 0, 3, L"Move up");
      AppendMenu(menu, 0, 4, L"Move down");
    } else {
      AppendMenu(menu, 0, 5, L"Edit library tags…");
      AppendMenu(menu, 0, 6, L"Remove from library");
    }
    POINT pt;
    GetCursorPos(&pt);
    POINT loc = pt;
    ScreenToClient(win, &loc);
    int idx = locate(loc.x / dpi, (loc.y - captionPixels()) / dpi);
    if (lp != -1) {
      if (idx < 0 || hits[idx].role != ROLE_SYSTEM_LISTITEM) {
        DestroyMenu(menu);
        return 0;
      }
      selected = hits[idx].parameterIndex;
      redraw();
    }
    int cmd = TrackPopupMenu(menu, TPM_RETURNCMD, pt.x, pt.y, 0, win, nullptr);
    DestroyMenu(menu);
    if (cmd == 6) {
      picking.select(selected);
      removeLibrarySelection();
    } else if (cmd == 5)
      editTags(false);
    else if (cmd)
      queueEdit(cmd);
    return 0;
  }
  case WM_CHAR:
    if (panel == View::Equalizer && phones.page != Headphones::Home &&
        !prompt.open) {
      if (wp == 8 && !phones.query.empty())
        phones.query.pop_back();
      else if (wp >= 32 && wp != 127 && phones.query.size() < 60)
        phones.query += wchar_t(wp);
      else
        return 0;
      phones.search();
      keyboard = -1;
      redraw();
      return 0;
    }
    break;
  case WM_KEYDOWN:
    if (panel == View::Equalizer && phones.page != Headphones::Home &&
        !prompt.open) {
      if (wp == VK_ESCAPE) {
        keyboard = -1;
        backPanel();
        return 0;
      }
      if (wp == VK_UP || wp == VK_DOWN || wp == VK_PRIOR || wp == VK_NEXT) {
        phones.move((wp == VK_UP || wp == VK_PRIOR ? -1 : 1) *
                    (wp == VK_PRIOR || wp == VK_NEXT ? phones.visible : 1));
        keyboard = -1;
        redraw();
        return 0;
      }
      if (wp == VK_RETURN && keyboard < 0) {
        if (!phones.list.empty()) {
          if (phones.choose(phones.list[phones.cursor]))
            applyTone();
          else
            redraw();
        }
        return 0;
      }
      if (wp != VK_TAB && wp != VK_RETURN)
        return 0;
    }
    if (wp == VK_DELETE) {
      if (lp & (1L << 30))
        return 0;
      if (keyboard >= 0 && keyboard < int(hits.size()) &&
          hits[keyboard].role == ROLE_SYSTEM_LISTITEM)
        selected = hits[keyboard].parameterIndex;
    }
    if (wp == VK_TAB && !hits.empty()) {
      int n = hits.size();
      int i = GetKeyState(VK_SHIFT) & 0x8000
                  ? (keyboard <= 0 ? n - 1 : keyboard - 1)
                  : (keyboard + 1) % n;
      focusControl(i, false);
      return 0;
    }
    if (keyboard >= 0 && keyboard < int(hits.size())) {
      if (wp == VK_RETURN || wp == VK_SPACE) {
        focusControl(keyboard, true);
        return 0;
      }
      if (hits[keyboard].role == ROLE_SYSTEM_SLIDER &&
          (wp == VK_LEFT || wp == VK_RIGHT || wp == VK_UP || wp == VK_DOWN)) {
        int delta = wp == VK_LEFT || wp == VK_DOWN ? -1 : 1;
        int i = hits[keyboard].parameterIndex;
        if (i == 4)
          player.volume = clamp(player.volume.load() + 5 * delta, 0, 100);
        else if (i == 3) {
          // A fixed normalized step rounds back to 0.1 at the bottom of Q.
          effects.q = clamp((roundf(effects.q * 10) + delta) / 10, .1f, 20.f);
          effects.eq = true;
          applyTone();
        } else if (i)
          hits[keyboard].fn(clamp(normalized(i) + delta * (i >= 10  ? 1.f / 24
                                                           : i == 5 ? .1f
                                                                    : .02f),
                                  0.f, 1.f));
        else if (hasSong())
          play(current, clamp(player.position.load() + 5000 * delta, 0,
                              max(0, now().duration - 1)));
        NotifyWinEvent(EVENT_OBJECT_VALUECHANGE, win, OBJID_CLIENT,
                       keyboard + 1);
        redraw();
        return 0;
      }
      keyboard = -1;
      redraw();
    }

    if (panel == View::Library && !compact) {
      bool ctrl = GetKeyState(VK_CONTROL) & 0x8000;
      if (ctrl && wp == 'A') {
        picking.all(true);
        return 0;
      }
      if (ctrl && wp == 'Z') {
        undoSelection();
        return 0;
      }
      if (picking.editing()) {
        if (wp == VK_ESCAPE) {
          filterRows();
          return 0;
        }
        if (wp == VK_DELETE) {
          removeSelection();
          return 0;
        }
        if (wp == VK_SPACE || wp == VK_RETURN) {
          picking.select(selected);
          return 0;
        }
        if (wp == 'Q')
          return 0;
      }
    }
    if (wp == 'A') {
      openPanel(View::Sound);
      return 0;
    }
    if (wp == '5') {
      openPanel(View::Playlists);
      return 0;
    }
    if (panel != View::Library) {
      if (wp == VK_ESCAPE && disclosure.selected != Guide::None) {
        disclosure.reset();
        keyboard = hot = -1;
        redraw();
      } else if (wp == VK_ESCAPE || wp == VK_BACK)
        backPanel();
      else if (wp == VK_RETURN || wp == VK_SPACE)
        invokeOption(panelFocus);
      else if (wp == VK_DOWN || wp == VK_UP || wp == VK_TAB) {
        panelFocus = clamp(panelFocus + (wp == VK_UP ? -1 : 1), 0,
                           max(0, int(entries.size()) - 1));
        panelTop =
            clamp(panelTop, max(0, panelFocus - panelVisible + 1), panelFocus);
        redraw();
      } else if (wp == 'S')
        settings();
      return 0;
    }
    if (wp == VK_ESCAPE && drill) {
      drill.reset();
      filterRows();
    }
    if (!pure && (wp == VK_OEM_PLUS || wp == VK_OEM_MINUS)) {
      player.volume =
          clamp(player.volume.load() + (wp == VK_OEM_PLUS ? 5 : -5), 0, 100);
      redraw();
    }
    if ((wp == VK_LEFT || wp == VK_RIGHT) &&
        (GetKeyState(VK_CONTROL) & 0x8000) && hasSong()) {
      play(current,
           clamp(player.position.load() + (wp == VK_LEFT ? -5000 : 5000), 0,
                 max(0, now().duration - 1)));
      return 0;
    }
    if (wp == VK_DELETE && !compact) {
      if (page == 3)
        queueEdit(2);
      else {
        picking.select(selected);
        removeLibrarySelection();
      }
      return 0;
    }
    if (wp == 'Q')
      queueEdit(1);
    if (wp >= '1' && wp <= '4') {
      drill.reset();
      startMotion(0);
      page = wp - '1';
      filterRows();
    }
    if (wp == VK_SPACE)
      toggle();
    if (wp == VK_RETURN)
      chooseRow();
    if (wp == VK_LEFT || wp == VK_RIGHT)
      nextSong(wp == VK_RIGHT ? 1 : -1);
    if (wp == VK_DOWN || wp == VK_UP) {
      if ((GetKeyState(VK_SHIFT) & 0x8000) && !picking.editing() &&
          !rows.empty()) {
        picking.begin(0);
        picking.anchor = selected;
      }
      selected = clamp(selected + (wp == VK_DOWN ? 1 : -1), 0,
                       max(0, int(rows.size()) - 1));
      if (picking.editing() && (GetKeyState(VK_SHIFT) & 0x8000))
        picking.select(selected, true);
      scrollRow = clamp(scrollRow, max(0, selected - visible + 1), selected);
      redraw();
    }
    if (wp == 'F')
      SetFocus(searchBox);
    if (wp == 'O') {
      if (GetKeyState(VK_SHIFT) & 0x8000)
        importFolder(true);
      else
        add(picker());
    }
    if (wp == 'S')
      settings();
    return 0;
  case WM_TIMER: {
    if (wp == 14) {
      KillTimer(win, 14);
      if (notice == importNotice) {
        notice.clear();
        redraw();
      }
      return 0;
    }
    if (wp == 13) {
      if (phones.began < 0 || secondsNow() >= phones.began + .32 ||
          panel != View::Equalizer || IsIconic(win)) {
        phones.began = -1;
        frames.stop(13);
      }
      redraw();
      return 0;
    }
    if (wp == 12) {
      if (IsIconic(win) || disclosure.progress() >= 1) {
        disclosure.opened = -1;
        frames.stop(12);
      }
      redraw();
      return 0;
    }
    if (wp == 11) {
      if (IsIconic(win) ||
          secondsNow() >= signature.began + Signature::duration)
        signature.settle();
      redraw();
      return 0;
    }
    if (wp == 10) {
      rolling.tick(w);
      return 0;
    }
    if (wp == 9) {
      if (panel != View::Equalizer || IsIconic(win) ||
          secondsNow() >= presetSlide.start + PresetSlide::duration)
        presetSlide.finish();
      redraw();
      return 0;
    }
    if (wp == 8) {
      if (IsIconic(win))
        verse::finish();
      else if (secondsNow() >= verse::nextPaint)
        redraw();
      return 0;
    }
    if (wp == 7) {
      advancePalette(secondsNow());
      InvalidateRect(searchBox, nullptr, FALSE);
      redraw();
      return 0;
    }
    if (wp == 6) {
      playLift += (playGoal - playLift) * .38f;
      if (abs(playLift - playGoal) < .025f) {
        playLift = playGoal;
        frames.stop(6);
      }
      redraw();
      return 0;
    }
    if (wp == 4) {
      if (!easeRemaining()) {
        motionStart = 0;
        frames.stop(4);
      }
      redraw();
      return 0;
    }
    if (wp == 5) {
      if (!active || player.paused || !player.visualize || IsIconic(win)) {
        frames.stop(5);
        return 0;
      }
      if (!prompt.open && dragKind < 0) {
        RECT strip{LONG((w - clamp(w * .44f, 370.f, 600.f)) * dpi),
                   r.bottom - LONG(159 * dpi), r.right,
                   r.bottom - LONG(112 * dpi)};
        if (compact)
          strip.left = 0;
        InvalidateRect(win, &strip, FALSE);
      }
      return 0;
    }
    if (wp == 2) {
      if (animating < 0 || secondsNow() * 1000 - switched >= 135) {
        animating = -1;
        frames.stop(2);
      }
      redraw();
      return 0;
    }
    if (!active)
      return 0;
    const bool ended = player.finished;
    if (ended &&
        (player.outputLost || (!player.ready && !player.error.empty()))) {
      // Retrying an unavailable or busy device must not discard the saved
      // position, including on a track that was removed while playing.
      interruptOutput(player.outputLost ? outputHint : player.error.c_str());
      return 0;
    }
    syncPlayingTrack();
    if (ended) {
      active = false;
      {
        KillTimer(win, 1);
        frames.stop(5);
      }
      notice = player.error;
      desktop::update(L"", L"", false);
      if (notice.empty())
        nextSong(1, true);
      if (finishing && !active) {
        finishing.reset();
        cover.reset();
        artworkPath.clear();
        ++artGeneration;
        updatePalette();
        player.position = 0;
        SetWindowTextW(win, L"Lilium");
      }
    }
    if (!active || dragKind >= 0 || panel == View::Path)
      redraw();
    else if (!prompt.open && !player.visualize) {
      RECT strip{0, r.bottom - LONG(159 * dpi), r.right,
                 r.bottom - LONG(112 * dpi)};
      InvalidateRect(win, &strip, FALSE);
    }
    return 0;
  }
  case WM_PAINT: {
    PAINTSTRUCT ps;
    auto dc = BeginPaint(hwnd, &ps);
    if (r.right && r.bottom) {
      bool full =
          !back || back->GetWidth() != r.right || back->GetHeight() != r.bottom;
      if (full)
        back = make_unique<Bitmap>(r.right, r.bottom, PixelFormat32bppPARGB);
      {
        Graphics g(back.get());
        g.TranslateTransform(0.f, float(captionPixels()));
        g.ScaleTransform(dpi, dpi);
        auto band = rolling.region(w);
        bool textOnly = ps.rcPaint.top == band.top;
        bool barOnly = ps.rcPaint.bottom == r.bottom - LONG(112 * dpi);
        if (!prompt.open && !full &&
            ((textOnly && (ps.rcPaint.bottom == band.bottom || barOnly)) ||
             (barOnly && ps.rcPaint.top == r.bottom - LONG(159 * dpi)))) {
          if (textOnly)
            rolling.draw(g, w, h, true);
          if (barOnly)
            progress(g, w, h);
        } else {
          paint(g, w, h);
          g.ResetTransform();
          g.ScaleTransform(dpi, dpi);
          caption(g, w);
        }
      }
      auto box = ps.rcPaint;
      int dx = box.right - box.left, dy = box.bottom - box.top;
      Graphics(dc).DrawImage(back.get(), Rect(box.left, box.top, dx, dy),
                             box.left, box.top, dx, dy, UnitPixel);
    }
    EndPaint(hwnd, &ps);
    return 0;
  }
  case updates::message:
    updates::finish();
    redraw();
    return 0;
  case WM_QUERYENDSESSION:
    if (prefs.db && !writing) {
      try {
        persist();
      } catch (...) { /* Preserve the last committed session. */
      }
    }
    return TRUE;
  case WM_CLOSE:
    if (writing) {
      MessageBox(win, L"Please wait for the tag update to finish.", L"Lilium",
                 MB_OK);
      return 0;
    }
    for (;;) {
      bool full = false;
      try {
        persist();
        break;
      } catch (const SessionFull &) {
        full = true;
      } catch (...) {
      }
      {
        int answer = MessageBox(
            hwnd,
            full ? L"There isn’t enough space to save your queue and settings. "
                   L"Free up space on your profile drive and try again?\n\n"
                   L"Choose No to close with the previous session, or Cancel "
                   L"to stay in Lilium."
                 : L"Lilium couldn’t save your queue and settings. Try "
                   L"again?\n\nChoose No to close with the previous "
                   L"session, or Cancel to stay in Lilium.",
            L"Session not saved", MB_YESNOCANCEL | MB_ICONWARNING);
        if (answer == IDYES)
          continue;
        if (answer != IDNO)
          return 0;
        break;
      }
    }
    break;
  case WM_DESTROY:
    desktop::disconnect();
    PostQuitMessage(0);
    return 0;
  }
  return DefWindowProc(hwnd, msg, wp, lp);
}
#include "benchmark.hpp"
#ifdef LILIUM_PACKET_TEST
#include "queue_packet_test.hpp"
#endif
int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, LPWSTR args, int show) {
  if (W(args).starts_with(L"--check-version "))
    return W(args) == W(L"--check-version ") + updates::current ? 0 : 49;
  if (W(args).starts_with(L"--apply-update "))
    return updates::apply(W(args).substr(15));
  auto began = GetTickCount64();
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  dpi = GetDpiForSystem() / 96.f;
  CoInitialize(nullptr);
  GdiplusStartupInput input;
  ULONG_PTR token;
  GdiplusStartup(&token, &input, nullptr);
  WNDCLASS wc{};
  wc.style = CS_DBLCLKS | CS_HREDRAW | CS_VREDRAW;
  wc.lpfnWndProc = [](HWND h, UINT m, WPARAM w, LPARAM l) -> LRESULT {
    try {
      return proc(h, m, w, l);
    } catch (...) {
      notice = L"Operation failed";
      return 0;
    }
  };
  wc.hInstance = inst;
  wc.lpszClassName = L"Lilium";
  HICON appIcon = nullptr;
  {
    Bitmap icon(64, 64);
    {
      Graphics g(&icon);
      g.SetSmoothingMode(SmoothingModeAntiAlias);
      SolidBrush purple(Color(102, 54, 166));
      g.FillEllipse(&purple, 0, 0, 64, 64);
      lily(g, 32, 33, 44, Color(255, 255, 255));
    }
    icon.GetHICON(&appIcon);
  }
  wc.hIcon = appIcon;
  RegisterClass(&wc);
  // An overlapped window can acquire WS_CAPTION implicitly. Windows
  // then paints it on title changes even with a custom client rectangle.
  constexpr DWORD style = WS_POPUP | WS_THICKFRAME | WS_SYSMENU |
                          WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_CLIPCHILDREN;
  // Popup windows do not support CW_USEDEFAULT placement.
  RECT work{};
  SystemParametersInfo(SPI_GETWORKAREA, 0, &work, 0);
  int width = lroundf(1060 * dpi), height = lroundf(740 * dpi);
  int x = work.left + max(0L, (work.right - work.left - width) / 2);
  int y = work.top + max(0L, (work.bottom - work.top - height) / 2);
  win = CreateWindow(wc.lpszClassName, L"Lilium", style, x, y, width, height,
                     nullptr, nullptr, inst, nullptr);
  searchBox = CreateWindow(L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                           0, 0, 0, 0, win, nullptr, inst, nullptr);
  refreshFont();
  SendMessage(searchBox, 0x1501, TRUE, (LPARAM)L"Search music");
  DragAcceptFiles(win, TRUE);
  SendMessage(win, WM_SIZE, 0, 0);
  if (W(args) == L"--check-session-full")
    return checkSessionFull();
  if (W(args) == L"--soak")
    return benchmark(began, true);
  if (W(args).starts_with(L"--endurance-device {0.0.0."))
    return benchmark(began, true, W(args).substr(wcslen(L"--endurance-device ")), true, true);
  if (W(args) == L"--endurance")
    return benchmark(began, true, {}, true, true);
  if (W(args) == L"--soak-space")
    return benchmark(began, true, {}, true);
#ifdef LILIUM_PACKET_TEST
  W command(args), prefix = L"--edit-check-device ";
  if (command != L"--edit-check" &&
      (command.find(prefix) != 0 || command.size() == prefix.size()))
    return 1;
  auto report = fopen("queue-packets.txt", "w");
  if (!report)
    return 2;
  int result = editCheck(
      report, command == L"--edit-check" ? W{} : command.substr(prefix.size()));
  fclose(report);
  return result;
#endif
  if (W(args).starts_with(L"--bench-signature-device {0.0.0."))
    return benchmark(began, false, W(args).substr(wcslen(L"--bench-signature-device ")), false, false, true, true);
  if (W(args) == L"--bench-signature")
    return benchmark(began, false, {}, false, false, true, true);
  if (W(args) == L"--bench-scroll")
    return benchmark(began, false, {}, false, false, true);
  if (W(args) == L"--bench-vector") {
    player.visualize = true;
    return benchmark(began);
  }
  if (W(args) == L"--bench")
    return benchmark(began);
  if (W(args).starts_with(L"--bench-device {0.0.0."))
    return benchmark(began, false, W(args).substr(wcslen(L"--bench-device ")));
  if (W(args) == L"--verify-controls") {
    if (!shouldRestart(-1, false, 3000) || shouldRestart(-1, false, 2999) ||
        shouldRestart(-1, false, 0) || shouldRestart(1, false, 5000) ||
        shouldRestart(-1, true, 5000))
      return 105;
    restartFirst = false;
    if (shouldRestart(-1, false, 9000))
      return 106;
    restartFirst = true;
    ARGB sampleRow[] = {0xff203040, 0xff405060, 0};
    ARGB outputRow[2]{};
    RollingLine::slideRow(sampleRow, outputRow, 2, 128);
    if (outputRow[0] != 0xff304050 || outputRow[1] != 0x7f202830 ||
        RollingLine::attenuate(sampleRow[0], 256) != sampleRow[0] ||
        RollingLine::attenuate(sampleRow[0], 0) != 0)
      return 113;
    if (travelOffset(1, 90) != 0 || travelOffset(6, 90) != 90 ||
        travelOffset(200, 0) != 0)
      return 107;
    for (double t = 0; t < 12; t += .01) {
      auto d = travelOffset(t, 90);
      if (d < 0 || d > 90 || abs(d - travelOffset(t + .01, 90)) > .331)
        return 108;
    }
    for (float scale : {1.f, 1.25f, 1.5f, 2.f}) {
      Bitmap check(860, 160);
      Graphics g(&check);
      g.ScaleTransform(scale, scale);
      RollingLine line;
      auto draw = [&](W value, bool motion, double t) {
        line.draw(g, value, 10, 42, 330, 23, Color(255, 255, 255), true, motion,
                  t);
      };
      W longTitle = L"A long recording title with a featured performer and an "
                    L"extended mix";
      draw(longTitle, true, 1);
      if (!line.moving() || line.offset != 0)
        return 109;
      draw(longTitle, true, 5);
      if (line.offset <= 0 || !line.glyphs)
        return 110;
      draw(longTitle, false, 6);
      if (line.moving() || line.glyphs)
        return 111;
      draw(L"Short", true, 8);
      if (line.moving() || line.advance(22))
        return 112;
    }
    // Every signature has a visible contribution, including when layered.
    Signature mark;
    auto all = Signature::Shape{};
    all.fill(1);
    mark.retarget(all, 1, true);
    auto halfwayMark = mark.sample(1.19);
    if (abs(halfwayMark[0] - .5f) > .001f)
      return 114;
    mark.retarget({}, 1.19, true);
    if (mark.sample(1.19) != halfwayMark ||
        mark.sample(1.60) != Signature::Shape{})
      return 115;
    mark.settle();
    for (size_t j = 0; j < all.size(); ++j) {
      auto one = Signature::Shape{};
      one[j] = 1;
      float delta = 0;
      for (int k = 0; k <= 120; ++k) {
        float u = k / 120.f;
        delta += abs(Signature::ordinate(u, .6f, one) -
                     Signature::ordinate(u, .6f, {}));
      }
      if (delta < .25f)
        return 116;
    }
    for (int mask = 0; mask < 128; ++mask) {
      Signature::Shape combination{};
      for (size_t j = 0; j < combination.size(); ++j)
        combination[j] = float((mask >> j) & 1);
      for (int k = 0; k <= 144; ++k)
        for (int layer = -5; layer <= 5; ++layer)
          if (!(abs(Signature::ordinate(k / 144.f, layer / 5.f, combination)) <
                1.65f))
            return 117;
    }
    auto originalEffects = effects;
    presetSlide.select(0, 1, false);
    presetSlide.select(1, 1, true);
    auto halfway = presetSlide.values(1.12);
    if (abs(halfway[0] - 1.5f) > .001f || effects.bands != profiles[1])
      return 91;
    presetSlide.select(2, 1.12, true);
    if (presetSlide.values(1.12) != halfway ||
        presetSlide.values(1.37) != profiles[2])
      return 92;
    adjust(10, .5f);
    if (presetSlide.start >= 0 || presetSlide.values(1.13)[0] != 0)
      return 93;
    presetSlide.select(3, 2, false);
    if (presetSlide.values(2) != profiles[3])
      return 94;
    effects = originalEffects;

    // Exercise a half-finished fade and a reversal without sleeping.
    if (!dynamicColor)
      return 67;
    auto base = glowStart();
    cover = make_unique<Bitmap>(1, 1);
    destination = targetPalette();
    advancePalette(fadeStart + .24);
    auto half = glowStart();
    if (half.GetValue() != mixColor(base, targetStart(), .5f).GetValue())
      return 68;
    auto previousTint = tint;
    for (auto color :
         {Color(255, 255, 255), Color(0, 0, 0), Color(250, 180, 20),
          Color(0, 255, 255), Color(180, 12, 205)}) {
      tint = color;
      origin = displayed;
      destination = targetPalette();
      for (int i = 0; i <= 48; i++) {
        advancePalette(fadeStart + i * .01);
        if ((luminance(displayed[PlayFace]) + .05f) /
                (luminance(displayed[PlayGlyph]) + .05f) <
            4.5f)
          return 87;
        for (auto j : {PlaybackText, PlaybackDetail, ModeActive})
          for (int k : {2, 3})
            if ((luminance(displayed[j]) + .05f) /
                    (luminance(displayed[k]) + .05f) <
                4.5f)
              return 86;
      }
    }
    if (displayed[Ornament].GetValue() != highlight().GetValue())
      return 88;
    tint = previousTint;
    displayed[2] = half;
    cover.reset();
    origin = displayed;
    destination = targetPalette();
    advancePalette(fadeStart);
    if (glowStart().GetValue() != half.GetValue())
      return 69;
    advancePalette(fadeStart + .5);
    if (glowStart().GetValue() != base.GetValue())
      return 70;
    for (bool de : {true, false}) {
      auto first = verse::layout(verse::reveal, de),
           last = verse::layout(60, de);
      if (first.visible[0] != 1 || first.visible[1] || first.attribution ||
          last.attribution != 1 || !last.visible[22])
        return 90;
    }
    Player meter;
    meter.visualize = true;

    array<float, 96> shared, muted{};
    shared.fill(.25f);
    endpoint::packet(reinterpret_cast<BYTE *>(muted.data()),
                     reinterpret_cast<const BYTE *>(shared.data()), 48, 0, 48,
                     48, 8, false, 0, nullptr, [&] {
                       meter.observe(
                           reinterpret_cast<const BYTE *>(muted.data()), 48, 8,
                           false, 32);
                     });
    if (meter.envelope[0] != .25f || muted[0] != 0.f)
      return 71;
    for (int bits : {16, 24, 32}) {
      array<BYTE, 384> pcm{};
      for (int i = 0; i < 96; i++)
        pcm[(i + 1) * bits / 8 - 1] = 0x40;
      auto original = pcm;
      meter.observe(pcm.data(), 48, bits / 4, true, bits);
      if (pcm != original || meter.envelope[0] != .5f ||
          meter.envelope[47] != .5f)
        return 55;
    }
    for (float scale : {1.f, 1.25f, 1.5f, 2.f})
      for (bool playing : {true, false}) {
        Bitmap image(200, 200);
        {
          Graphics g(&image);
          g.SetSmoothingMode(SmoothingModeAntiAlias);
          g.ScaleTransform(scale, scale);
          transport(g, 100 / scale, 100 / scale, playing, false);
        }
        double count = 0, sx = 0, sy = 0;
        for (int j = 65; j < 135; j++)
          for (int i = 65; i < 135; i++) {
            Color c;
            image.GetPixel(i, j, &c);
            if (c.GetA() > 200 && c.GetR() < 150) {
              sx += i;
              sy += j;
              count++;
            }
          }
        if (count < 130 || abs(sx / count - 100) > .8 ||
            abs(sy / count - 100) > .8)
          return 11;
      }

    // A progress-only paint must preserve the button, including the
    // antialiased edge at maximum hover size in the narrow player.
    compact = true;
    for (float scale : {1.f, 1.25f, 1.5f, 1.75f, 2.f})
      for (bool hover : {false, true}) {
        playLift = hover ? 1.f : 0.f;
        Bitmap image(int(368 * scale), int(600 * scale));
        {
          Graphics g(&image);
          g.ScaleTransform(scale, scale);
          transport(g, 184, 514, hover, hover);
        }
        auto topEdge = [&] {
          vector<ARGB> pixels;
          for (int y = int(478 * scale); y < int(490 * scale); ++y)
            for (int x = int(148 * scale); x < int(220 * scale); ++x) {
              Color pixel;
              image.GetPixel(x, y, &pixel);
              pixels.push_back(pixel.GetValue());
            }
          return pixels;
        };
        auto before = topEdge();
        for (bool vectorOn : {false, true}) {
          player.visualize = vectorOn;
          {
            Graphics g(&image);
            g.ScaleTransform(scale, scale);
            progress(g, 368, 600);
          }
          if (topEdge() != before)
            return 75;
        }
      }
    return verifyQueue() ? 0 : 80;
  }
  if (W(args).starts_with(L"--art-preview ")) {
    int n = 0;
    auto argv = CommandLineToArgvW(GetCommandLineW(), &n);
    if (!argv || n != 3)
      return 45;
    W path = argv[2];
    LocalFree(argv);
    try {
      auto t = readTrack(path);
      library.push_back(t);
      queueList = library;
      current = 0;
      filterRows();
      incoming = discover(t, {}, false, false, {});
      if (!incoming)
        return 46;
      SendMessage(win, indexed + 1, artGeneration, 0);
      artworkPath = t.path;
      auto originalCover = cover.get();
      auto originalTint = tint.GetValue();
      artwork(t, false);
      if (cover.get() != originalCover || originalTint != tint.GetValue())
        return 66;
      dynamicColor = true;
      updatePalette(false);
      player.visualize = true;
      Media media;
      media.open(path);
      atomic_bool stop = false;
      media.decode(false, t.duration > 60000 ? 60000 : 0, stop,
                   [&](BYTE *bytes, int frames) {
                     if (frames >= 48) {
                       player.observe(bytes, frames, 8, false, 32);
                       stop = true;
                     }
                   });
      active = true;
      player.position = min(60000, t.duration);
      CLSID pic;
      CLSIDFromString(L"{557CF406-1A04-11D3-9A73-0000F81EF32E}", &pic);
      for (int pct : {100, 125, 150, 200}) {
        float scale = pct / 100.f;
        Bitmap view(int(1040 * scale), int(736 * scale));
        {
          Graphics g(&view);
          g.ScaleTransform(scale, scale);
          g.TranslateTransform(0.f, 36.f);
          paint(g, 1040, 700);
          g.ResetTransform();
          g.ScaleTransform(scale, scale);
          caption(g, 1040);
        }
        if (view.Save((L"vector" + to_wstring(pct) + L".png").c_str(), &pic,
                      nullptr) != Ok)
          return 56;
      }
      panel = View::Sound;
      shuffleOn = true;
      repeatMode = 1;
      for (bool bright : {false, true}) {
        light = bright;
        updatePalette(false);
        Bitmap themedView(1040, 700);
        {
          Graphics g(&themedView);
          paint(g, 1040, 700);
        }
        if (themedView.Save(bright ? L"acoustics-light.png"
                                   : L"acoustics-dark.png",
                            &pic, nullptr) != Ok)
          return 89;
      }
      panel = View::Library;
      shuffleOn = false;
      repeatMode = 0;
      light = false;
      active = false;
      player.position = 0;
      dynamicColor = false;
      updatePalette(false);
      Bitmap bmp(1040, 700);
      {
        Graphics g(&bmp);
        paint(g, 1040, 700);
      }
      CLSID png;
      CLSIDFromString(L"{557CF406-1A04-11D3-9A73-0000F81EF32E}", &png);
      return bmp.Save(L"track.png", &png, nullptr) == Ok ? 0 : 47;
    } catch (...) {
      return 48;
    }
  }
  if (W(args) == L"--preview") {
    Bitmap bmp(1040, 700);
    {
      Graphics g(&bmp);
      paint(g, 1040, 700);
    }
    CLSID png;
    CLSIDFromString(L"{557CF406-1A04-11D3-9A73-0000F81EF32E}", &png);
    for (auto &hit : hits)
      if (hit.name.empty())
        return 18;
    if (bmp.Save(L"preview.png", &png, nullptr) != Ok)
      return 1;
    panel=View::Import;
    {Graphics g(&bmp);paint(g,1040,700);}
    if (bmp.Save(L"import.png", &png, nullptr) != Ok)return 144;
    effects.depth = true;
    effects.graphic = true;
    effects.bands = profiles[1];
    signature.target = Signature::shape(effects, pure);
    {
      auto savedEffects = effects;
      panel = View::Sound;
      effects.restore = effects.clarity = effects.space = effects.balance =
          true;
      signature.target = Signature::shape(effects, pure);
      {
        Graphics g(&bmp);
        paint(g, 1040, 700);
      }
      if (bmp.Save(L"signature.png", &png, nullptr) != Ok)
        return 118;
      panel = View::Equalizer;
      auto &t = effects.tuning;
      t.source = hp::find(L"Sony WH-1000XM5");
      t.selected = true;
      t.refresh();
      {
        Graphics g(&bmp);
        paint(g, 1040, 700);
      }
      if (bmp.Save(L"headphones.png", &png, nullptr) != Ok)
        return 119;
      phones.show(Headphones::Source);
      {
        Graphics g(&bmp);
        paint(g, 1040, 700);
      }
      if (bmp.Save(L"brands.png", &png, nullptr) != Ok)
        return 121;
      phones.query = L"sony wh";
      phones.search();
      {
        Graphics g(&bmp);
        paint(g, 1040, 700);
      }
      if (bmp.Save(L"models.png", &png, nullptr) != Ok)
        return 120;
      phones.show(Headphones::Home);
      effects = savedEffects;
      signature.target = Signature::shape(effects, pure);
    }
    for (auto p :
         {View::Sound, View::Settings, View::Updates, View::Equalizer}) {
      panel = p;
      if (p == View::Settings)
        outputs = devices();
      light = p == View::Settings;
      updatePalette(false);
      {
        Graphics g(&bmp);
        paint(g, 1040, 700);
      }
      if (bmp.Save(p == View::Sound      ? L"sound.png"
                   : p == View::Updates  ? L"updates.png"
                   : p == View::Settings ? L"settings.png"
                                         : L"eq.png",
                   &png, nullptr) != Ok)
        return 2;
    }
    panel = View::Sound;
    light = false;
    updatePalette(false);
    disclosure.toggle(Guide::Space);
    disclosure.opened = -1;
    {
      Graphics g(&bmp);
      paint(g, 1040, 700);
    }
    if (bmp.Save(L"space-info.png", &png, nullptr) != Ok)
      return 119;
    disclosure.reset();
    panelTop = 0;
    panel = View::About;
    for (int clicks : {0, 7, 8}) {
      germanPoem = clicks == 8;
      logoClicks = min(clicks, 7);
      Bitmap sample(1040, 736);
      {
        Graphics g(&sample);
        g.TranslateTransform(0.f, 36.f);
        paint(g, 1040, 700);
        g.ResetTransform();
        caption(g, 1040);
      }
      sample.Save(germanPoem ? L"poem-de.png"
                  : clicks   ? L"poem.png"
                             : L"about.png",
                  &png, nullptr);
    }
    germanPoem = false;
    logoClicks = 0;
    light = true;
    updatePalette(false);
    Bitmap small(770, 550);
    for (auto p : {View::Sound, View::Equalizer}) {
      panel = p;
      {
        Graphics g(&small);
        paint(g, 770, 550);
      }
      if (small.Save(p == View::Sound ? L"sound-small.png" : L"eq-small.png",
                     &png, nullptr) != Ok)
        return 4;
    }
    {
      auto &t = effects.tuning;
      t.selected = true;
      t.source = hp::find(L"Sony WH-1000XM5");
      t.goal = hp::find(L"Sennheiser HD 600");
      t.refresh();
      {
        Graphics g(&small);
        paint(g, 770, 550);
      }
      small.Save(L"headphones-small.png", &png, nullptr);
      disclosure.toggle(Guide::Signature);
      disclosure.opened = -1;
      {
        Graphics g(&small);
        paint(g, 770, 550);
      }
      small.Save(L"signature-help.png", &png, nullptr);
      disclosure.reset();
      t = {};
    }
    panel = View::Sound;
    disclosure.toggle(Guide::Equalizer);
    disclosure.opened = -1;
    {
      Graphics g(&small);
      paint(g, 770, 550);
    }
    if (small.Save(L"eq-info-small.png", &png, nullptr) != Ok)
      return 120;
    disclosure.reset();
    panelTop = 0;
    light = false;
    updatePalette(false);
    compact = true;
    panel = View::Library;
    Bitmap mini(390, 610);
    {
      Graphics g(&mini);
      paint(g, 390, 610);
    }
    if (mini.Save(L"mini.png", &png, nullptr) != Ok)
      return 3;
    compact = false;
    page = 3;
    for (auto album :
         {L"Quiet Hours", L"First Light", L"After Rain", L"Still Life",
          L"Contours", L"Blue Hour", L"Tidal Glass"}) {
      int n = int(queueList.size()) % 4 + 2;
      for (int i = 0; i < n; ++i)
        queueList.push_back({W(album) + to_wstring(i) + L".flac",
                             W(L"Song ") + to_wstring(i + 1),
                             i % 2 ? L"Arden" : L"Sol", album, 189000});
    }
    filterRows();
    {
      Graphics g(&bmp);
      paint(g, 1040, 700);
    }
    if (bmp.Save(L"queue-tracks.png", &png, nullptr) != Ok)
      return 83;
    picking.begin(1);
    filterRows(true);
    picking.select(0);
    picking.select(2);
    {
      Graphics g(&bmp);
      paint(g, 1040, 700);
    }
    if (bmp.Save(L"queue.png", &png, nullptr) != Ok)
      return 81;
    light = true;
    updatePalette(false);
    {
      Graphics g(&small);
      paint(g, 770, 550);
    }
    if (small.Save(L"queue-small.png", &png, nullptr) != Ok)
      return 82;
    library = queueList;
    page = 1;
    filterRows();
    picking.select(0);
    picking.select(1);
    {
      Graphics g(&small);
      paint(g, 770, 550);
    }
    if (small.Save(L"library-select.png", &png, nullptr) != Ok)
      return 84;
    light = false;
    updatePalette(false);
    current = rows.front();
    active = true;
    removeSelection();
    prompt.alsoQueue = true;
    {
      Graphics g(&bmp);
      paint(g, 1040, 700);
    }
    if (bmp.Save(L"remove.png", &png, nullptr) != Ok)
      return 85;
    return 0;
  }
  try {
    wchar_t base[MAX_PATH];
    SHGetFolderPath(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, base);
    home = W(args) == L"--idle-check" ? fs::current_path() / L"idle-profile"
           : W(args) == L"--smoke"    ? fs::current_path() / L"smoke-test"
                                      : fs::path(base) / L"Lilium";
    fs::create_directories(home);
    prefs.open(home / L"state.db");
    prefs.sql("CREATE TABLE IF NOT EXISTS covers(path TEXT PRIMARY KEY,image)");
    catalog.start(win, home / L"music.db");
    restore();
    updatePalette(false);
    reload();
    artThread = thread(artLoop);
    if (current >= 0)
      artwork(now());
  } catch (...) {
    if (W(args) == L"--idle-check" || W(args) == L"--smoke")
      return 10;
    MessageBox(win, L"Unable to initialize local database", L"Lilium", MB_OK);
    return 1;
  }
  int smokeResult = 0;
  bool connected = desktop::connect(win);
  ShowWindow(win, show);
  if (W(args) == L"--idle-check") {
    SendMessage(win, WM_PAINT, 0, 0);
    // Count DLL initialization as well as indexing and first paint.
    FILETIME created, end, kernel, user, painted;
    GetSystemTimePreciseAsFileTime(&painted);
    if (GetProcessTimes(GetCurrentProcess(), &created, &end, &kernel, &user)) {
      auto ticks = [](FILETIME v) {
        return (uint64_t(v.dwHighDateTime) << 32) | v.dwLowDateTime;
      };
      ofstream("startup.txt")
          << "Process creation through hidden native paint ms "
          << (ticks(painted) - ticks(created)) / 10000.0 << endl;
    }
    if (!SetTimer(win, 3, 2500, [](HWND hwnd, UINT, UINT_PTR id, DWORD) {
          KillTimer(hwnd, id);
          if (back)
            ofstream("idle.txt")
                << "Native idle " << library.size() << " tracks at "
                << back->GetWidth() << "x" << back->GetHeight() << " pixels, "
                << memoryKB() << " KiB" << endl;
          PostMessage(hwnd, WM_CLOSE, 0, 0);
        })) {
      smokeResult = 41;
      PostMessage(win, WM_CLOSE, 0, 0);
    }
  }
  if (W(args) == L"--smoke") {
    ofstream("session-status.txt")
        << (connected ? "Windows session registered" : "Media keys fallback");
    auto verify = [&] {
      Bitmap bitmap(1040, 700);
      Graphics graphics(&bitmap);
      effects.depth = false;
      auto render = [&] { paint(graphics, 1040, 700); };
      RECT client;
      GetClientRect(win, &client);
      render();
      auto addButton = find_if(hits.begin(), hits.end(),
                               [](auto &h) { return h.name == L"Add music"; });
      if (addButton == hits.end())
        return 145;
      auto open = addButton->fn;
      open(.5f);
      render();
      if (panel != View::Import || entries.size() != 3 ||
          entries[0].name != L"Import folder" ||
          entries[2].name != L"Watch a folder")
        return 146;
      backPanel();
      render();
      if (panel != View::Library)
        return 147;
      // Exercise the caption refresh paths without showing a test window.
      for (auto title : {L"Track change", L"Lilium"}) {
        SetWindowTextW(win, title);
        SendMessage(win, WM_NCACTIVATE, FALSE, 0);
        SendMessage(win, WM_NCACTIVATE, TRUE, 0);
        SetWindowPos(win, nullptr, 0, 0, 0, 0,
                     SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE |
                         SWP_NOACTIVATE | SWP_NOZORDER);
        auto flags = GetWindowLongPtr(win, GWL_STYLE);
        constexpr DWORD controls =
            WS_THICKFRAME | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX;
        if ((flags & WS_CAPTION) || (flags & controls) != controls)
          return 72;
        RECT outer;
        GetWindowRect(win, &outer);
        POINT origin{};
        ClientToScreen(win, &origin);
        if (origin.y != outer.top)
          return 73;
        RECT simple = outer;
        SendMessage(win, WM_NCCALCSIZE, FALSE,
                    reinterpret_cast<LPARAM>(&simple));
        if (simple.top != outer.top)
          return 74;
      }
      auto titleHit = [&](int px) {
        POINT pos{px, captionPixels() / 2};
        ClientToScreen(win, &pos);
        return SendMessage(win, WM_NCHITTEST, 0, MAKELPARAM(pos.x, pos.y));
      };
      if (titleHit(80) != HTCAPTION ||
          titleHit(client.right - int(20 * dpi)) != HTCLOSE ||
          titleHit(client.right - int(70 * dpi)) != HTMAXBUTTON ||
          titleHit(client.right - int(115 * dpi)) != HTMINBUTTON)
        return 61;
      openPanel(View::About);
      for (int n = 0; n < 7; n++) {
        render();
        auto logo = find_if(hits.begin(), hits.end(),
                            [](auto &h) { return h.name == L"Lilium logo"; });
        if (logo == hits.end() || logoClicks != n)
          return 51;
        focusControl(int(logo - hits.begin()), true);
      }
      render();
      if (logoClicks != 7 || germanPoem)
        return 52;
      verse::finish();
      render();
      for (bool de : {true, false}) {
        auto toggle = find_if(hits.begin(), hits.end(), [de](const Hit &h) {
          return h.name == (de ? L"German original" : L"English adaptation");
        });
        if (toggle == hits.end())
          return 76;
        focusControl(int(toggle - hits.begin()), true);
        render();
        if (germanPoem != de || logoClicks != 7 || panel != View::About)
          return 77;
      }
      backPanel();
      if (panel != View::Settings || logoClicks)
        return 53;
      openPanel(View::Library);
      dynamicColor = true;
      if (themed() || glowStart().GetValue() != Color(88, 43, 145).GetValue())
        return 54;
      dynamicColor = false;
      render();
      SendMessage(win, WM_KEYDOWN, 'A', 0);
      render();
      if (panel != View::Sound || entries.size() != 7 ||
          IsWindowVisible(searchBox))
        return 20;
      auto index = find_if(hits.begin(), hits.end(), [](const auto &h) {
        return h.name.starts_with(L"Depth ");
      });
      if (index == hits.end())
        return 21;
      bool before = effects.depth;
      focusControl(int(index - hits.begin()), true);
      if (before == effects.depth)
        return 22;
      render();
      if (none_of(hits.begin(), hits.end(),
                  [](auto &h) { return h.parameterIndex == 5; }))
        return 31;
      effects.depth = before;
      render();
      auto verifyNotes = [&](int expected) {
        auto saved = effects;
        int checked = 0;
        for (auto guide : {Guide::Restore, Guide::Clarity, Guide::Depth,
                           Guide::Space, Guide::Balance, Guide::Replay,
                           Guide::Equalizer, Guide::Parametric}) {
          auto icon = find_if(hits.begin(), hits.end(),
                              [&](auto &hit) { return hit.guide == guide; });
          if (icon == hits.end())
            continue;
          int index = int(icon - hits.begin());
          if (locate(icon->box.X + 18, icon->box.Y + 18) != index)
            return false;
          focusControl(index, false);
          SendMessage(win, WM_KEYDOWN, VK_RETURN, 0);
          render();
          if (disclosure.selected != guide || effects != saved)
            return false;
          Accessible tree(win);
          auto item = find_if(tree.items.begin(), tree.items.end(),
                              [&](auto &it) { return it.guide == guide; });
          if (item == tree.items.end() ||
              !(item->state & STATE_SYSTEM_EXPANDED))
            return false;
          VARIANT key{};
          key.vt = VT_I4;
          key.lVal = long(item - tree.items.begin());
          BSTR description = nullptr;
          if (tree.get_accDescription(key, &description) != S_OK)
            return false;
          bool complete = SysStringLen(description) > 100;
          SysFreeString(description);
          if (!complete)
            return false;
          SendMessage(win, WM_KEYDOWN, VK_ESCAPE, 0);
          render();
          if (disclosure.selected != Guide::None || effects != saved)
            return false;
          ++checked;
        }
        return checked == expected;
      };
      if (!verifyNotes(7))
        return 121;
      auto spaceState = [&] {
        Accessible acc(win);
        for (auto &item : acc.items)
          if (item.role == ROLE_SYSTEM_CHECKBUTTON &&
              item.name.starts_with(L"Space "))
            return int(bool(item.state & STATE_SYSTEM_CHECKED));
        return -1;
      };
      if (spaceState() != 0 || entries[3].name != L"Space" || effects.space)
        return 95;
      invokeOption(3);
      render();
      if (!effects.space || spaceState() != 1)
        return 96;
      invokeOption(3);
      invokeOption(6);
      render();
      if (panel != View::Equalizer)
        return 23;
      {
        auto manual = effects;
        auto activate = [&](W name) {
          render();
          for (auto h : hits)
            if (h.name.starts_with(name)) {
              h.fn(.5f);
              return true;
            }
          return false;
        };
        auto type = [&](W s) {
          for (auto ch : s)
            SendMessage(win, WM_CHAR, ch, 0);
          SendMessage(win, WM_KEYDOWN, VK_RETURN, 0);
        };
        if (!activate(L"Signature") || !activate(L"Headphones "))
          return 130;
        if (!phones.brands() || phones.list.size() < 100)
          return 136;
        int total = 0;
        for (int n : phones.counts)
          total += n;
        if (total != int(size(hp::models)))
          return 137;
        phones.move(int(phones.list.size()) - 1);
        phones.move(-2);
        auto top = phones.first;
        auto brand = phones.list[phones.cursor];
        SendMessage(win, WM_KEYDOWN, VK_RETURN, 0);
        if (phones.brand != hp::models[brand].brand || phones.list.empty())
          return 138;
        for (int id : phones.list)
          if (phones.brand != hp::models[id].brand)
            return 139;
        backPanel();
        if (!phones.brands() || phones.first != top)
          return 140;
        type(L"sony wh1000xm5");
        auto &t = effects.tuning;
        if (!t.enabled() || hp::title(t.source) != L"Sony WH-1000XM5" ||
            !activate(L"Target  "))
          return 131;
        if (!activate(L"Browse by brand") || !phones.brands())
          return 141;
        for (int i : phones.list)
          if (hp::models[i].direct)
            return 142;
        backPanel();
        type(L"HD600");
        if (t.goal != hp::find(L"Sennheiser HD 600") ||
            !activate(L"A   Original") || !t.compare)
          return 132;
        if (!activate(L"B   Corrected") || t.compare ||
            !activate(L"Signature intensity") || t.amount != 50)
          return 133;
        if (!activate(L"About Signature") ||
            disclosure.selected != Guide::Signature)
          return 134;
        SendMessage(win, WM_KEYDOWN, VK_ESCAPE, 0);
        if (!activate(L"Manual EQ") || t.selected ||
            effects.bands != manual.bands)
          return 135;
        effects = manual;
        render();
      }
      if (count_if(hits.begin(), hits.end(),
                   [](auto &h) { return h.parameterIndex >= 10; }) != 10)
        return 32;
      auto band = find_if(hits.begin(), hits.end(),
                          [](auto &h) { return h.parameterIndex == 10; });
      effects.bands[0] = 0;
      focusControl(int(band - hits.begin()), false);
      SendMessage(win, WM_KEYDOWN, VK_UP, 0);
      if (effects.bands[0] != 1 || !effects.graphic)
        return 33;
      auto box = band->box;
      auto point = [&](float y) {
        return MAKELPARAM(int((box.X + box.Width / 2) * dpi),
                          int(y * dpi) + captionPixels());
      };
      SendMessage(win, WM_LBUTTONDOWN, MK_LBUTTON, point(box.Y + 8));
      SendMessage(win, WM_LBUTTONUP, 0, point(box.Y + box.Height - 8));
      if (effects.bands[0] != -12)
        return 36;
      SendMessage(win, WM_LBUTTONDBLCLK, MK_LBUTTON, point(box.Y + 8));
      if (effects.bands[0] != 0)
        return 37;
      auto advanced = find_if(hits.begin(), hits.end(), [](auto &h) {
        return h.name.starts_with(L"Advanced");
      });
      if (advanced == hits.end())
        return 34;
      focusControl(int(advanced - hits.begin()), true);
      render();
      if (count_if(hits.begin(), hits.end(), [](const auto &h) {
            return h.role == ROLE_SYSTEM_SLIDER && h.parameterIndex > 0 &&
                   h.parameterIndex <= 3;
          }) != 3)
        return 24;
      if (!verifyNotes(1))
        return 122;
      auto q = find_if(hits.begin(), hits.end(), [](const auto &hit) {
        return hit.role == ROLE_SYSTEM_SLIDER && hit.parameterIndex == 3;
      });
      if (q == hits.end() || number(12.5f) != L"12.5")
        return 97;
      auto previous = effects;
      effects.q = .1f;
      focusControl(int(q - hits.begin()), false);
      SendMessage(win, WM_KEYDOWN, VK_UP, 0);
      if (effects.q != .2f)
        return 98;
      effects = previous;
      keyboard = -1;
      backPanel();
      render();
      if (panel != View::Equalizer)
        return 35;
      SendMessage(win, WM_KEYDOWN, VK_ESCAPE, 0);
      render();
      if (panel != View::Sound)
        return 25;
      SendMessage(win, WM_KEYDOWN, VK_ESCAPE, 0);
      render();
      if (panel != View::Library)
        return 26;
      SendMessage(win, WM_KEYDOWN, '5', 0);
      render();
      if (panel != View::Playlists)
        return 27;
      openPanel(View::Library);
      // Drive the actual window procedure and edit control, without changing
      // the desktop scale or relying on the number of attached monitors.
      pure = false;
      for (int scale : {96, 120, 144, 192, 120, 96}) {
        RECT bounds{0, 0, 1060 * scale / 96, 740 * scale / 96};
        SendMessage(win, WM_DPICHANGED, MAKELONG(scale, scale),
                    reinterpret_cast<LPARAM>(&bounds));
        SendMessage(win, WM_PAINT, 0, 0);
        LOGFONT font{};
        RECT search{};
        GetWindowRect(searchBox, &search);
        if (!GetObject(searchFont, sizeof(font), &font) ||
            font.lfHeight != -16 * scale / 96 ||
            search.bottom - search.top != 26 * scale / 96)
          return 99;
        auto volume = find_if(hits.begin(), hits.end(), [](auto &h) {
          return h.role == ROLE_SYSTEM_SLIDER && h.parameterIndex == 4;
        });
        if (volume == hits.end())
          return 100;
        keyboard = -1;
        for (size_t n = 0; n < hits.size() && keyboard != volume - hits.begin();
             ++n)
          SendMessage(win, WM_KEYDOWN, VK_TAB, 0);
        Accessible tree(win);
        VARIANT child{}, found{};
        tree.get_accFocus(&child);
        if (child.lVal != int(volume - hits.begin()) + 1)
          return 101;
        long x, y, w, h;
        if (tree.accLocation(&x, &y, &w, &h, child) != S_OK || w <= 0 ||
            h != 20 * scale / 96 ||
            tree.accHitTest(x + w / 2, y + h / 2, &found) != S_OK ||
            found.lVal != child.lVal)
          return 102;
        BSTR text = nullptr;
        if (tree.get_accValue(child, &text) != S_OK)
          return 103;
        bool ok = W(text) == to_wstring(player.volume.load()) + L"%";
        SysFreeString(text);
        if (!ok)
          return 104;
      }
      keyboard = -1;
      return 0;
    };
    smokeResult = verify();
    SendMessage(win, WM_KEYDOWN, '2', 0);
    SendMessage(win, WM_KEYDOWN, '1', 0);
    PostMessage(win, WM_CLOSE, 0, 0);
  }
  MSG msg;
  while (frames.message(msg)) {
    if (msg.hwnd == searchBox && msg.message == WM_KEYDOWN &&
        (msg.wParam == VK_TAB || msg.wParam == VK_RETURN ||
         msg.wParam == VK_ESCAPE))
      SetFocus(win);
    else {
      TranslateMessage(&msg);
      DispatchMessage(&msg);
    }
  }

  if (writer.joinable())
    writer.join();
  player.cancel();
  {
    lock_guard guard(artMutex);
    exiting = true;
  }
  artCV.notify_one();
  updates::finish();
  artThread.join();
  incoming.reset();
  cover.reset();
  fallback.reset();
  back.reset();
  DestroyIcon(appIcon);

  DeleteObject(searchFont);
  GdiplusShutdown(token);
  CoUninitialize();
  return smokeResult;
}
