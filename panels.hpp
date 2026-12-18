#include "poem.hpp"
// SPDX-License-Identifier: GPL-3.0-only
#include "explain.hpp"
#include "headphones.hpp"
#include "signature.hpp"
#include "updates.hpp"
enum class View {
  Library,
  Settings,
  About,
  Updates,
  Sound,
  Equalizer,
  Parametric,
  Playlists,
  Outputs,
  Path,
  Files,
  Import
};
View panel = View::Library, soundParent = View::Library;
int animating = -1;
double switched = 0;
float dragFraction = -1;
int dragKind = -1;
RectF dragBounds;
constexpr array<array<float, 10>, 4> profiles{
    {{},
     {3, 3, 2, 1, 0, 0, -1, -1, 0, 0},
     {-2, -2, -1, 0, 1, 2, 3, 2, 0, -1},
     {-1, -1, 0, 0, 0, 1, 1, 2, 3, 2}}};
constexpr const wchar_t *profileNames[] = {L"Flat", L"Warm", L"Vocals",
                                           L"Bright"};
constexpr const wchar_t *bandLabels[] = {L"31", L"62", L"125", L"250", L"500",
                                         L"1k", L"2k", L"4k",  L"8k",  L"16k"};
// The DSP gets one preset change. Only the painted positions interpolate.
struct PresetSlide {
  array<float, 10> from{};
  double start = -1;
  static constexpr double duration = .24;
  auto values(double now) const {
    auto v = effects.bands;
    if (start >= 0 && now < start + duration) {
      float t = motionEase((now - start) / duration);
      for (size_t i = 0; i < v.size(); ++i)
        v[i] = from[i] + (v[i] - from[i]) * t;
    }
    return v;
  }
  void finish() {
    if (start >= 0)
      frames.stop(9);
    start = -1;
  }
  void select(int k, double now, bool animate) {
    from = values(now);
    effects.bands = profiles[k];
    effects.graphic = true;
    if (animate && from != effects.bands) {
      start = now;
      frames.start(9);
    } else
      finish();
  }
} presetSlide;
float sliderPosition(float a, float b) {
  return clamp(dragKind >= 10
                   ? 1.f - (b - dragBounds.Y - 8) / (dragBounds.Height - 16)
                   : (a - dragBounds.X) / dragBounds.Width,
               0.f, 1.f);
}
float parameter(int i) {
  return i == 1 ? effects.frequency : i == 2 ? effects.gain : effects.q;
}
float normalized(int i) {
  if (i == 6)
    return effects.tuning.amount / 100.f;
  if (i == 5)
    return effects.depthAmount / 10;
  if (i >= 10)
    return (effects.bands[i - 10] + 12) / 24;
  auto v = parameter(i);
  return i == 2   ? (v + 24) / 48
         : i == 1 ? logf(v / 20) / logf(1000)
                  : logf(v / .1f) / logf(200);
}
void adjust(int i, float f) {
  if (i == 6) {
    auto &t = effects.tuning;
    int next = int(roundf(f * 100));
    if (next != t.amount) {
      t.amount = next;
      t.compare = false;
      t.refresh();
      phones.glide();
    }
    return;
  }
  if (i == 5) {
    effects.depthAmount = roundf(f * 10);
    return;
  }
  if (i >= 10) {
    presetSlide.finish();
    effects.bands[i - 10] = roundf(f * 24) - 12;
    effects.graphic = true;
    return;
  }
  float v = i == 2   ? roundf((f * 48 - 24) * 2) / 2
            : i == 1 ? roundf(20 * powf(1000, f))
                     : roundf(powf(200, f)) / 10;
  if (i == 1)
    effects.frequency = v;
  else if (i == 2)
    effects.gain = v;
  else
    effects.q = v;
  effects.eq = true;
}
int panelFocus = -1, panelTop = 0, panelVisible = 1;
struct Option {
  W name, detail;
  int value;
  function<void()> action;
  Guide guide = Guide::None;
};
vector<Option> entries;
Devices outputs;
vector<pair<W, W>> saved;
void openPanel(View p) {
  if (compact && p != View::Library) {
    compact = false;
    SetWindowPos(win, nullptr, 0, 0, 1060 * dpi, 740 * dpi,
                 SWP_NOMOVE | SWP_NOZORDER);
  }
  animating = -1;
  if (p == View::Sound && panel != View::Equalizer && panel != View::Sound)
    soundParent = panel;
  if (p != panel) {
    presetSlide.finish();
    phones.show(Headphones::Home);
    disclosure.reset();
    signature.settle();
    signature.target = Signature::shape(effects, pure);
    verse::finish();
    logoClicks = 0;
    startMotion(p != View::Library && p != View::About ? 8 : 0);
  }
  panel = p;
  panelTop = 0;
  panelFocus = -1;
  if (p == View::Settings || p == View::Outputs)
    outputs = devices();
  if (p == View::Playlists) {
    saved.clear();
    prefs.sql("SELECT name,term FROM smart ORDER BY name COLLATE NOCASE", {},
              [](auto r) { saved.emplace_back(r[0], r[1]); });
  }
  SetFocus(win);
  ShowWindow(searchBox, p == View::Library && !compact ? SW_SHOW : SW_HIDE);
  redraw();
}
void importFolder(bool once) {
  if (!folder(once))
    return;
  page = 0;
  drill.reset();
  query.clear();
  SetWindowTextW(searchBox, L"");
  filterRows();
  openPanel(View::Library);
}
void settings() {
  openPanel(panel == View::Settings ? View::Library : View::Settings);
}
void backPanel() {
  if (panel == View::Equalizer && phones.page != Headphones::Home) {
    phones.back();
    redraw();
    return;
  }
  if (panel == View::Sound) {
    openPanel(soundParent);
    return;
  }
  openPanel(panel == View::Parametric  ? View::Equalizer
            : panel == View::Equalizer ? View::Sound
            : panel == View::About || panel == View::Updates ||
                    panel == View::Files || panel == View::Path ||
                    panel == View::Outputs || panel == View::Sound
                ? View::Settings
                : View::Library);
}
void reconfigure() {
  if (active) {
    bool paused = player.paused;
    play(current, player.position);
    if (paused) {
      player.pause(true);
      desktop::update(now().title, now().artist, false);
      KillTimer(win, 1);
    }
  }
  redraw();
}
void applyTone() {
  if (active && !pure && (!player.ready || !player.live.change(effects)))
    reconfigure();
  redraw();
}
void togglePure() {
  if (!pure &&
      MessageBox(
          win,
          L"Pure sends audio at its original level and bypasses volume and "
          L"sound effects. Lower your hardware volume before continuing.",
          L"Use exclusive output?", MB_OKCANCEL | MB_ICONINFORMATION) != IDOK)
    return;
  pure = !pure;
  reconfigure();
}
W number(float x) {
  wchar_t b[30];
  swprintf(b, 30, L"%.6g", x);
  return b;
}
W buildOptions() {
  entries.clear();
  auto row = [](W name, W detail, function<void()> fn, int value = -1) {
    entries.push_back({name, detail, value, fn});
  };
  auto go = [&](W name, W detail, View p) {
    row(name, detail, [p] { openPanel(p); });
  };
  auto flag = [&](W name, W detail, bool *value, Guide guide) {
    row(
        name, detail,
        [value] {
          *value = !*value;
          if (!pure && (value == &effects.restore || value == &effects.replay))
            reconfigure();
          else
            applyTone();
        },
        *value);
    entries.back().guide = guide;
  };
  switch (panel) {
  case View::Settings: {
    W currentOutput = L"Disconnected";
    for (auto &[id, name] : outputs)
      if (id == device)
        currentOutput = name;
    go(L"Lilium Acoustics",
       pure ? L"Bypassed in Pure mode" : L"Tone, bass and listening levels",
       View::Sound);
    go(L"Audio output", currentOutput, View::Outputs);
    row(L"Pure mode", L"Exclusive playback at the original level", togglePure,
        pure);
    go(L"Signal path", L"Inspect the current audio stream", View::Path);
    row(
        L"Restart with Previous", L"After 3 seconds, press twice to go back",
        [] { restartFirst = !restartFirst; }, restartFirst);
    go(L"Music library", L"Folders, cover art and tags", View::Files);
    go(L"Playlists", L"Saved searches and queue files", View::Playlists);
    row(
        L"Light appearance", L"Use a lighter library background",
        [] {
          light = !light;
          updatePalette(false);
          InvalidateRect(searchBox, nullptr, TRUE);
          redraw();
        },
        light);
    row(
        L"Dynamic color", L"Match the player to the album cover",
        [] {
          dynamicColor = !dynamicColor;
          updatePalette();
          InvalidateRect(searchBox, nullptr, TRUE);
          redraw();
        },
        dynamicColor);
    row(
        L"Vector", L"Let the seek bar move with the music",
        [] {
          player.visualize = !player.visualize;
          syncVector();
          redraw();
        },
        player.visualize.load());
    if (player.visualize) {
      constexpr const wchar_t *levels[] = {L"Gentle", L"Balanced", L"Vivid"};
      row(L"Vector reactivity",
          W(levels[reactivity]) + L"   ·   Click to change", [] {
            reactivity = (reactivity + 1) % 3;
            redraw();
          });
    }
    go(L"About Lilium", updates::current, View::About);
    go(L"Software updates", W(L"Lilium ") + updates::current, View::Updates);
    return L"Settings";
  }
  case View::About:
    return logoClicks >= 7 ? L"Elfenlied" : L"About";
  case View::Updates:
    return L"Software updates";
  case View::Import:
    row(L"Import folder", L"Add music from this folder and its subfolders",
        [] { importFolder(true); });
    row(L"Add a file", L"Choose a song, playlist or cue sheet", [] {
      auto path = picker();
      if (path.empty())
        return;
      openPanel(View::Library);
      add(path);
    });
    row(L"Watch a folder", L"Import now and follow changes automatically",
        [] { importFolder(false); });
    return L"Add music";
  case View::Files:
    if (excludedCount)
      row(L"Restore removed music",
          to_wstring(excludedCount) + L" removed from the library", [] {
            restoreMusic(true);
            redraw();
          });
    row(L"Import folder", L"Include subfolders without watching for changes",
        [] { importFolder(true); });
    row(L"Watch a folder", L"Keep music in this folder up to date",
        [] { importFolder(false); });
    row(
        L"Online artwork", L"Use release IDs with Cover Art Archive",
        [] {
          online = !online;
          if (current >= 0)
            artwork(now());
          redraw();
        },
        online);
    if (online)
      row(
          L"Find missing releases", L"Send album and artist to MusicBrainz",
          [] {
            searchReleases = !searchReleases;
            if (current >= 0)
              artwork(now());
            redraw();
          },
          searchReleases);
    row(L"Choose artwork", L"Set a cover for the current track", [] {
      if (current < 0) {
        MessageBox(win, L"Choose a track first.", L"Artwork", MB_OK);
        return;
      }
      auto p = picker(true);
      if (!p.empty()) {
        prefs.sql("REPLACE INTO covers VALUES(?,?)", {now().path, p});
        artwork(now());
      }
    });
    row(L"Edit track", L"Change the selected track’s details",
        [] { editTags(false); });
    row(L"Edit matching tracks",
        to_wstring(rows.size()) + L" results in the current view",
        [] { editTags(true); });
    return L"Music library";
  case View::Outputs:
    for (auto &[id, name] : outputs)
      row(
          name,
          id.empty() ? L"Follow Windows playback settings" : L"Use this device",
          [key = id] {
            device = key;
            reconfigure();
            openPanel(View::Settings);
          },
          device == id);
    return L"Audio output";
  case View::Sound:
    flag(L"Restore", L"Bring out delicate high notes", &effects.restore,
         Guide::Restore);
    flag(L"Clarity", L"Give vocals a little more presence", &effects.clarity,
         Guide::Clarity);
    flag(L"Depth", L"Add warmth and weight to bass", &effects.depth,
         Guide::Depth);
    if (effects.depth)
      row(L"Bass level   " + to_wstring(int(effects.depthAmount)) + L" / 10",
          L"Reset to 5", [] {
            effects.depthAmount = 5;
            applyTone();
          });
    flag(L"Space", L"Open up stereo detail on headphones", &effects.space,
         Guide::Space);
    flag(L"Balance", L"Smooth out changes in loudness", &effects.balance,
         Guide::Balance);
    flag(L"ReplayGain", L"Use the level stored in each track", &effects.replay,
         Guide::Replay);
    go(L"Equalizer",
       effects.tuning.enabled()
           ? L"Signature   ·   " + hp::title(effects.tuning.source)
           : L"Signature and manual EQ",
       View::Equalizer);
    entries.back().guide = Guide::Equalizer;
    return L"Lilium Acoustics";
  case View::Equalizer:
    return L"Equalizer";
  case View::Parametric: {
    flag(L"Parametric EQ", L"Apply your custom tone settings", &effects.eq,
         Guide::Parametric);
    auto param = [&](W name, W desc, float *value, float lo, float hi, W unit) {
      row(name + L"    " + number(*value) + unit, desc, [=] {
        auto text = ask(name + L"   (" + number(lo) + L" to " + number(hi) +
                            unit + L")",
                        number(*value));
        if (text.empty())
          return;
        wchar_t *end;
        float v = wcstof(text.c_str(), &end);
        if (*end || !(v >= lo && v <= hi)) {
          MessageBox(win, L"Enter a number within the shown range.",
                     name.c_str(), MB_OK);
          return;
        }
        *value = v;
        effects.eq = true;
        applyTone();
      });
    };
    param(L"Frequency", L"Choose which notes to adjust", &effects.frequency, 20,
          20000, L" Hz");
    param(L"Gain", L"Cut or boost the selected range", &effects.gain, -24, 24,
          L" dB");
    param(L"Width (Q)", L"Lower values affect a wider range", &effects.q, .1,
          20, L"");
    row(L"Reset", L"Return to a flat response", [] {
      effects.eq = false;
      effects.frequency = 1000;
      effects.q = 1;
      effects.gain = 0;
      applyTone();
    });
    return L"Parametric EQ";
  }
  case View::Playlists:
    row(L"Open a playlist", L"Add M3U, M3U8 or CUE tracks to the queue", [] {
      auto file = picker();
      if (!file.empty()) {
        add(file);
        openPanel(View::Library);
      }
    });
    row(L"Save queue", to_wstring(queueList.size()) + L" tracks   ·   M3U8",
        exportList);
    row(L"Save current search", query.empty() ? L"All music" : query, [] {
      auto name = ask(L"Name this smart playlist");
      if (!name.empty()) {
        prefs.sql("REPLACE INTO smart VALUES(?,?)", {name, query});
        openPanel(View::Playlists);
      }
    });
    for (auto &[name, term] : saved)
      row(name, term.empty() ? L"All music" : term, [key = term] {
        drill.reset();
        page = 0;
        SetWindowText(searchBox, key.c_str());
        filterRows();
        openPanel(View::Library);
      });
    return L"Playlists";
  case View::Path: {
    if (!active || !player.ready) {
      row(L"No active stream",
          notice.empty() ? L"Play a track to see its signal path" : notice, {},
          -2);
      return L"Signal path";
    }
    W text = player.description();
    while (!text.empty()) {
      auto pos = text.find(L'\n');
      row(text.substr(0, pos), L"", {}, -2);
      if (pos == W::npos)
        break;
      text.erase(0, pos + 1);
    }
    row(pure ? L"Direct PCM" : L"Windows shared output",
        pure ? L"Device output has not been measured"
             : L"Windows may change the signal",
        {}, -2);
    row(L"Buffer starvation",
        to_wstring(player.drops.load()) + L" observations", {}, -2);
    return L"Signal path";
  }
  default:
    return {};
  }
}
void invokeOption(int index) {
  if (index >= 0 && index < int(entries.size())) {
    auto f = entries[index].action;
    BOOL motion = FALSE;
    SystemParametersInfo(SPI_GETCLIENTAREAANIMATION, 0, &motion, 0);
    if (motion && entries[index].value >= 0) {
      animating = index;
      switched = secondsNow() * 1000;
      frames.start(2);
    }
    if (f)
      f();
  }
}
