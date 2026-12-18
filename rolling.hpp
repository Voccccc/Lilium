// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// A constant-speed middle section with a short acceleration and braking
// distance. The return trip reads the same curve backwards.
inline double travelOffset(double seconds, double distance) {
  if (distance <= 0 || seconds <= 0)
    return 0;
  constexpr double hold = 1.85;
  double run = max(1.2, distance / 33. + .46);
  double t = fmod(seconds, 2 * (hold + run));
  bool back = t >= hold + run;
  if (back)
    t -= hold + run;
  t = clamp(t - hold, 0., run);
  constexpr double ramp = .46;
  double x = t < ramp         ? .5 * t * t / ramp
             : t > run - ramp ? run - ramp - .5 * (run - t) * (run - t) / ramp
                              : t - ramp / 2;
  double f = x / (run - ramp);
  return distance * (back ? 1 - f : f);
}

// One bounded transparent glyph strip per moving line. Rebuild only when
// its text, scale or color changes, or when we pan beyond the cached tile.
struct RollingLine {
  W text;
  int pixels = 0, width = 0, extent = 0, tile = 0;
  ARGB ink = 0;
  double epoch = 0;
  float offset = 0, scale = 1;
  vector<ARGB> pixelsIn, pixelsOut;
  unique_ptr<Bitmap> glyphs, strip;
  // The Y coordinate never changes. Blend only the two neighbouring
  // horizontal samples of each premultiplied pixel.
  static void slideRow(const ARGB *src, ARGB *dst, int count, unsigned f) {
    constexpr unsigned rb = 0x00ff00ff;
    for (int i = 0; i < count; ++i) {
      unsigned a = src[i], b = src[i + 1];
      unsigned lo = ((a & rb) * (256 - f) + (b & rb) * f) >> 8;
      unsigned hi = ((a >> 8 & rb) * (256 - f) + (b >> 8 & rb) * f);
      dst[i] = (lo & rb) | (hi & ~rb);
    }
  }
  // Fade only a clipped edge. Both ends become fully legible at their stops.
  static ARGB attenuate(ARGB pixel, unsigned gain) {
    constexpr unsigned rb = 0x00ff00ff;
    return ((((pixel & rb) * gain) >> 8) & rb) |
           ((((pixel >> 8) & rb) * gain) & ~rb);
  }
  bool moving() const { return extent > width && width > 0; }
  bool advance(double now) {
    float next =
        float(travelOffset(now - epoch, (extent - width) / scale)) * scale;
    if (next == offset)
      return false;
    offset = next;
    return true;
  }
  void draw(Graphics &g, const W &s, float a, float y, float span, float size,
            Color color, bool bold, bool motion, double now) {
    PointF p[] = {{a, y}, {a + span, y + size}};
    g.TransformPoints(CoordinateSpaceDevice, CoordinateSpaceWorld, p, 2);
    int left = lroundf(p[0].X), viewport = lroundf(p[1].X) - left;
    int px = lroundf(p[1].Y - p[0].Y);
    bool changed = (motion && extent == 0) || text != s || pixels != px ||
                   width != viewport;
    auto state = g.Save();
    g.ResetTransform();
    g.SetPageUnit(UnitPixel);
    if (changed || !motion) {
      text = s;
      width = viewport;
      pixels = px;
      scale = px / size;
      epoch = now;
      offset = 0;
      glyphs.reset();
      strip.reset();
      extent = 0;
      if (motion && !s.empty() && width > 0) {
        Font font(L"Segoe UI", px, bold ? FontStyleBold : FontStyleRegular,
                  UnitPixel);
        StringFormat fmt;
        fmt.SetFormatFlags(StringFormatFlagsNoWrap);
        RectF measure;
        g.SetTextRenderingHint(TextRenderingHintAntiAlias);
        if (g.MeasureString(s.c_str(), -1, &font, PointF(0, 0), &fmt,
                            &measure) == Ok)
          extent = int(ceilf(measure.Width));
      }
    }
    if (moving()) {
      advance(now);
      int height = 2 * px;
      if (!glyphs || ink != color.GetValue() || offset < tile ||
          offset + width > tile + glyphs->GetWidth()) {
        int length = min(extent, max(2 * width, 1024));
        tile = clamp(int(offset) - (length - width) / 2, 0, extent - length);
        glyphs.reset();
        pixelsIn.assign((length + 1) * height, 0);
        glyphs = make_unique<Bitmap>(length, height, 4 * (length + 1),
                                     PixelFormat32bppPARGB,
                                     reinterpret_cast<BYTE *>(pixelsIn.data()));
        if (!strip) {
          pixelsOut.resize(width * height);
          strip = make_unique<Bitmap>(
              width, height, 4 * width, PixelFormat32bppPARGB,
              reinterpret_cast<BYTE *>(pixelsOut.data()));
        }
        ink = color.GetValue();
        Graphics cache(glyphs.get());
        cache.Clear(Color(0, 0, 0, 0));
        cache.SetTextRenderingHint(TextRenderingHintAntiAlias);
        Font font(L"Segoe UI", px, bold ? FontStyleBold : FontStyleRegular,
                  UnitPixel);
        StringFormat fmt;
        fmt.SetFormatFlags(StringFormatFlagsNoWrap);
        fmt.SetLineAlignment(StringAlignmentCenter);
        SolidBrush brush(color);
        cache.DrawString(
            s.c_str(), -1, &font,
            RectF(-float(tile), 0, float(extent + px), float(height)), &fmt,
            &brush);
      }
      int top = lroundf(p[0].Y) - px;
      int stride = glyphs->GetWidth() + 1;
      float pos = clamp(offset - tile, 0.f, float(stride - 1 - width));
      unsigned f = unsigned((pos - int(pos)) * 256);
      int fade = min(width / 2, int(12 * scale));
      float lf = clamp(offset / max(1, fade), 0.f, 1.f);
      float rf = clamp((extent - width - offset) / max(1, fade), 0.f, 1.f);
      for (int i = 0; i < height; ++i) {
        auto row = pixelsOut.data() + i * width;
        slideRow(pixelsIn.data() + i * stride + int(pos), row, width, f);
        for (int j = 0; j < fade; ++j) {
          float fall = 256 * (1 - motionEase(float(j) / fade));
          row[j] = attenuate(row[j], 256 - unsigned(lf * fall));
          row[width - 1 - j] =
              attenuate(row[width - 1 - j], 256 - unsigned(rf * fall));
        }
      }
      g.DrawImage(strip.get(), left, top, width, height);
    }
    g.Restore(state);
    if (!moving())
      drawLabel(g, s, a, y, span, size, color, true, bold);
  }
};

struct NowPlayingText {
  RollingLine title, credits;
  float center = 0;
  static float baseline(float right, float height) {
    float side = min(right - 88, height - 319);
    return 66 + (height - 319 - side) * .4f + side + 37;
  }
  void draw(Graphics &g, float w, float h, bool refresh = false) {
    float right = compact ? w : clamp(w * .44f, 370.f, 600.f), left = w - right;
    center = baseline(right, h);
    if (refresh) {
      LinearGradientBrush bg(PointF(left, 0), PointF(w, h), glowStart(),
                             glowEnd());
      auto state = g.Save();
      g.SetSmoothingMode(SmoothingModeNone);
      g.SetCompositingMode(CompositingModeSourceCopy);
      g.FillRectangle(&bg, left + 8, center - 18, right - 16, 65.f);
      g.Restore(state);
    }
    auto track = now();
    auto at = secondsNow();
    bool motion = hasSong() && !prompt.open && motionAllowed();
    title.draw(g, hasSong() ? track.title : L"Lilium", left + 16, center,
               right - 32, 23, displayed[PlaybackText], true, motion, at);
    credits.draw(g,
                 !notice.empty() ? notice
                 : !hasSong()    ? L"Choose a track to begin"
                                 : details(track),
                 left + 10, center + 31, right - 20, 15, displayed[5], false,
                 motion, at);
    if ((title.moving() || credits.moving()) && !IsIconic(win))
      frames.start(10);
    else
      frames.stop(10);
  }
  RECT region(float w) const {
    float right = compact ? w : clamp(w * .44f, 370.f, 600.f);
    return {LONG((w - right + 8) * dpi),
            captionPixels() + LONG((center - 18) * dpi),
            LONG(ceilf((w - 8) * dpi)),
            captionPixels() + LONG(ceilf((center + 47) * dpi))};
  }
  void tick(float w) {
    if (IsIconic(win) || prompt.open) {
      frames.stop(10);
      return;
    }
    auto t = secondsNow();
    bool a = title.advance(t), b = credits.advance(t);
    if (a || b) {
      auto rect = region(w);
      InvalidateRect(win, &rect, FALSE);
    }
  }
} rolling;
