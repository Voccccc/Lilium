// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Keep this copy paired with Processor, Live, Space and the decoder's
// per-track ReplayGain handling. Each disclosure is independent of DSP state.
enum class Guide {
  None,
  Restore,
  Clarity,
  Depth,
  Space,
  Balance,
  Replay,
  Equalizer,
  Signature,
  Parametric
};
struct Explanation {
  const wchar_t *action, *advice;
};
inline Explanation explain(Guide id) {
  switch (id) {
  case Guide::Restore:
    return {
        L"When treble is weak, sound near 6.3 kHz is used to generate faint "
        L"higher tones. Restore backs off during sharp attacks.",
        L"Try it on dull recordings. The new tones can add sparkle, but "
        L"lost detail cannot be recovered."};
  case Guide::Clarity:
    return {L"A broad 2.2 dB lift around 3.6 kHz brings out consonants, guitar "
            L"picks and the start of each note.",
            L"Try it when a voice sits too far back. Bright headphones can "
            L"make S sounds more prominent."};
  case Guide::Depth:
    return {L"Adds a broad lift around 75 Hz, up to 9 dB. Both channels ease "
            L"back together when peaks get too high.",
            L"Try it for more weight in bass and kick drums. Lower the bass "
            L"level if the beat starts to mask the vocal."};
  case Guide::Space:
    return {L"Brings out differences between channels near 920 Hz and 3.9 kHz "
            L"while keeping centered sounds steady.",
            L"Try it when instruments feel crowded on headphones. It eases off "
            L"on wide recordings and leaves mono alone."};
  case Guide::Balance:
    return {L"Follows the average energy of both channels and slowly adjusts "
            L"their volume together by up to about 4 dB.",
            L"Try it for quiet listening. It narrows the contrast between soft "
            L"and loud passages."};
  case Guide::Replay:
    return {L"Reads the track gain tag and applies one volume adjustment for "
            L"the song. Quiet and loud parts get the same adjustment.",
            L"Useful for mixed playlists. Untagged tracks get no adjustment. "
            L"Large boosts can clip."};
  case Guide::Signature:
    return {L"Signature fits up to eight filters to a measured or estimated "
            L"tonal profile. It reserves peak space on both sides of A/B. "
            L"Manual EQ stays saved.",
            L"Try a target or another model from the same group. Fit and pads "
            L"matter. EQ cannot copy imaging, distortion or isolation."};
  case Guide::Equalizer:
    return {L"Choose Signature for headphone correction or Manual EQ to shape "
            L"the sound "
            L"with ten bands and presets. Only one tab processes audio.",
            L"Try small cuts for a harsh or boomy sound. Boosts can trigger "
            L"peak protection and lower the overall level."};
  case Guide::Parametric:
    return {L"Shapes one range around a frequency you choose. Gain sets the "
            L"boost or cut. Higher Q affects a narrower range.",
            L"Try a narrow cut for a ringing note. This filter stacks with the "
            L"ten bands, so large boosts can distort."};
  default:
    return {L"", L""};
  }
}

struct Disclosure {
  Guide selected = Guide::None;
  double opened = -1;
  bool reveal = false;
  void reset() {
    selected = Guide::None;
    opened = -1;
    reveal = false;
    frames.stop(12);
  }
  void toggle(Guide id) {
    if (selected == id) {
      reset();
      return;
    }
    selected = id;
    reveal = true;
    if (motionAllowed()) {
      opened = secondsNow();
      frames.start(12);
    } else
      opened = -1;
  }
  float progress() const {
    return opened < 0 ? 1.f : motionEase((secondsNow() - opened) / .22);
  }
} disclosure;

// Measure and paint with identical device-pixel font metrics. No layout or
// text measurement work is needed while the disclosure is closed.
float explanationBlock(Graphics &g, Guide id, float left, float y, Color body,
                       Color secondary, float reveal, bool paint) {
  if (id == Guide::None)
    return 0;
  auto text = explain(id);
  PointF bounds[] = {{44, y}, {left - 34, y + 14}};
  g.TransformPoints(CoordinateSpaceDevice, CoordinateSpaceWorld, bounds, 2);
  float scale = (bounds[1].Y - bounds[0].Y) / 14.f;
  float x = roundf(bounds[0].X), top = roundf(bounds[0].Y);
  float width = roundf(bounds[1].X) - x;
  auto state = g.Save();
  g.ResetTransform();
  g.SetPageUnit(UnitPixel);
  g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
  Font font(L"Segoe UI", roundf(scale * 14), FontStyleRegular, UnitPixel);
  StringFormat fmt;
  fmt.SetFormatFlags(StringFormatFlagsLineLimit);
  float start = top;
  auto paragraph = [&](const wchar_t *s, Color c) {
    RectF area(x, top, width, 1000 * scale), extent;
    g.MeasureString(s, -1, &font, area, &fmt, &extent);
    if (paint) {
      SolidBrush brush(mixColor(surface(), c, reveal));
      g.DrawString(s, -1, &font, area, &fmt, &brush);
    }
    top += ceilf(extent.Height);
  };
  paragraph(text.action, body);
  top += roundf(6 * scale);
  paragraph(text.advice, secondary);
  if (paint) {
    Pen rule(mixColor(surface(), highlight(), reveal * .65f), max(1.f, scale));
    float rx = roundf(x - 12 * scale);
    g.DrawLine(&rule, rx, start + 3 * scale, rx, top - 3 * scale);
  }
  g.Restore(state);
  return (top - start) / scale + 16;
}
