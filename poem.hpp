// SPDX-License-Identifier: GPL-3.0-only
#pragma once

// A still, layered portrait. All paths are in a 160 by 232 design space.
void nana(Graphics &g, float x, float y, float width, Color /*bg*/,
          Color accent, bool pale) {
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
  star(12, 42, 7);
  star(39, 17, 4);
  star(6, 72, 3);
  star(91, 15, 4);
  shape(accent, {54, 24},
        {{71, 2}, {105, 1}, {122, 23}, {102, 5}, {74, 7}, {54, 24}});

  // Portrait coordinates keep the tilt of the fringe, gaze and ribbon aligned.
  g.TranslateTransform(-17, 22);
  g.ScaleTransform(.288f, .288f);
  Color navy(44, 39, 76), fold(78, 66, 137), silk(135, 119, 191),
      white(255, 255, 255), skin(255, 226, 221), shadow(218, 151, 161),
      berry(140, 51, 99), lash(42, 21, 47);
  auto oval = [&](Color c, float left, float top, float w, float h) {
    SolidBrush brush(c);
    g.FillEllipse(&brush, left, top, w, h);
  };
  // Dress and split sailor collar.
  shape(navy, {70, 688},
        {{136, 579},
         {202, 478},
         {340, 496},
         {434, 429},
         {590, 482},
         {608, 684},
         {477, 643},
         {241, 751},
         {70, 688}});
  shape(
      ink, {111, 672},
      {{180, 632}, {185, 547}, {265, 510}, {196, 585}, {254, 627}, {221, 693}});
  shape(
      fold, {487, 483},
      {{570, 496}, {595, 566}, {608, 684}, {575, 605}, {562, 511}, {487, 483}});
  shape(
      ink, {492, 534},
      {{463, 589}, {492, 607}, {465, 670}, {517, 627}, {474, 608}, {492, 534}});
  shape(skin, {333, 409},
        {{362, 479},
         {345, 521},
         {353, 558},
         {389, 520},
         {423, 481},
         {469, 449},
         {449, 429},
         {474, 374},
         {478, 347}});
  shape(
      shadow, {338, 422},
      {{357, 457}, {356, 478}, {356, 502}, {384, 470}, {440, 457}, {467, 393}});
  shape(ivory, {350, 463},
        {{306, 489},
         {306, 563},
         {272, 617},
         {310, 585},
         {320, 539},
         {352, 565},
         {333, 518},
         {347, 480},
         {350, 463}});
  shape(ivory, {362, 550},
        {{394, 503},
         {426, 463},
         {468, 437},
         {486, 452},
         {502, 465},
         {516, 478},
         {478, 501},
         {462, 571},
         {438, 615}});
  shape(Color(190, 182, 217), {362, 550},
        {{392, 506},
         {427, 465},
         {468, 437},
         {487, 452},
         {501, 465},
         {516, 478},
         {466, 542},
         {424, 581},
         {362, 550}});
  shape(ivory, {347, 564},
        {{361, 568},
         {369, 560},
         {361, 577},
         {359, 610},
         {337, 648},
         {325, 683},
         {300, 684},
         {328, 675},
         {347, 564}});

  // Short layered bob and jaw.
  shape(berry, {161, 184},
        {{224, -14}, {521, 15},  {535, 233}, {540, 336}, {491, 384}, {466, 425},
         {471, 401}, {476, 388}, {479, 377}, {459, 409}, {414, 444}, {369, 453},
         {336, 455}, {337, 462}, {336, 475}, {325, 463}, {314, 450}, {292, 432},
         {258, 418}, {226, 403}, {201, 372}, {201, 394}, {212, 406}, {221, 421},
         {171, 379}, {121, 303}, {161, 184}});
  shape(shadow, {201, 223},
        {{204, 379},
         {240, 431},
         {360, 456},
         {390, 463},
         {454, 398},
         {484, 327},
         {506, 164},
         {338, 120},
         {201, 223}});
  shape(skin, {203, 218},
        {{211, 376},
         {246, 427},
         {360, 450},
         {389, 457},
         {460, 384},
         {478, 313},
         {494, 147},
         {336, 117},
         {203, 218}});

  // Two sizes of the same violet iris, with the highlights facing the verse.
  auto eye = [&](float x, float y, float scale) {
    auto saved = g.Save();
    g.TranslateTransform(x, y);
    g.RotateTransform(-19);
    g.ScaleTransform(scale, 1);
    oval(white, -40, -40, 80, 84);
    oval(lash, -32, -43, 64, 86);
    oval(berry, -27, -39, 54, 78);
    shape(Color(228, 72, 139), {-25, 8},
          {{-10, 28}, {16, 22}, {26, 2}, {26, 49}, {-20, 52}, {-25, 8}});
    oval(lash, -22, -39, 36, 59);
    oval(white, -4, -36, 25, 36);
    oval(white, -24, 12, 12, 16);
    oval(white, -23, -20, 5, 5);
    shape(lash, {-52, -22},
          {{-25, -72},
           {33, -50},
           {49, 5},
           {44, 2},
           {42, 0},
           {40, -2},
           {44, 14},
           {38, 24},
           {30, 30},
           {42, -23},
           {-5, -58},
           {-52, -22}});
    shape(lash, {-33, 32},
          {{-15, 42}, {2, 42}, {29, 32}, {17, 48}, {-13, 46}, {-33, 32}});
    g.Restore(saved);
  };
  eye(264, 323, .77f);
  eye(404, 276, 1);
  oval(Color(95, 255, 145, 161), 257, 375, 40, 14);
  oval(Color(95, 255, 145, 161), 385, 326, 52, 17);
  shape(
      shadow, {322, 355},
      {{325, 363}, {332, 366}, {338, 365}, {335, 379}, {326, 371}, {322, 355}});
  shape(
      berry, {327, 398},
      {{348, 393}, {358, 383}, {378, 379}, {367, 395}, {346, 403}, {327, 398}});
  shape(
      rose, {337, 398},
      {{349, 391}, {355, 389}, {369, 388}, {358, 397}, {348, 400}, {337, 398}});

  // The sweeping bangs break around the eyes.
  shape(
      shade, {155, 190},
      {{191, 55},  {308, 14},  {431, 78},  {559, 135}, {557, 315}, {471, 401},
       {484, 371}, {485, 355}, {486, 344}, {460, 369}, {449, 376}, {434, 383},
       {461, 350}, {466, 334}, {470, 320}, {445, 347}, {431, 353}, {416, 361},
       {447, 329}, {459, 288}, {461, 263}, {408, 248}, {357, 210}, {340, 172},
       {351, 206}, {373, 221}, {387, 235}, {358, 223}, {329, 197}, {309, 178},
       {319, 233}, {337, 268}, {352, 314}, {313, 297}, {273, 255}, {252, 223},
       {256, 244}, {279, 281}, {305, 302}, {265, 284}, {237, 245}, {225, 215},
       {227, 249}, {238, 274}, {248, 300}, {225, 283}, {212, 254}, {203, 236},
       {201, 316}, {219, 370}, {277, 402}, {255, 400}, {239, 393}, {222, 380},
       {235, 410}, {256, 438}, {285, 455}, {225, 439}, {178, 371}, {170, 321},
       {165, 340}, {171, 365}, {177, 381}, {142, 331}, {135, 262}, {155, 190}});
  shape(rose, {151, 285},
        {{138, 109}, {259, 18},  {409, 63},  {469, 80},  {493, 143}, {501, 247},
         {456, 229}, {428, 188}, {408, 162}, {418, 196}, {433, 209}, {462, 245},
         {403, 215}, {382, 171}, {366, 151}, {374, 184}, {394, 207}, {417, 232},
         {335, 184}, {326, 127}, {308, 116}, {309, 186}, {324, 247}, {343, 295},
         {283, 236}, {272, 193}, {251, 165}, {242, 197}, {264, 241}, {274, 259},
         {232, 210}, {222, 187}, {219, 167}, {183, 229}, {190, 329}, {217, 362},
         {177, 319}, {171, 261}, {174, 216}});
  shape(blush, {165, 230},
        {{173, 145}, {218, 85}, {247, 70}, {215, 120}, {187, 161}, {165, 230}});
  shape(blush, {219, 154},
        {{227, 91}, {246, 71}, {257, 61}, {242, 98}, {253, 124}, {255, 150}});
  shape(blush, {278, 129},
        {{267, 112}, {279, 65}, {289, 54}, {279, 92}, {297, 122}, {297, 139}});
  shape(blush, {303, 61},
        {{322, 87}, {334, 102}, {343, 129}, {320, 109}, {310, 88}, {303, 61}});
  shape(blush, {338, 55},
        {{374, 78}, {384, 105}, {396, 130}, {365, 103}, {351, 83}, {338, 55}});
  shape(
      rose, {515, 227},
      {{523, 302}, {491, 324}, {462, 350}, {509, 296}, {493, 266}, {515, 227}});
  shape(
      rose, {179, 314},
      {{197, 365}, {209, 397}, {259, 439}, {208, 411}, {188, 360}, {179, 314}});

  // Small ivory horns framed by indigo ribbon loops.
  shape(navy, {150, 317},
        {{90, 295},
         {85, 207},
         {114, 154},
         {125, 128},
         {152, 124},
         {181, 136},
         {139, 213},
         {146, 269},
         {150, 317}});
  shape(fold, {149, 242},
        {{96, 220}, {97, 155}, {139, 138}, {110, 172}, {165, 182}, {149, 242}});
  shape(
      ivory, {157, 199},
      {{137, 178}, {134, 151}, {139, 135}, {143, 159}, {159, 165}, {167, 170}});
  shape(lash, {170, 265},
        {{173, 196},
         {240, 119},
         {285, 117},
         {369, 107},
         {406, 110},
         {453, 114},
         {468, 138},
         {462, 154},
         {468, 181},
         {347, 147},
         {231, 143},
         {170, 265}});
  shape(fold, {171, 247},
        {{193, 189},
         {217, 160},
         {245, 144},
         {241, 151},
         {242, 163},
         {245, 170},
         {220, 181},
         {192, 218},
         {171, 247}});
  shape(fold, {294, 119},
        {{327, 114},
         {383, 112},
         {415, 116},
         {425, 125},
         {425, 149},
         {434, 166},
         {393, 158},
         {347, 157},
         {306, 157}});
  shape(navy, {454, 128},
        {{396, 58},  {448, 7},   {491, 29},  {528, 49},  {540, 75},  {506, 111},
         {540, 116}, {562, 136}, {591, 156}, {594, 183}, {593, 212}, {587, 233},
         {565, 238}, {555, 238}, {539, 239}, {531, 218}, {526, 204}, {518, 191},
         {470, 241}, {450, 189}, {441, 168}});
  shape(fold, {457, 116},
        {{410, 91}, {423, 28}, {482, 27}, {476, 53}, {479, 84}, {488, 112}});
  shape(ivory, {485, 109},
        {{479, 90}, {490, 73}, {480, 59}, {504, 71}, {511, 93}, {505, 120}});
  shape(
      fold, {445, 162},
      {{449, 141}, {466, 101}, {497, 108}, {480, 121}, {463, 144}, {453, 178}});
  shape(fold, {548, 130},
        {{564, 139},
         {580, 150},
         {591, 156},
         {565, 166},
         {544, 183},
         {541, 228},
         {550, 180},
         {555, 159},
         {548, 130}});
  shape(
      silk, {544, 230},
      {{546, 199}, {562, 176}, {582, 167}, {582, 188}, {581, 208}, {578, 224}});
  star(548, 376, 15);
  star(130, 414, 11);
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
