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
Track now() { return current >= 0 ? queueList[current] : Track{}; }
W stamp(int ms) {
  wchar_t s[32];
  swprintf(s, 32, L"%d:%02d", ms / 60000, ms / 1000 % 60);
  return s;
}
void redraw() {
  if (win)
    InvalidateRect(win, nullptr, FALSE);
}
void artwork(Track song) {
  cover.reset();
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
  if (i < 0 || i >= int(queueList.size()))
    return;
  current = i;
  resumeMs = 0;
  notice.clear();
  auto song = now();
  artwork(song);
  SetWindowTextW(win, (song.title + L"   •   Lilium").c_str());
  desktop::update(song.title, song.artist, true);
  firstTrack = current;
  size_t following = 0;
  vector<int> marks;
  int length = song.segment ? song.duration : 0;
  if (!shuffleOn && repeatMode != 2) {
    for (int j = current + 1; j < int(queueList.size()); j++) {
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
              queueList.paths(current + 1, following));
  active = true;
  SetTimer(win, 1, 200, nullptr);
  redraw();
}
void nextSong(int step, bool automatic = false) {
  int n = queueList.size();
  if (!n)
    return;
  int i = current + step;
  if (automatic && repeatMode == 2)
    i = current;
  else if (shuffleOn && n > 1)
    i = (current + 1 + rand() % (n - 1)) % n;
  else if (automatic && i >= n && !repeatMode)
    return;
  play((i + n) % n);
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
void filterRows() {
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
    queueList = library.subset(rows);
    play(selected);
  }
}
void toggle() {
  if (active) {
    player.pause(!player.paused);
    desktop::update(now().title, now().artist, !player.paused);
    if (player.paused)
      KillTimer(win, 1);
    else
      SetTimer(win, 1, 200, nullptr);
  } else if (current >= 0)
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
    catalog.enqueue(path);
    notice = L"Indexing music…";
    redraw();
  }
}
void folder() {
  ComPtr<IFileOpenDialog> dialog;
  if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL,
                              IID_PPV_ARGS(&dialog))))
    return;
  dialog->SetOptions(FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
  ComPtr<IShellItem> item;
  PWSTR path;
  if (SUCCEEDED(dialog->Show(win)) && SUCCEEDED(dialog->GetResult(&item)) &&
      SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
    add(path);
    CoTaskMemFree(path);
  }
}
#include "panels.hpp"
struct Hit {
  RectF box;
  function<void(float)> fn;
  W name;
  long role = ROLE_SYSTEM_PUSHBUTTON;
  int parameterIndex = 0;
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
void transport(Graphics &g, float x, float y, bool playing, bool hover) {
  SolidBrush fill(Color(hover ? 255 : 235, 255, 250, 255)),
      ink(Color(69, 34, 113));
  g.FillEllipse(&fill, x - 33, y - 33, 66.f, 66.f);
  if (playing) {
    for (float dx : {-9.f, 4.f})
      g.FillRectangle(&ink, x + dx, y - 11, 5.f, 22.f);
  } else {
    // Center the triangle by its centroid, independent of font metrics.
    PointF triangle[] = {{x - 7, y - 13}, {x + 14, y}, {x - 7, y + 13}};
    g.FillPolygon(&ink, triangle, 3);
  }
}
void paint(Graphics &g, float w, float h) {
  hits.clear();
  g.SetSmoothingMode(SmoothingModeAntiAlias);
  g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
  Color bg = light ? Color(248, 246, 252) : Color(23, 20, 31),
        ink = light ? Color(41, 31, 55) : Color(250, 247, 255),
        sub = light ? Color(92, 82, 108) : Color(176, 166, 194),
        accent = light ? Color(108, 52, 171) : Color(204, 164, 255),
        white(255, 255, 255), soft(211, 198, 231);
  g.Clear(bg);
  float right = compact ? w : clamp(w * .44f, 370.f, 600.f), left = w - right,
        x = w - right / 2;
  LinearGradientBrush glow(PointF(left, 0), PointF(w, h), tint,
                           Color(23, 14, 44));
  g.FillRectangle(&glow, left, 0.f, right, h);
  auto label = [&](W str, float a, float b, float width, float size, Color c,
                   bool center = false, bool strong = false,
                   bool icon = false) {
    Font font(icon ? L"Segoe MDL2 Assets" : L"Segoe UI", size,
              strong ? FontStyleBold : FontStyleRegular, UnitPixel);
    SolidBrush brush(c);
    StringFormat fmt;
    fmt.SetFormatFlags(StringFormatFlagsNoWrap);
    fmt.SetTrimming(StringTrimmingEllipsisCharacter);
    fmt.SetAlignment(center ? StringAlignmentCenter : StringAlignmentNear);
    fmt.SetLineAlignment(StringAlignmentCenter);
    g.DrawString(str.c_str(), -1, &font, RectF(a, b - size, width, size * 2),
                 &fmt, &brush);
  };
  auto hit = [&](float a, float b, float width, float height,
                 function<void()> fn) {
    RectF rect(a, b, width, height);
    if (int(hits.size()) == hot) {
      SolidBrush hover(Color(32, 182, 140, 254));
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
    auto title = buildOptions();
    icon(36, 38, L"\xE72B", 18, accent, backPanel);
    label(title, 68, 38, left - 128, 24, ink, false, true);
    icon(left - 35, 38, L"\xE711", 15, sub, [] { openPanel(View::Library); });
    if (panel == View::Updates) {
      auto info = updates::copy();
      float mid = left / 2, y = clamp(h * .31f, 155.f, 245.f);
      for (int i = 0; i < 22; i++) {
        Pen wave(Color(55, 168, 112, 238), 1.f);
        g.DrawBezier(&wave, 22.f, y - 13 + i * 2, left * .38f, y + 120 - i * 6,
                     left * .6f, y - 105 + i * 7, left - 22, y + 15 - i * 2);
      }
      SolidBrush disk(bg);
      g.FillEllipse(&disk, mid - 58, y - 58, 116.f, 116.f);
      Pen outline(Color(96, 164, 116, 223), 1.5f);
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
      label(pure ? L"Pure mode bypasses these settings." : L"Graphic EQ",
            margin, header, left - 110, pure ? 14 : 17, ink, false, !pure);
      auto toggleEq = []() {
        effects.graphic = !effects.graphic;
        applyTone();
      };
      hit(left - margin - 55, header - 21, 60, 42, toggleEq);
      hits.back().name = effects.graphic ? L"Equalizer on" : L"Equalizer off";
      Pen rail(effects.graphic ? accent : sub, 22);
      rail.SetStartCap(LineCapRound);
      rail.SetEndCap(LineCapRound);
      g.DrawLine(&rail, left - margin - 35, header, left - margin - 15, header);
      SolidBrush thumb(effects.graphic && !light ? bg : white);
      g.FillEllipse(&thumb, left - margin - (effects.graphic ? 23 : 43),
                    header - 8, 16.f, 16.f);
      float cell = (left - 2 * margin) / 4;
      for (int k = 0; k < 4; k++) {
        float a = margin + cell * k;
        bool currentPreset = effects.bands == profiles[k];
        hit(a, 133, cell, 38, [k] {
          effects.bands = profiles[k];
          effects.graphic = true;
          applyTone();
        });
        hits.back().name = profileNames[k];
        if (currentPreset) {
          SolidBrush activeBrush(Color(42, 171, 115, 237));
          g.FillRectangle(&activeBrush, a, 133.f, cell, 38.f);
        }
        label(profileNames[k], a, 152, cell, 14, currentPreset ? accent : sub,
              true, currentPreset);
      }
      float top = 225, bottom = h - 143, plotStart = margin + 29,
            step = (left - plotStart - margin) / 10;
      Pen grid(Color(42, 160, 139, 200), 1), zero(Color(125, 170, 147, 210), 1);
      for (int d = -12; d <= 12; d += 6) {
        float y = top + (bottom - top) * (12 - d) / 24;
        g.DrawLine(d ? &grid : &zero, plotStart, y, left - margin, y);
        label((d > 0 ? L"+" : L"") + to_wstring(d), margin - 5, y, 30, 11, sub,
              true);
      }
      label(L"dB", margin - 5, top - 26, 30, 11, sub, true);
      for (int k = 0; k < 10; k++) {
        float center = plotStart + step * (k + .5f), v = effects.bands[k],
              y = top + (bottom - top) * (12 - v) / 24;
        Color tone = effects.graphic ? accent : sub;
        Pen base(Color(75, 164, 145, 197), 3), level(tone, 3);
        g.DrawLine(&base, center, top, center, bottom);
        g.DrawLine(&level, center, (top + bottom) / 2, center, y);
        W val = (v > 0 ? W(L"+") : W()) + to_wstring(int(v));
        label(val, center - step / 2, top - 26, step, 12, v ? tone : sub, true,
              true);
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
    } else {
      bool sound = panel == View::Sound || panel == View::Parametric;
      bool shortPanel = sound && h < 590;
      float start = shortPanel ? 106 : sound ? 151 : 84;
      if (sound) {
        if (!shortPanel)
          for (int j = 0; j < 17; j++) {
            Pen curve(Color(70, 169, 112, 240), 1.f);
            g.DrawBezier(&curve, 26.f, 104.f + j * .5f, left * .37f,
                         44.f + j * 5, left * .57f, 168.f - j * 6, left - 26,
                         89.f + j * 1.3f);
          }
        label(pure ? L"Pure mode is on. Your settings are saved and bypassed."
                   : L"Shape the sound to suit your music.",
              25, shortPanel ? 85 : 131, left - 50, 13, pure ? accent : sub);
      }
      int count = entries.size();
      float rowHeight =
          clamp((h - start - 20) / max(count, 1),
                sound || panel == View::Settings ? 54.f : 59.f, 80.f);
      panelVisible = max(1, int((h - start - 10) / rowHeight));
      panelTop = clamp(panelTop, 0, max(0, count - panelVisible));
      Pen line(Color(35, 161, 146, 192));
      for (int j = 0; j < panelVisible && j + panelTop < count; ++j) {
        int i = j + panelTop;
        auto &o = entries[i];
        float top = start + j * rowHeight, mid = top + rowHeight / 2;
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
        if (i == panelFocus) {
          Pen focus(accent, 2);
          g.DrawLine(&focus, 18.f, mid - 16, 18.f, mid + 16);
        }
        float room = left - (o.value == -2 ? 56 : 117);
        if (slider)
          room = left * .5f - 30;
        label(o.name, 30, o.detail.empty() ? mid : mid - 11, room,
              o.value == -2 ? 14 : 17, ink, false, o.value != -2);
        label(o.detail, 30, mid + 13, room, 13, sub);
        if (slider) {
          float a = left * .55f, len = left - a - 37, f = normalized(id);
          Pen base(Color(80, 153, 133, 192), 3.f), progress(accent, 3.f);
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
          Color c = o.value ? accent
                    : light ? Color(195, 189, 207)
                            : Color(79, 72, 95);
          Pen rail(c, 22);
          rail.SetStartCap(LineCapRound);
          rail.SetEndCap(LineCapRound);
          g.DrawLine(&rail, left - 61, mid, left - 41, mid);
          SolidBrush knob(o.value && !light ? bg : white);
          float t = i == animating
                        ? min(1.f, (GetTickCount64() - switched) / 135.f)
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
                   start + (h - start) * (panelTop + panelVisible) / count);
      }
    }
  } else if (!compact) {
    lily(g, 42, 37, 31, accent);
    if (drill) {
      hit(64, 12, left - 218, 50, [] {
        drill.reset();
        filterRows();
      });
      hits.back().name = L"Back to results";
      label(L"‹  " + (drill->empty() ? W(L"Unknown") : *drill), 68, 36,
            left - 222, 18, ink, false, true);
    } else
      label(L"Lilium", 68, 36, 145, 25, ink, false, true);
    hit(left - 146, 14, 126, 44, [] { add(picker()); });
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
        page = i;
        filterRows();
      });
      hits.back().name = tabs[i];
      label(tabs[i], a, 94, (left - 48) / 5, left < 460 ? 13 : 15,
            i == page ? accent : sub, true, i == page);
      if (i == page) {
        SolidBrush mark(accent);
        g.FillRectangle(&mark, a + 14, 114.f, (left - 48) / 5 - 28, 2.f);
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
    label(to_wstring(rows.size()) +
              (grouped() ? (page == 1 ? L" album" : L" artist") : L" track") +
              (rows.size() == 1 ? L"" : L"s") +
              (page == 3    ? L""
               : descending ? L" ↓"
                            : L" ↑"),
          left - 112, 148, 96, 13, sub, true);
    Pen line(Color(45, 161, 146, 192));
    g.DrawLine(&line, 26.f, 170.f, left - 26, 170.f);
    visible = max(1, int((h - 180) / 62));
    if (rows.empty()) {
      lily(g, left / 2, h * .49f, 58, accent);
      label(query.empty() ? (page == 3 ? L"Your queue is empty"
                                       : L"Your music belongs here")
                          : L"No matching tracks",
            0, h * .49f + 64, left, 22, ink, true);
      label(page == 3 ? L"Double-click a track to start playing"
                      : L"Drop files here or choose Add music",
            0, h * .49f + 99, left, 15, sub, true);
    }
    for (int j = 0; j < visible && j + scrollRow < int(rows.size()); j++) {
      int i = j + scrollRow;
      auto t = source()[rows[i]];
      float y = 181 + 62 * j;
      bool playing = current >= 0 && t.path == queueList[current].path;
      if (selected == i) {
        SolidBrush hi(Color(28, 182, 131, 254));
        g.FillRectangle(&hi, 0.f, y, left, 61.f);
      }
      hit(0, y, left, 61, [i] {
        selected = i;
        redraw();
      });
      hits.back().role = ROLE_SYSTEM_LISTITEM;
      hits.back().name = grouped() ? groupKey(t) : t.title + L" " + details(t);
      label(playing ? L"♫" : to_wstring(i + 1), 12, y + 30, 45, 14,
            playing ? accent : sub, true);
      label(!drill && page == 1 ? (t.album.empty() ? L"Unknown album" : t.album)
            : !drill && page == 2
                ? (t.artist.empty() ? L"Unknown artist" : t.artist)
                : t.title,
            65, y + 19, left - 143, 16, playing ? accent : ink, false, true);
      label(grouped() ? to_wstring(groups[rows[i]].size()) + L" tracks"
                      : details(t),
            65, y + 42, left - 143, 13, sub);
      label(grouped() ? L"›" : stamp(t.duration), left - 78, y + 30, 65, 13,
            sub, true);
    }
  }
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
  float mid = top + side + 37;
  label(current < 0 ? L"Lilium" : song.title, left + 16, mid, right - 32, 23,
        white, true, true);
  label(!notice.empty() ? notice
        : current < 0   ? L"Choose a track to begin"
                        : details(song),
        left + 10, mid + 31, right - 20, 15, soft, true);
  auto bar = [&](float a, float y, float len, float value,
                 function<void(float)> fn) {
    Pen base(Color(80, 255, 255, 255), 2), progress(white, 2);
    g.DrawLine(&base, a, y, a + len, y);
    float end = a + len * clamp(value, 0.f, 1.f);
    g.DrawLine(&progress, a, y, end, y);
    SolidBrush dot(white);
    g.FillEllipse(&dot, end - 4, y - 4, 8.f, 8.f);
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
  icon(x - 144, y, L"\xE8B1", 18, shuffleOn ? white : Color(150, 132, 172), [] {
    shuffleOn = !shuffleOn;
    if (active)
      play(current, player.position);
    redraw();
  });
  icon(x + 144, y, repeatMode == 2 ? L"\xE8ED" : L"\xE8EE", 18,
       repeatMode ? white : Color(150, 132, 172), [] {
         repeatMode = (repeatMode + 1) % 3;
         if (active)
           play(current, player.position);
         redraw();
       });
  // Separate navigation from level adjustment with a divider and independent
  // targets.
  float split = left + right * .39f, base = h - 27;
  Pen divider(Color(65, 234, 216, 255), 1);
  g.DrawLine(&divider, split, base - 14, split, base + 14);
  float nav = left + (split - left) / 2;
  hit(nav - 60, base - 18, 120, 36, [] { openPanel(View::Sound); });
  hits.back().name = L"Lilium Acoustics";
  Color activeColor = panel == View::Sound || panel == View::Equalizer
                          ? Color(226, 188, 255)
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
  g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
  LinearGradientBrush glow(PointF(left, 0), PointF(w, h), tint,
                           Color(23, 14, 44));
  g.FillRectangle(&glow, left + 25, y - 9, right - 50, 18.f);
  g.FillRectangle(&glow, left + 30, y + 9, 78.f, 23.f);
  int length = current < 0 ? 0 : queueList.records[current].duration;
  float start = left + 40,
        end =
            start +
            (right - 80) *
                (length ? clamp(float(player.position) / length, 0.f, 1.f) : 0);
  Pen track(Color(80, 255, 255, 255), 2), played(Color(255, 255, 255), 2);
  g.DrawLine(&track, start, y, w - 40, y);
  g.DrawLine(&played, start, y, end, y);
  SolidBrush white(Color(255, 255, 255)), soft(Color(211, 198, 231));
  g.FillEllipse(&white, end - 4, y - 4, 8.f, 8.f);
  Font font(L"Segoe UI", 12, FontStyleRegular, UnitPixel);
  StringFormat fmt;
  fmt.SetLineAlignment(StringAlignmentCenter);
  g.DrawString(stamp(player.position).c_str(), -1, &font,
               RectF(left + 39, y + 7, 64, 24), &fmt, &soft);
}
unique_ptr<Bitmap> back;
int locate(float a, float b) {
  for (int i = 0; i < int(hits.size()); i++)
    if (hits[i].box.Contains(a, b))
      return i;
  return -1;
}
LRESULT CALLBACK proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  RECT r;
  GetClientRect(hwnd, &r);
  float w = r.right / dpi, h = r.bottom / dpi;
  float a = GET_X_LPARAM(lp) / dpi, b = GET_Y_LPARAM(lp) / dpi;
  switch (msg) {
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
      reload();
      notice = wp ? L"Some paths could not be read" : L"";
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
        int r = 0, g = 0, b = 0;
        for (int i = 0; i < 640; i += 40)
          for (int j = 0; j < 640; j += 40) {
            Color c;
            cover->GetPixel(i, j, &c);
            r += c.GetR();
            g += c.GetG();
            b += c.GetB();
          }
        tint = Color(24 + r / 430, 10 + g / 430, 52 + b / 430);
      }
      redraw();
    }
    return 0;
  case WM_GETMINMAXINFO:
    ((MINMAXINFO *)lp)->ptMinTrackSize = {LONG((compact ? 365 : 790) * dpi),
                                          LONG(600 * dpi)};
    return 0;
  case WM_DPICHANGED: {
    dpi = HIWORD(wp) / 96.f;
    auto bounds = (RECT *)lp;
    SetWindowPos(win, nullptr, bounds->left, bounds->top,
                 bounds->right - bounds->left, bounds->bottom - bounds->top,
                 SWP_NOZORDER);
    return 0;
  }
  case WM_SIZE:
    if (searchBox) {
      ShowWindow(searchBox,
                 compact || panel != View::Library ? SW_HIDE : SW_SHOW);
      MoveWindow(searchBox, 62 * dpi, 136 * dpi,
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
    COLORREF c = light ? RGB(248, 246, 252) : RGB(23, 20, 31);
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
    hot = -1;
    redraw();
    return 0;
  case WM_CAPTURECHANGED:
    if (dragKind > 0 && dragKind != 4)
      applyTone();
    dragKind = -1;
    redraw();
    return 0;
  case WM_LBUTTONUP:
    if (dragKind >= 0) {
      int kind = dragKind;
      auto f = sliderPosition(a, b);
      dragKind = -1;
      ReleaseCapture();
      if (!kind && current >= 0) {
        bool paused = active && player.paused;
        play(current, f * now().duration);
        if (paused) {
          player.pause(true);
          desktop::update(now().title, now().artist, false);
          KillTimer(win, 1);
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
      hot = i;
      redraw();
    }
    SetCursor(LoadCursor(nullptr, i < 0 ? IDC_ARROW : IDC_HAND));
    return 0;
  }
  case WM_LBUTTONDOWN:
  case WM_LBUTTONDBLCLK: {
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
      hit.fn((a - hit.box.X) / hit.box.Width);
      if (msg == WM_LBUTTONDBLCLK && hit.role == ROLE_SYSTEM_LISTITEM)
        chooseRow();
    }
    return 0;
  }
  case WM_MOUSEWHEEL:
    keyboard = -1;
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
  case desktop::outputChanged:
    if (panel == View::Settings || panel == View::Outputs) {
      outputs = devices();
      redraw();
    }
    if (wp && device.empty() && active) {
      if (!pure)
        reconfigure();
      else {
        resumeMs = player.position;
        player.cancel();
        active = false;
        KillTimer(win, 1);
        notice = L"Output changed. Press play to resume Pure.";
        desktop::update(L"", L"", false);
        redraw();
      }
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
    HMENU menu = CreatePopupMenu();
    AppendMenu(menu, 0, 1, L"Append to queue");
    if (page == 3) {
      AppendMenu(menu, 0, 2, L"Remove");
      AppendMenu(menu, 0, 3, L"Move up");
      AppendMenu(menu, 0, 4, L"Move down");
    } else
      AppendMenu(menu, 0, 5, L"Edit library tags…");
    POINT pt;
    GetCursorPos(&pt);
    POINT loc = pt;
    ScreenToClient(win, &loc);
    int idx = locate(loc.x / dpi, loc.y / dpi);
    if (idx >= 0 && hits[idx].box.Height == 61)
      hits[idx].fn(0);
    int cmd = TrackPopupMenu(menu, TPM_RETURNCMD, pt.x, pt.y, 0, win, nullptr);
    DestroyMenu(menu);
    if (cmd == 5)
      editTags(false);
    else if (cmd)
      queueEdit(cmd);
    return 0;
  }
  case WM_KEYDOWN:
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
        else if (i)
          hits[keyboard].fn(clamp(normalized(i) + delta * (i >= 10  ? 1.f / 24
                                                           : i == 5 ? .1f
                                                                    : .02f),
                                  0.f, 1.f));
        else if (current >= 0)
          play(current, clamp(player.position.load() + 5000 * delta, 0,
                              max(0, now().duration - 1)));
        redraw();
        return 0;
      }
      keyboard = -1;
      redraw();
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
      if (wp == VK_ESCAPE || wp == VK_BACK)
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
        (GetKeyState(VK_CONTROL) & 0x8000) && current >= 0) {
      play(current,
           clamp(player.position.load() + (wp == VK_LEFT ? -5000 : 5000), 0,
                 max(0, now().duration - 1)));
      return 0;
    }
    if (wp == VK_DELETE && page == 3)
      queueEdit(2);
    if (wp == 'Q')
      queueEdit(1);
    if (wp >= '1' && wp <= '4') {
      drill.reset();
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
      selected = clamp(selected + (wp == VK_DOWN ? 1 : -1), 0,
                       max(0, int(rows.size()) - 1));
      scrollRow = clamp(scrollRow, max(0, selected - visible + 1), selected);
      redraw();
    }
    if (wp == 'F')
      SetFocus(searchBox);
    if (wp == 'O')
      add(picker());
    if (wp == 'S')
      settings();
    return 0;
  case WM_TIMER:
    if (wp == 2) {
      if (animating < 0 || GetTickCount64() - switched >= 135) {
        animating = -1;
        KillTimer(win, 2);
      }
      redraw();
      return 0;
    }
    if (!active)
      return 0;
    if (int i = firstTrack + player.advance.load();
        current != i && i < int(queueList.size())) {
      current = i;
      desktop::update(now().title, now().artist, true);
      redraw();
      artwork(now());
      SetWindowText(win, (now().title + L"   •   Lilium").c_str());
    }

    if (player.finished) {
      active = false;
      KillTimer(win, 1);
      notice = player.error;
      desktop::update(L"", L"", false);
      if (notice.empty())
        nextSong(1, true);
    }
    if (!active || dragKind >= 0 || panel == View::Path)
      redraw();
    else {
      RECT strip{0, LONG((h - 155) * dpi), r.right, LONG((h - 112) * dpi)};
      InvalidateRect(win, &strip, FALSE);
    }
    return 0;
  case WM_PAINT: {
    PAINTSTRUCT ps;
    auto dc = BeginPaint(hwnd, &ps);
    if (r.right && r.bottom) {
      bool full =
          !back || back->GetWidth() != r.right || back->GetHeight() != r.bottom;
      if (full)
        back = make_unique<Bitmap>(r.right, r.bottom);
      {
        Graphics g(back.get());
        g.ScaleTransform(dpi, dpi);
        if (!full && ps.rcPaint.top == LONG((h - 155) * dpi) &&
            ps.rcPaint.bottom == LONG((h - 112) * dpi))
          progress(g, w, h);
        else
          paint(g, w, h);
      }
      Graphics(dc).DrawImage(back.get(), 0, 0);
    }
    EndPaint(hwnd, &ps);
    return 0;
  }
  case updates::message:
    updates::finish();
    redraw();
    return 0;
  case WM_CLOSE:
    if (writing) {
      MessageBox(win, L"Please wait for the tag update to finish.", L"Lilium",
                 MB_OK);
      return 0;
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
  win = CreateWindow(wc.lpszClassName, L"Lilium",
                     WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT,
                     CW_USEDEFAULT, 1060 * dpi, 740 * dpi, nullptr, nullptr,
                     inst, nullptr);
  searchBox = CreateWindow(L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                           0, 0, 0, 0, win, nullptr, inst, nullptr);
  HFONT font = CreateFont(-16 * dpi, 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET, 0,
                          0, 5, 0, L"Segoe UI");
  SendMessage(searchBox, WM_SETFONT, (WPARAM)font, 1);
  SendMessage(searchBox, 0x1501, TRUE, (LPARAM)L"Search music");
  DragAcceptFiles(win, TRUE);
  SendMessage(win, WM_SIZE, 0, 0);
  if (W(args) == L"--soak")
    return benchmark(began, true);
  if (W(args) == L"--bench")
    return benchmark(began);
  if (W(args) == L"--verify-controls") {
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
    return 0;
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
    effects.depth = true;
    effects.graphic = true;
    effects.bands = profiles[1];
    for (auto p :
         {View::Sound, View::Settings, View::Updates, View::Equalizer}) {
      panel = p;
      if (p == View::Settings)
        outputs = devices();
      light = p == View::Settings;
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
    light = true;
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
    light = false;
    compact = true;
    panel = View::Library;
    Bitmap mini(390, 610);
    {
      Graphics g(&mini);
      paint(g, 390, 610);
    }
    if (mini.Save(L"mini.png", &png, nullptr) != Ok)
      return 3;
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
      render();
      SendMessage(win, WM_KEYDOWN, 'A', 0);
      render();
      if (panel != View::Sound || entries.size() != 6 ||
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
      invokeOption(5);
      render();
      if (panel != View::Equalizer)
        return 23;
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
        return MAKELPARAM(int((box.X + box.Width / 2) * dpi), int(y * dpi));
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
      render();
      return 0;
    };
    smokeResult = verify();
    SendMessage(win, WM_KEYDOWN, '2', 0);
    SendMessage(win, WM_KEYDOWN, '1', 0);
    PostMessage(win, WM_CLOSE, 0, 0);
  }
  MSG msg;
  while (GetMessage(&msg, nullptr, 0, 0) > 0) {
    if (msg.hwnd == searchBox && msg.message == WM_KEYDOWN &&
        (msg.wParam == VK_TAB || msg.wParam == VK_RETURN ||
         msg.wParam == VK_ESCAPE))
      SetFocus(win);
    else {
      TranslateMessage(&msg);
      DispatchMessage(&msg);
    }
  }
  try {
    persist();
  } catch (...) {
    MessageBox(win, L"Session save failed", L"Lilium", 0);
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
  DeleteObject(font);
  GdiplusShutdown(token);
  CoUninitialize();
  return smokeResult;
}
