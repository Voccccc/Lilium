// SPDX-License-Identifier: GPL-3.0-only
#pragma once

// Moon lily. Paired cubic strokes share a single, gently bowed stem.
void moonLily(Graphics &g, float x, float y, float width, Color bg,
              Color accent, bool pale) {
  auto state = g.Save();
  g.TranslateTransform(x, y);
  g.ScaleTransform(width / 160, width / 160);
  Color ivory =
      mixColor(accent, pale ? Color(100, 43, 99) : Color(255, 249, 231), .72f);
  Color leaf = mixColor(bg, accent, .54f);
  Color pollen = pale ? Color(156, 92, 29) : Color(246, 208, 143);
  Pen stalk(leaf, 2.3f), thread(pollen, 1.1f);
  g.DrawBezier(&stalk, 76, 97, 117, 128, 72, 177, 106, 225);
  auto blade = [&](Color tint, PointF start, PointF a, PointF b, PointF tip,
                   PointF c, PointF d) {
    GraphicsPath path;
    path.AddBezier(start, a, b, tip);
    path.AddBezier(tip, c, d, start);
    SolidBrush brush(tint);
    g.FillPath(&brush, &path);
  };
  blade(leaf, {94, 154}, {101, 120}, {136, 129}, {148, 98}, {148, 137},
        {113, 135});
  blade(leaf, {96, 193}, {73, 174}, {45, 185}, {23, 145}, {62, 167}, {74, 145});
  blade(mixColor(bg, accent, .34f), {100, 214}, {100, 187}, {140, 186},
        {142, 151}, {149, 199}, {121, 190});
  blade(mixColor(bg, accent, .82f), {77, 102}, {51, 72}, {77, 44}, {50, 22},
        {96, 34}, {94, 72});
  blade(leaf, {77, 102}, {71, 60}, {116, 60}, {126, 24}, {134, 68}, {102, 82});
  blade(accent, {77, 102}, {34, 98}, {51, 62}, {6, 54}, {45, 40}, {73, 72});
  blade(ivory, {77, 102}, {100, 69}, {129, 83}, {149, 61}, {139, 102},
        {106, 108});
  blade(mixColor(accent, ivory, .62f), {77, 102}, {48, 83}, {17, 94}, {8, 116},
        {35, 103}, {48, 129});
  blade(mixColor(leaf, accent, .8f), {77, 102}, {110, 95}, {111, 121},
        {137, 111}, {115, 139}, {83, 132});
  SolidBrush gold(pollen);
  for (auto p :
       {PointF(45, 64), PointF(61, 53), PointF(84, 49), PointF(97, 64)}) {
    g.DrawBezier(&thread, PointF(77, 100), PointF(77, 83),
                 PointF(p.X + 8, p.Y + 6), p);
    g.FillEllipse(&gold, p.X - 2.7f, p.Y - 1.7f, 5.4f, 3.4f);
  }
  for (auto p :
       {PointF(26, 26), PointF(98, 16), PointF(48, 138), PointF(148, 42)}) {
    float a = p.X == 26 ? 7.f : 4.f;
    PointF star[] = {{p.X, p.Y - a},        {p.X + 1, p.Y - 1},
                     {p.X + a * .72f, p.Y}, {p.X + 1, p.Y + 1},
                     {p.X, p.Y + a},        {p.X - 1, p.Y + 1},
                     {p.X - a * .72f, p.Y}, {p.X - 1, p.Y - 1}};
    g.FillPolygon(&gold, star, 8);
  }
  g.Restore(state);
}
namespace verse {
// Eduard Moerike, Gedichte (1877), p. 65. Public domain.
// https://de.wikisource.org/wiki/Elfenlied
static constexpr const wchar_t *german[] = {
    L"Bei Nacht im Dorf der Wächter rief:",
    L"Elfe!",
    L"Ein ganz kleines Elfchen im Walde schlief –",
    L"Wohl um die Elfe! –",
    L"Und meint’, es rief ihm aus dem Thal",
    L"Bei seinem Namen die Nachtigall,",
    L"Oder Silpelit hätt’ ihm gerufen.",
    L"Reibt sich der Elf’ die Augen aus,",
    L"Begibt sich vor sein Schneckenhaus,",
    L"Und ist als wie ein trunken Mann,",
    L"Sein Schläflein war nicht voll gethan,",
    L"Und humpelt also tippe tapp",
    L"Durch’s Haselholz in’s Thal hinab,",
    L"Schlupft an der Mauer hin so dicht,",
    L"Da sitzt der Glühwurm, Licht an Licht.",
    L"„Was sind das helle Fensterlein?",
    L"Da drin wird eine Hochzeit sein:",
    L"Die Kleinen sitzen bei’m Mahle,",
    L"Und treiben’s in dem Saale.",
    L"Da guck’ ich wohl ein wenig ’nein!“",
    L"– Pfui, stößt den Kopf an harten Stein!",
    L"Elfe, gelt, du hast genug?",
    L"Gukuk! Gukuk!"};
static constexpr const wchar_t *english[] = {
    L"The watchman called through village night,",
    L"“Eleven!”",
    L"A little elf slept in the wood,",
    L"At just eleven.",
    L"He thought the nightingale below",
    L"Had called him by his name, or so",
    L"Had Silpelit, his friend.",
    L"He rubbed his eyes and crept outside",
    L"The snail shell where he slept.",
    L"He swayed as though he’d drunk too much,",
    L"His nap was scarcely done.",
    L"Tip-tap he stumbled through the hazel,",
    L"Down into the valley,",
    L"And slipped along the garden wall",
    L"Where glowworms shone, light upon light.",
    L"“What little windows, all ablaze!",
    L"They must be having a wedding!",
    L"The little folk are feasting,",
    L"And dancing in the hall.",
    L"I’ll take a peep inside!”",
    L"Thump! His head struck stone.",
    L"Had enough, little elf?",
    L"Cuckoo! Cuckoo!"};

static_assert(std::size(german) == std::size(english));

double started = 0, nextPaint = 0;
constexpr double fadeOut = .34, reveal = .88, letter = .032, credit = .85;

double elapsed() { return started ? secondsNow() - started : 1e6; }
void finish() {
  started = nextPaint = 0;
  frames.stop(8);
}
void begin() {
  finish();
  if (motionAllowed()) {
    started = secondsNow();
    frames.start(8);
  }
}
struct Page {
  array<int, 23> visible{};
  float attribution = 0;
  double next = 0;
};
Page layout(double time, bool de) {
  Page page;
  auto lines = de ? german : english;
  double at = reveal;
  for (size_t i = 0; i < page.visible.size(); ++i) {
    int length = int(wcslen(lines[i]));
    if (time < at) {
      page.next = at;
      return page;
    }
    page.visible[i] = min(length, 1 + int((time - at) / letter));
    if (page.visible[i] < length) {
      page.next = at + page.visible[i] * letter;
      return page;
    }
    at += length * letter;
    at += (i == 3 || i == 6 || i == 14 || i == 19 || i == 21) ? .46 : .095;
  }
  page.attribution = motionEase((time - at) / credit);
  return page;
}
} // namespace verse
