// SPDX-License-Identifier: GPL-3.0-only
#pragma once

// A still, cut-paper profile. All paths are in a 160 by 232 design space.
void nana(Graphics &g, float x, float y, float width, Color bg, Color accent,
          bool pale) {
  auto state = g.Save();
  g.TranslateTransform(x, y);
  g.ScaleTransform(width / 160, width / 160);
  Color rose(226, 137, 166), blush(251, 186, 199), shade(175, 90, 128),
      ivory(255, 248, 235);
  Color ink = pale ? Color(83, 53, 84) : Color(53, 36, 65);
  auto shape = [&](Color c, PointF start, initializer_list<PointF> controls) {
    GraphicsPath path;
    auto p = controls.begin();
    for (; p != controls.end(); p += 3) {
      path.AddBezier(start, p[0], p[1], p[2]);
      start = p[2];
    }
    path.CloseFigure();
    SolidBrush b(c);
    g.FillPath(&b, &path);
  };
  // Crescent and scattered four-point lights above the upturned face.
  auto star = [&](float a, float b, float r) {
    SolidBrush brush(accent);
    PointF pts[] = {{a, b - r},        {a + r * .18f, b - r * .19f},
                    {a + r * .68f, b}, {a + r * .18f, b + r * .19f},
                    {a, b + r},        {a - r * .18f, b + r * .19f},
                    {a - r * .68f, b}, {a - r * .18f, b - r * .19f}};
    g.FillPolygon(&brush, pts, 8);
  };
  star(18, 45, 8);
  star(45, 16, 4);
  star(11, 72, 3);
  star(132, 39, 5);
  shape(accent, {63, 48},
        {{76, 18}, {117, 13}, {141, 49}, {114, 21}, {85, 22}, {63, 48}});
  // Back of the bob and a dark ribbon that echoes the lily leaves.
  shape(shade, {47, 71},
        {{95, 24},
         {145, 63},
         {142, 116},
         {141, 139},
         {147, 149},
         {157, 153},
         {137, 157},
         {127, 150},
         {120, 142},
         {126, 157},
         {138, 164},
         {142, 165},
         {89, 179},
         {54, 149},
         {47, 71}});
  shape(ink, {124, 93},
        {{135, 81},
         {149, 83},
         {158, 78},
         {153, 91},
         {145, 100},
         {133, 100},
         {149, 103},
         {153, 119},
         {154, 127},
         {142, 120},
         {130, 114},
         {124, 93}});
  // White horns with narrow shadows at their roots.
  shape(ivory, {45, 74},
        {{42, 59}, {49, 43}, {54, 39}, {55, 48}, {65, 55}, {69, 60}});
  shape(ivory, {105, 61},
        {{115, 56}, {123, 48}, {128, 43}, {132, 59}, {128, 68}, {124, 74}});
  shape(blush, {117, 65},
        {{126, 60}, {126, 52}, {128, 44}, {132, 61}, {128, 68}, {124, 74}});
  // Neck, cheek, nose and chin are one unbroken contour.
  shape(ivory, {49, 77},
        {{44, 85},  {43, 91},   {40, 96},   {36, 100}, {25, 102}, {24, 105},
         {24, 107}, {30, 109},  {33, 110},  {35, 122}, {41, 127}, {48, 134},
         {54, 141}, {69, 130},  {73, 136},  {78, 144}, {77, 156}, {68, 168},
         {87, 175}, {106, 164}, {112, 154}, {99, 148}, {98, 122}, {109, 95},
         {99, 67},  {63, 62},   {49, 77}});
  shape(rose, {73, 134},
        {{86, 127}, {94, 117}, {96, 108}, {95, 128}, {87, 140}, {77, 148}});
  shape(ink, {41, 96},
        {{50, 95}, {57, 91}, {61, 86}, {57, 96}, {49, 100}, {41, 96}});
  shape(shade, {36, 117},
        {{40, 116}, {42, 116}, {45, 114}, {43, 118}, {39, 119}, {36, 117}});
  // Swept fringe with negative-space slivers.
  shape(rose, {25, 90},
        {{38, 49},   {81, 38},   {112, 58},  {139, 75},  {126, 123}, {145, 142},
         {124, 140}, {114, 124}, {112, 116}, {111, 130}, {115, 140}, {121, 147},
         {96, 144},  {78, 123},  {78, 92},   {73, 99},   {70, 109},  {70, 117},
         {64, 106},  {65, 86},   {73, 73},   {60, 83},   {48, 86},   {37, 85},
         {48, 81},   {53, 76},   {55, 72},   {43, 82},   {33, 85},   {25, 90}});
  shape(blush, {30, 83},
        {{46, 52}, {84, 42}, {109, 58}, {77, 48}, {64, 67}, {30, 83}});
  shape(blush, {85, 67},
        {{83, 92}, {90, 119}, {108, 137}, {81, 123}, {74, 89}, {85, 67}});
  shape(shade, {99, 73},
        {{118, 91}, {111, 121}, {134, 137}, {105, 121}, {112, 97}, {99, 73}});
  // Folded collar, open silhouette and two fine folds.
  shape(ink, {14, 228},
        {{40, 212},
         {40, 180},
         {68, 158},
         {88, 170},
         {104, 153},
         {112, 149},
         {142, 164},
         {133, 202},
         {155, 228},
         {119, 218},
         {63, 239},
         {14, 228}});
  shape(accent, {32, 223},
        {{46, 201},
         {47, 177},
         {68, 158},
         {81, 166},
         {99, 160},
         {112, 149},
         {108, 166},
         {80, 177},
         {64, 178},
         {49, 191},
         {52, 208},
         {32, 223}});
  shape(bg, {71, 171},
        {{84, 182}, {116, 178}, {130, 199}, {115, 183}, {81, 187}, {71, 171}});
  shape(accent, {111, 187},
        {{94, 192}, {83, 214}, {85, 225}, {79, 214}, {89, 192}, {111, 187}});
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
float ease(double v) {
  float t = clamp(float(v), 0.f, 1.f);
  return t * t * (3 - 2 * t);
}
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
  page.attribution = ease((time - at) / credit);
  return page;
}
} // namespace verse
