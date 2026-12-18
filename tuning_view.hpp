// SPDX-License-Identifier: GPL-3.0-only
#pragma once
void tuningView(Graphics &g, float width, float h, Color ink, Color sub,
                Color accent, auto &hit, auto &label) {
  auto &t = effects.tuning;
  const float m = 28, r = width - m, span = r - m, mid = width / 2;
  Pen divider(opacity(displayed[GridLine], 55), 1);
  auto rule = [&](float y) { g.DrawLine(&divider, m, y, r, y); };
  auto button = [&](float x, float y, float w, W name, function<void()> act) {
    hit(x, y - 20, w, 40, act);
    hits.back().name = name;
  };
  if (phones.page != Headphones::Home) {
    bool target = phones.page == Headphones::Target;
    bool brands = phones.brands();
    W heading = !phones.brand.empty() ? phones.brand
                : brands              ? L"Browse by brand"
                : target              ? L"Target or headphone"
                                      : L"Your headphones";
    label(heading, m, 143, span - 80, 18, ink, false, true);
    W backText = !phones.brand.empty()       ? L"‹ Brands"
                 : target && phones.browsing ? L"‹ Targets"
                                             : L"Cancel";
    button(r - 76, 143, 76, backText, backPanel);
    label(backText, r - 76, 143, 76, 14, accent, true);
    W placeholder = !phones.brand.empty() ? L"Search within " + phones.brand
                    : target && !phones.browsing
                        ? L"Search targets or compatible models"
                        : L"Search brand, series or model";
    label(phones.query.empty() ? placeholder : phones.query, m, 187, span - 46,
          15, phones.query.empty() ? sub : ink);
    button(r - 38, 187, 38, L"Clear search", [] {
      phones.query.clear();
      phones.search();
      redraw();
    });
    if (phones.query.empty()) {
      Pen lens(accent, 1.7f);
      g.DrawEllipse(&lens, r - 27, 179.f, 12.f, 12.f);
      g.DrawLine(&lens, r - 17, 189.f, r - 11, 195.f);
    } else
      label(L"×", r - 38, 187, 38, 20, accent, true);
    rule(209);
    float step = brands ? 44.f
                 : target && !phones.browsing && phones.query.empty()
                     ? clamp((h - 260) / 6, 47.f, 55.f)
                     : 55.f;
    phones.visible = max(1, int((h - 260) / step));
    phones.move(0);
    int total = int(phones.list.size());
    if (!total)
      label(L"No matches. Try a shorter model name.", m, 260, span, 15, sub,
            true);
    for (int k = phones.first; k < min(total, phones.first + phones.visible);
         k++) {
      int i = phones.list[k];
      float y = 211 + step * (k - phones.first + .5f);
      if (k == phones.cursor && keyboard < 0) {
        SolidBrush selected(opacity(accent, 23));
        g.FillRectangle(&selected, m - 7, y - step / 2 + 1, span + 14,
                        step - 2);
      }
      bool browse = i == Headphones::browse;
      W name = browse   ? L"Browse by brand"
               : brands ? W(hp::models[i].brand)
                        : hp::targetName(i);
      hit(m - 7, y - step / 2 + 1, span + 14, step - 2, [i] {
        keyboard = hot = -1;
        if (phones.choose(i))
          applyTone();
        else
          redraw();
      });
      hits.back().name = name;
      if (brands) {
        int n = phones.counts[k];
        W count = to_wstring(n) + (n == 1 ? L" profile" : L" profiles");
        hits.back().name += L"   " + count;
        label(name, m, y, span - 120, 16, ink, false, true);
        label(count, r - 112, y, 88, 13, sub, true);
        label(L"›", r - 18, y, 20, 21, accent, true);
        continue;
      }
      W info;
      if (browse) {
        info = L"Match another headphone’s tonal balance";
        label(L"›", r - 18, y, 20, 21, accent, true);
      } else if (i < 0) {
        const wchar_t *hints[] = {L"Full low end and clear vocals",
                                  L"Even balance with less bass",
                                  L"Fuller lows and softer highs",
                                  L"Extra low bass", L"More upper detail"};
        info = hints[-1 - i];
      } else {
        auto &model = hp::models[i];
        info = W(model.brand) + L"   ·   " + model.series + L"   ·   " +
               (model.direct ? L"SBAF measurement" : L"AutoEq estimate");
      }
      label(name, m, y - 10, span, name.size() > 39 ? 13 : 15, ink, false,
            true);
      label(info, m, y + 11, span, 12, sub);
    }
    if (total) {
      label(to_wstring(phones.first + 1) + L" – " +
                to_wstring(min(total, phones.first + phones.visible)) +
                L"  /  " + to_wstring(total),
            m, h - 24, span - 100, 13, sub);
      if (total > phones.visible)
        for (int d : {-1, 1}) {
          float x = r - (d == 1 ? 42 : 90);
          button(x, h - 24, 42, d == 1 ? L"Next page" : L"Previous page", [d] {
            phones.first =
                clamp(phones.first + d * phones.visible, 0,
                      max(0, int(phones.list.size()) - phones.visible));
            phones.cursor = phones.first;
            keyboard = -1;
            redraw();
          });
          label(d == 1 ? L"↓" : L"↑", x, h - 24, 42, 17, accent, true);
        }
    }
    return;
  }
  bool info = disclosure.selected == Guide::Signature;
  bool ready = t.enabled();
  float cx = r - 13;
  Pen edge(accent, 1.3f);
  SolidBrush dot(accent);
  g.DrawEllipse(&edge, cx - 8, 90.f, 16.f, 16.f);
  g.FillEllipse(&dot, cx - 1, 94.f, 2.f, 2.f);
  g.DrawLine(&edge, cx, 97.5f, cx, 102.f);
  button(cx - 18, 98, 36, L"About Signature", [] {
    disclosure.toggle(Guide::Signature);
    redraw();
  });
  hits.back().guide = Guide::Signature;
  auto row = [&](float y, W header, W value, Headphones::Page p) {
    hit(m - 6, y - 30, span + 12, 60, [p] {
      phones.show(p);
      keyboard = hot = -1;
      redraw();
    });
    hits.back().name = header + L" " + value;
    label(header, m, y - 12, span, 12, sub);
    label(value, m, y + 10, span - 28, value.size() > 35 ? 14 : 17, ink, false,
          true);
    label(L"›", r - 20, y, 20, 24, accent, true);
  };
  row(161, L"Headphones", hp::title(t.source), Headphones::Source);
  rule(194);
  if (ready)
    row(226, L"Target  ·  curve or another headphone", hp::targetName(t.goal),
        Headphones::Target);
  if (info) {
    float y = ready ? 266 : 220;
    explanationBlock(g, Guide::Signature, width, y, ink, sub,
                     disclosure.progress(), true);
    button(m, h - 38, span, L"Close explanation", [] {
      disclosure.reset();
      redraw();
    });
    label(L"Got it", m, h - 38, span, 15, accent, true, true);
    return;
  }
  if (!ready) {
    auto state = g.Save();
    g.TranslateTransform(0.f, h * .52f - 92);
    signature.paint(g, width, false);
    g.Restore(state);
    label(L"Start with your headphones", m, h * .52f + 63, span, 19, ink, true,
          true);
    label(L"Choose a model to tailor its tonal balance.", m, h * .52f + 97,
          span, 14, sub, true);
    label(pure ? L"Pure bypasses all EQ" : L"Manual EQ is saved separately", m,
          h - 35, span, 13, sub, true);
    return;
  }
  float top = 270, bottom = h - 183, center = (bottom + top) / 2,
        amplitude = (bottom - top) / 2;
  rule(center);
  auto correction = phones.sample();
  if (phones.began < 0)
    correction = t.plan.correction;
  // Both lines share one vertical scale and the same log-frequency grid.
  double range = 8;
  auto &model = hp::models[t.source];
  for (int k = 0; k < 55; k++) {
    double v = model.db10[k] * .1;
    range = max({range, abs(v), abs(v + correction[k])});
  }
  for (int j = 0; j <= 6; j++) {
    PointF points[55];
    for (int k = 0; k < 55; k++) {
      double v = .1 * model.db10[k] + j / 6. * correction[k];
      points[k] = {m + span * k / 54, center - float(v / range) * amplitude};
    }
    Pen stroke(j == 0   ? sub
               : j == 6 ? accent
                        : opacity(accent, 34),
               j == 6   ? (t.compare ? 1.f : 2.f)
               : j == 0 ? (t.compare ? 2.f : 1.25f)
                        : .8f);
    g.DrawCurve(&stroke, points, 55, .32f);
  }
  label(L"Bass", m, bottom + 14, 70, 12, sub);
  label(L"Midrange", mid - 55, bottom + 14, 110, 12, sub, true);
  label(L"Treble", r - 45, bottom + 14, 48, 12, sub);
  label(L"Intensity", m, h - 128, span - 65, 15, ink, false, true);
  label(to_wstring(t.amount) + L"%", r - 54, h - 128, 60, 14, accent, true);
  float thumb = m + span * normalized(6);
  Pen track(opacity(sub, 100), 3), level(accent, 3);
  g.DrawLine(&track, m, h - 101, r, h - 101);
  g.DrawLine(&level, m, h - 101, thumb, h - 101);
  g.FillEllipse(&dot, thumb - 6, h - 107, 12.f, 12.f);
  hits.push_back({RectF(m, h - 119, span, 36),
                  [](float f) {
                    adjust(6, f);
                    applyTone();
                  },
                  L"Signature intensity", ROLE_SYSTEM_SLIDER, 6});
  for (int i = 0; i < 2; i++) {
    float x = m + i * span / 2;
    bool on = t.compare == (i == 0);
    W name = i ? L"B   Corrected" : L"A   Original";
    button(x, h - 61, span / 2, name, [i] {
      effects.tuning.compare = i == 0;
      applyTone();
    });
    label(name, x, h - 61, span / 2, 14, i ? accent : sub, true, on);
    if (on) {
      Pen mark(i ? accent : sub, 2);
      g.DrawLine(&mark, x + 10, h - 42, x + span / 2 - 10, h - 42);
    }
  }
  label(pure           ? L"Pure bypasses all EQ"
        : model.direct ? L"SBAF   ·   Relative response"
                       : L"AutoEq   ·   Estimated relative response",
        m, h - 20, span, 12, sub, true);
}
