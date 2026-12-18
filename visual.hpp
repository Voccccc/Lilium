// SPDX-License-Identifier: GPL-3.0-only
// A single one-shot clock shares 60 Hz deadlines across active transitions.
// Sleep indefinitely when there is nothing to animate.
class FrameClock {
  using Clock = chrono::steady_clock;
  Clock::time_point next{};
  HANDLE timer =
      CreateWaitableTimerExW(nullptr, nullptr, 0x2, TIMER_ALL_ACCESS);
  unsigned mask = 0;

public:
  FrameClock() {
    if (!timer)
      timer = CreateWaitableTimer(nullptr, FALSE, nullptr);
  }
  ~FrameClock() {
    if (timer)
      CloseHandle(timer);
  }
  void schedule() {
    auto now = Clock::now();
    constexpr auto step = chrono::nanoseconds(16666667);
    next += step;
    if (next <= now)
      next += step * ((now - next) / step + 1);
    LARGE_INTEGER due{};
    due.QuadPart = -max<long long>(
        1,
        chrono::duration_cast<chrono::nanoseconds>(next - now).count() / 100);
    if (timer && !SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)) {
      CloseHandle(timer);
      timer = nullptr;
    }
  }
  void start(int id) {
    if (!mask) {
      next = Clock::now();
      schedule();
    }
    mask |= 1u << id;
  }
  void stop(int id) {
    mask &= ~(1u << id);
    if (!mask && timer)
      CancelWaitableTimer(timer);
  }
  void waitSample() {
    if (timer)
      WaitForSingleObject(timer, INFINITE);
    else
      Sleep(16);
    schedule();
  }
  bool message(MSG &msg) {
    for (;;) {
      if (mask) {
        auto result = MsgWaitForMultipleObjectsEx(
            timer ? 1 : 0, &timer, timer ? INFINITE : 16, QS_ALLINPUT,
            MWMO_INPUTAVAILABLE);
        if (result == (timer ? WAIT_OBJECT_0 : WAIT_TIMEOUT)) {
          schedule();
          for (int id : {2, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13})
            if (mask & (1u << id))
              SendMessage(win, WM_TIMER, id, 0);
          UpdateWindow(win);
        }
        if (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE))
          return msg.message != WM_QUIT;
      } else
        return GetMessage(&msg, nullptr, 0, 0) > 0;
    }
  }
};
FrameClock frames;
int reactivity = 1;
double secondsNow() {
  return chrono::duration<double>(
             chrono::steady_clock::now().time_since_epoch())
      .count();
}
bool motionAllowed();
int captionPressed = 0, playIndex = -2;
float playLift = 0, playGoal = 0;
void animatePlay(bool hover) {
  if (motionAllowed()) {
    playGoal = hover ? 1 : 0;
    frames.start(6);
  }
}
bool dynamicColor = true;
bool germanPoem = false;
int logoClicks = 0, captionHot = -1;
HFONT searchFont = nullptr;

int captionPixels() { return lroundf(36 * dpi); }
bool motionAllowed() {
  BOOL on = FALSE;
  SystemParametersInfo(SPI_GETCLIENTAREAANIMATION, 0, &on, 0);
  return on;
}
float motionEase(double v) {
  float t = clamp(float(v), 0.f, 1.f);
  return t * t * (3 - 2 * t);
}
double motionStart = 0;
float slide = 0, tabFrom = 0;
void startMotion(float distance) {
  slide = distance;
  tabFrom = page;
  motionStart = 0;
  if (motionAllowed()) {
    motionStart = secondsNow() * 1000;
    frames.start(4);
  }
}
float easeRemaining() {
  if (!motionStart)
    return 0;
  float x = max(0.f, float(1 - (secondsNow() * 1000 - motionStart) / 180.f));
  return x * x * x;
}
void syncVector() {
  if (player.visualize && active && !player.paused && !IsIconic(win))
    frames.start(5);
  else
    frames.stop(5);
}
Color mixColor(Color a, Color b, float t) {
  auto blend = [&](int x, int y) { return BYTE(x + (y - x) * t); };
  return Color(blend(a.GetR(), b.GetR()), blend(a.GetG(), b.GetG()),
               blend(a.GetB(), b.GetB()));
}
bool themed() { return dynamicColor && cover; }
Color targetSurface() {
  Color base = light ? Color(248, 246, 252) : Color(23, 20, 31);
  return themed() ? mixColor(base, tint, light ? .065f : .10f) : base;
}
Color artworkHue() {
  int lo = min({tint.GetR(), tint.GetG(), tint.GetB()}),
      hi = max({tint.GetR(), tint.GetG(), tint.GetB()});
  auto channel = [&](int value) {
    return BYTE((value - lo) * 255 / max(hi - lo, 32));
  };
  return Color(channel(tint.GetR()), channel(tint.GetG()),
               channel(tint.GetB()));
}
Color targetHighlight() {
  if (!themed())
    return light ? Color(108, 52, 171) : Color(204, 164, 255);
  auto hue = artworkHue();
  return mixColor(hue, light ? Color(0, 0, 0) : Color(255, 255, 255),
                  light ? .56f : .67f);
}
Color targetStart() {
  return themed() ? mixColor(Color(15, 12, 30), tint, .39f)
                  : Color(88, 43, 145);
}
Color targetEnd() {
  return themed() ? mixColor(Color(10, 7, 21), tint, .13f) : Color(23, 14, 44);
}

float luminance(Color c) {
  auto linear = [](float value) {
    float t = value / 255.f;
    return t <= .04045f ? t / 12.92f : powf((t + .055f) / 1.055f, 2.4f);
  };
  return .2126f * linear(c.GetR()) + .7152f * linear(c.GetG()) +
         .0722f * linear(c.GetB());
}
enum PaletteSlot {
  Surface,
  Accent,
  GradientStart,
  GradientEnd,
  PlaybackText,
  PlaybackDetail,
  PlayFace,
  PlayGlyph,
  ModeActive,
  ModeIdle,
  PanelHover,
  Ornament,
  GridLine,
  MutedSwitch,
  PaletteSize
};
using Palette = array<Color, PaletteSize>;
Color opacity(Color c, BYTE a) {
  return Color(a, c.GetR(), c.GetG(), c.GetB());
}
// The brightest endpoint bounds the luminance of the entire RGB gradient.
void ensureContrast(Palette &p) {
  float minimum = 4.5f * (max(luminance(p[2]), luminance(p[3])) + .05f) - .05f;
  for (auto i : {PlaybackText, PlaybackDetail, ModeActive}) {
    Color c = p[i];
    for (int j = 1; j <= 32 && luminance(p[i]) < minimum; ++j)
      p[i] = mixColor(c, Color(255, 255, 255), j / 32.f);
  }
}
Palette targetPalette() {
  Color white(255, 255, 255);
  Palette p = {targetSurface(),
               targetHighlight(),
               targetStart(),
               targetEnd(),
               white,
               Color(211, 198, 231),
               Color(255, 250, 255),
               Color(69, 34, 113),
               white,
               Color(150, 132, 172),
               Color(182, 140, 254),
               Color(169, 112, 240),
               Color(161, 146, 192),
               light ? Color(195, 189, 207) : Color(79, 72, 95)};
  if (themed()) {
    p[4] = mixColor(white, tint, .12f);
    p[5] = mixColor(white, tint, .34f);
    // Playback sits on the dark gradient even in light appearance.
    auto hue = artworkHue();
    p[PlayFace] = mixColor(white, hue, .14f);
    p[PlayGlyph] = mixColor(Color(15, 18, 22), hue, .27f);
    p[ModeActive] = mixColor(white, hue, .39f);
    p[ModeIdle] = mixColor(p[GradientEnd], p[ModeActive], .65f);
    p[PanelHover] = p[Ornament] = p[GridLine] = p[Accent];
    p[MutedSwitch] = mixColor(p[Surface], p[Accent], .30f);
  }
  ensureContrast(p);
  return p;
}
Palette displayed = targetPalette(), origin = displayed,
        destination = displayed;
double fadeStart = 0;
void advancePalette(double now) {
  float t = clamp(float((now - fadeStart) / .48), 0.f, 1.f);
  float eased = t * t * (3 - 2 * t);
  for (size_t i = 0; i < displayed.size(); ++i)
    displayed[i] = mixColor(origin[i], destination[i], eased);
  ensureContrast(displayed);
  if (t >= 1)
    frames.stop(7);
}
void updatePalette(bool animate = true) {
  origin = displayed;
  destination = targetPalette();
  fadeStart = secondsNow();
  if (animate &&
      !equal(origin.begin(), origin.end(), destination.begin(),
             [](Color a, Color b) { return a.GetValue() == b.GetValue(); }) &&
      motionAllowed() && !IsIconic(win))
    frames.start(7);
  else {
    displayed = destination;
    frames.stop(7);
  }
}
Color surface() { return displayed[0]; }
Color highlight() { return displayed[1]; }
Color glowStart() { return displayed[2]; }
Color glowEnd() { return displayed[3]; }
// The curve is the control. Both partial and full paints share the same path.
void rail(Graphics &g, float start, float end, float y, float width,
          bool seek) {
  SolidBrush dot(displayed[PlaybackText]);
  float thumb = y;
  if (!seek || !player.visualize) {
    Pen base(opacity(displayed[PlaybackText], 80), 2),
        played(displayed[PlaybackText], 2);
    g.DrawLine(&base, start, y, start + width, y);
    g.DrawLine(&played, start, y, end, y);
  } else {
    static array<float, 48> smooth{};
    static double last = 0;
    static float phase = 0;
    const auto now = secondsNow();
    float dt = clamp(float(now - last), 0.f, .05f);
    last = now;
    bool running = active && !player.paused;
    float energy = 0;
    for (int i = 0; i < 48; i++) {
      float level = active ? player.envelope[i].load(memory_order_relaxed) : 0;
      float response = reactivity == 0 ? .65f : reactivity == 1 ? 1.f : 1.6f;
      float target = clamp(sqrtf(level) * response * 1.22f, 0.f, 1.f);
      float speed = (target > smooth[i] ? 62.f : 16.f) * response;
      if (!active)
        smooth[i] = 0;
      else if (running)
        smooth[i] += (target - smooth[i]) * (-expm1f(-dt * speed));
      energy += smooth[i];
    }
    if (running)
      phase = fmodf(phase + dt * (3.f + energy * .29f), 12.5663706f);
    array<PointF, 193> pts;
    for (int i = 0; i <= 192; i++) {
      float t = i / 192.f, idx = t * 47;
      int k = min(46, int(idx));
      float f = idx - k;
      f = f * f * (3 - 2 * f);
      float amp = smooth[k] + (smooth[k + 1] - smooth[k]) * f;
      float shape = .77f * sinf(62.832f * t - phase) +
                    .23f * sinf(106.81f * t + phase * 1.5f);
      pts[i] = {start + t * width,
                y + shape * min(1.f, min(t, 1 - t) * 25) * 9.f * amp};
    }
    float index = clamp((end - start) * 192 / width, 0.f, 192.f);
    int i = min(191, int(index));
    thumb = pts[i].Y + (pts[i + 1].Y - pts[i].Y) * (index - i);
    Pen unplayed(opacity(displayed[PlaybackText], 134), 2),
        played(displayed[PlaybackText], 2.3f);
    auto state = g.Save();
    g.SetClip(RectF(end, y - 12, start + width - end + 2, 24),
              CombineModeIntersect);
    g.DrawLines(&unplayed, pts.data(), int(pts.size()));
    g.Restore(state);
    state = g.Save();
    g.SetClip(RectF(start - 2, y - 12, end - start + 2, 24),
              CombineModeIntersect);
    g.DrawLines(&played, pts.data(), int(pts.size()));
    g.Restore(state);
  }
  g.FillEllipse(&dot, end - 4, thumb - 4, 8.f, 8.f);
}
// Snap once in physical pixels, even on fractional monitor scales.
void drawLabel(Graphics &g, const W &str, float x, float y, float width,
               float size, Color c, bool center = false, bool strong = false,
               bool icon = false) {
  if (str.empty() || width <= 0)
    return;
  PointF bounds[] = {{x, y}, {x + width, y + size}};
  g.TransformPoints(CoordinateSpaceDevice, CoordinateSpaceWorld, bounds, 2);
  auto state = g.Save();
  g.ResetTransform();
  g.SetPageUnit(UnitPixel);
  float px = roundf(bounds[1].Y - bounds[0].Y);
  g.SetTextRenderingHint(!icon && size <= 16 ? TextRenderingHintClearTypeGridFit
                                             : TextRenderingHintAntiAlias);
  Font font(icon ? L"Segoe MDL2 Assets" : L"Segoe UI", px,
            strong ? FontStyleBold : FontStyleRegular, UnitPixel);
  SolidBrush brush(c);
  StringFormat fmt;
  fmt.SetFormatFlags(StringFormatFlagsNoWrap);
  fmt.SetTrimming(StringTrimmingEllipsisCharacter);
  fmt.SetAlignment(center ? StringAlignmentCenter : StringAlignmentNear);
  fmt.SetLineAlignment(StringAlignmentCenter);
  float left = roundf(bounds[0].X);
  g.DrawString(
      str.c_str(), -1, &font,
      RectF(left, roundf(bounds[0].Y) - px, roundf(bounds[1].X) - left, 2 * px),
      &fmt, &brush);
  g.Restore(state);
}
void refreshFont() {
  auto next =
      CreateFont(-lroundf(16 * dpi), 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET, 0,
                 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
  if (next) {
    SendMessage(searchBox, WM_SETFONT, (WPARAM)next, TRUE);
    DeleteObject(searchFont);
    searchFont = next;
  }
}
void caption(Graphics &g, float width) {
  g.SetTextRenderingHint(TextRenderingHintAntiAlias);
  g.SetSmoothingMode(SmoothingModeAntiAlias);
  SolidBrush face(surface()),
      ink(light ? Color(45, 39, 56) : Color(243, 238, 254));
  g.FillRectangle(&face, 0.f, 0.f, width, 36.f);
  lily(g, 21, 18, 18, highlight());
  W text = !hasSong() ? L"Lilium" : L"Lilium   ·   " + now().title;
  drawLabel(g, text, 39, 18, width - 184, 13,
            light ? Color(45, 39, 56) : Color(243, 238, 254));
  Pen rule(opacity(displayed[GridLine], 42));
  g.DrawLine(&rule, 0.f, 35.5f, width, 35.5f);
  for (int i = 0; i < 3; i++) {
    float x = width - 23 - 46 * i;
    if (captionHot == i) {
      SolidBrush hover(i ? opacity(displayed[GridLine], 50)
                         : Color(191, 43, 69));
      g.FillRectangle(&hover, x - 23, 0.f, 46.f, 36.f);
    }
    Pen p(!i && captionHot == 0 ? Color(255, 255, 255)
          : light               ? Color(45, 39, 56)
                                : Color(243, 238, 254),
          1.2f);
    if (i == 0) {
      g.DrawLine(&p, x - 5, 13.f, x + 5, 23.f);
      g.DrawLine(&p, x - 5, 23.f, x + 5, 13.f);
    } else if (i == 2)
      g.DrawLine(&p, x - 5, 18.f, x + 5, 18.f);
    else if (IsZoomed(win)) {
      g.DrawRectangle(&p, x - 5, 15.f, 8.f, 8.f);
      g.DrawLine(&p, x - 3, 13.f, x + 5, 13.f);
      g.DrawLine(&p, x + 5, 13.f, x + 5, 21.f);
    } else
      g.DrawRectangle(&p, x - 5, 13.f, 10.f, 10.f);
  }
}
