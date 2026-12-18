// SPDX-License-Identifier: GPL-3.0-only
#pragma once

// This ornament follows the switches only. There is no audio tap or meter.
struct Signature {
  using Shape = array<float, 10>;
  Shape from{}, target{};
  double began = -1;
  static constexpr double duration = .38;
  static Shape shape(const acoustics::Settings &s, bool bypass) {
    if (bypass)
      return {};
    auto &t = s.tuning;
    auto bend = [&](int k) {
      return t.enabled() && !t.compare ? float(t.plan.correction[k] / 10) : 0.f;
    };
    return {float(s.restore),
            float(s.clarity),
            s.depth ? .45f + .055f * s.depthAmount : 0.f,
            float(s.space),
            float(s.balance),
            float(s.replay),
            float(t.enabled() ? t.plan.count && !t.compare : s.graphic || s.eq),
            bend(10),
            bend(32),
            bend(47)};
  }
  Shape sample(double now) const {
    if (began < 0)
      return target;
    auto values = target;
    float u = motionEase((now - began) / duration);
    for (size_t i = 0; i < values.size(); ++i)
      values[i] = from[i] + u * (target[i] - from[i]);
    return values;
  }
  void settle() {
    began = -1;
    frames.stop(11);
  }
  void retarget(Shape next, double now, bool animate) {
    if (target == next)
      return;
    from = sample(now);
    target = next;
    if (animate) {
      began = now;
      frames.start(11);
    } else
      settle();
  }
  static float ordinate(float u, float layer, Shape settings) {
    auto [detail, edge, depth, space, balance, replay, equalizer, lows, mids,
          highs] = settings;
    // Taper to a hairline at both ends, with two offset ridges. Narrower
    // ridges and the etched inner ripples are softened by Balance.
    constexpr float pi = std::numbers::pi_v<float>;
    float t = (u - .5f) * (1 - .17f * space);
    float envelope = sinf(pi * u);
    float phase = 2 * pi * (1.35f * t + .105f * layer + .025f);
    float main = sinf(phase);
    phase += .11f * equalizer * sinf(3 * phase);
    float definition = (.14f + .21f * edge) * (1 - .70f * balance);
    float ribbon = main * (.77f + .19f * depth) + definition * sinf(2 * phase);
    ribbon +=
        detail * .106f * (1 - .45f * balance) * sinf(6 * phase + layer * 1.8f);
    ribbon += .15f * (lows * (1 - u) * (1 - u) + 2 * mids * u * (1 - u) +
                      highs * u * u);
    return .93f * envelope *
           (ribbon + .20f * layer * (1 + depth + .43f * replay));
  }
  void paint(Graphics &g, float width, bool small) {
    auto now = secondsNow();
    auto next = shape(effects, pure);
    if (next != target)
      retarget(next, now, motionAllowed() && !IsIconic(win));
    auto values = sample(now);
    float y = small ? 79 : 92, amplitude = small ? 10 : 17.4f;
    float inset = 38 + width * .053f * (1 - values[3]);
    Color color = mixColor(highlight(), displayed[Ornament], .32f);
    Pen tick(opacity(color, 115), .8f);
    Pen lead(opacity(color, 58), .8f);
    for (float x : {30.f, width - 30.f}) {
      g.DrawLine(&tick, x, y - 3, x, y + 3);
      bool first = x < width * .5f;
      g.DrawLine(&lead, first ? x + 4 : x - 4, y, first ? inset : width - inset,
                 y);
    }
    int layers = small ? 3 : 5;
    for (int j = -layers; j <= layers; ++j) {
      float layer = float(j) / layers;
      array<PointF, 145> path;
      for (int k = 0; k < int(path.size()); ++k) {
        float u = float(k) / (path.size() - 1);
        path[k] = {inset + u * (width - 2 * inset),
                   y + amplitude * ordinate(u, layer, values)};
      }
      Pen stroke(opacity(color, j == 0 ? 210 : BYTE(62 + 52 * abs(layer))),
                 j == 0 ? 1.35f : .88f);
      g.DrawLines(&stroke, path.data(), int(path.size()));
    }
  }
} signature;
