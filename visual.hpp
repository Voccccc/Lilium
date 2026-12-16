// SPDX-License-Identifier: GPL-3.0-only
bool motionAllowed();
int captionPressed = 0, playIndex = -2;
float playLift = 0, playGoal = 0;
void animatePlay(bool hover) {
  if (motionAllowed()) {
    playGoal = hover ? 1 : 0;
    SetTimer(win, 6, 16, nullptr);
  }
}
bool dynamicColor = false;
int logoClicks = 0, captionHot = -1;
HFONT searchFont = nullptr;
unique_ptr<Bitmap> portrait;
int captionPixels() { return lroundf(36 * dpi); }
bool motionAllowed() {
  BOOL on = FALSE;
  SystemParametersInfo(SPI_GETCLIENTAREAANIMATION, 0, &on, 0);
  return on;
}
ULONGLONG motionStart = 0;
float slide = 0, tabFrom = 0;
void startMotion(float distance) {
  slide = distance;
  tabFrom = page;
  motionStart = 0;
  if (motionAllowed()) {
    motionStart = GetTickCount64();
    SetTimer(win, 4, 16, nullptr);
  }
}
float easeRemaining() {
  if (!motionStart)
    return 0;
  float x = max(0.f, 1 - (GetTickCount64() - motionStart) / 180.f);
  return x * x * x;
}
void syncVector() {
  if (player.visualize && active && !player.paused && !IsIconic(win))
    SetTimer(win, 5, 33, nullptr);
  else
    KillTimer(win, 5);
}
Color mixColor(Color a, Color b, float t) {
  auto blend = [&](int x, int y) { return BYTE(x + (y - x) * t); };
  return Color(blend(a.GetR(), b.GetR()), blend(a.GetG(), b.GetG()),
               blend(a.GetB(), b.GetB()));
}
bool themed() { return dynamicColor && cover; }
Color surface() {
  Color base = light ? Color(248, 246, 252) : Color(23, 20, 31);
  return themed() ? mixColor(base, tint, light ? .065f : .10f) : base;
}
Color highlight() {
  if (!themed())
    return light ? Color(108, 52, 171) : Color(204, 164, 255);
  int lo = min({tint.GetR(), tint.GetG(), tint.GetB()}),
      hi = max({tint.GetR(), tint.GetG(), tint.GetB()});
  auto channel = [&](int value) {
    return BYTE((value - lo) * 255 / max(hi - lo, 32));
  };
  Color hue(channel(tint.GetR()), channel(tint.GetG()), channel(tint.GetB()));
  return mixColor(hue, light ? Color(0, 0, 0) : Color(255, 255, 255),
                  light ? .56f : .67f);
}
Color glowStart() {
  return themed() ? mixColor(Color(15, 12, 30), tint, .39f)
                  : Color(88, 43, 145);
}
Color glowEnd() {
  return themed() ? mixColor(Color(10, 7, 21), tint, .13f) : Color(23, 14, 44);
}
void wave(Graphics &g, float start, float end, float y, float width) {
  if (!player.visualize || !active || player.paused)
    return;
  static array<float, 48> smooth{};
  array<PointF, 50> pts{};
  pts[0] = {start, y};
  pts[49] = {start + width, y};
  for (int i = 0; i < 48; i++) {
    float target =
        sqrtf(min(1.f, 1.7f * player.envelope[i].load(memory_order_relaxed)));
    smooth[i] += (target - smooth[i]) * (target > smooth[i] ? .49f : .19f);
    pts[i + 1] = {start + width * (i + 1) / 49,
                  y + (i % 2 ? 1 : -1) * smooth[i] * 8.4f};
  }
  Pen faint(Color(138, 255, 255, 255), 1.55f),
      bright(Color(234, 255, 255, 255), 1.6f);
  g.DrawCurve(&faint, pts.data(), 50, .48f);
  auto state = g.Save();
  g.SetClip(RectF(start, y - 10, end - start, 20), CombineModeIntersect);
  g.DrawCurve(&bright, pts.data(), 50, .48f);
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
  Font font(L"Segoe UI", 13, FontStyleRegular, UnitPixel);
  StringFormat fmt;
  fmt.SetFormatFlags(StringFormatFlagsNoWrap);
  fmt.SetTrimming(StringTrimmingEllipsisCharacter);
  fmt.SetLineAlignment(StringAlignmentCenter);
  W text = current < 0 ? L"Lilium" : L"Lilium   ·   " + now().title;
  g.DrawString(text.c_str(), -1, &font, RectF(39, 0, width - 184, 36), &fmt,
               &ink);
  Pen rule(Color(42, 154, 140, 184));
  g.DrawLine(&rule, 0.f, 35.5f, width, 35.5f);
  for (int i = 0; i < 3; i++) {
    float x = width - 23 - 46 * i;
    if (captionHot == i) {
      SolidBrush hover(i ? Color(50, 168, 151, 198) : Color(191, 43, 69));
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
