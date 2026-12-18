// SPDX-License-Identifier: GPL-3.0-only
#pragma once
namespace hp = acoustics::contour;
struct Headphones {
  enum Page { Home, Source, Target } page = Home;
  W query, brand;
  static constexpr int browse = -100;
  bool browsing = false;
  int savedFirst = 0, savedCursor = 0;
  vector<int> counts;
  bool brands() const { return browsing && brand.empty() && query.empty(); }
  vector<int> list;
  int cursor = 0, visible = 6, first = 0;
  double began = -1;
  hp::Curve from{}, dest{};
  static W key(W s) {
    W result;
    for (auto c : s)
      if (iswalnum(c))
        result += towlower(c);
    return result;
  }
  void search() {
    list.clear();
    counts.clear();
    W needle = key(query);
    if (page == Target && !browsing) {
      for (int i = hp::Harman; i >= hp::Bright; --i)
        if (hp::compatible(effects.tuning.source, i) &&
            key(hp::targetName(i)).find(needle) != W::npos)
          list.push_back(i);
      if (query.empty()) {
        list.push_back(browse);
        cursor = first = 0;
        return;
      }
    }
    for (int i = 0; hp::valid(i); i++) {
      if (page == Target && !hp::compatible(effects.tuning.source, i))
        continue;
      auto &m = hp::models[i];
      if (brands()) {
        if (!list.empty() &&
            wcscmp(hp::models[list.back()].brand, m.brand) == 0) {
          ++counts.back();
          continue;
        }
        counts.push_back(1);
      } else if ((!brand.empty() && brand != m.brand) ||
                 key(hp::title(i)).find(needle) == W::npos)
        continue;
      list.push_back(i);
    }
    cursor = first = 0;
  }
  void back() {
    query.clear();
    if (!brand.empty()) {
      brand.clear();
      search();
      first = savedFirst;
      cursor = savedCursor;
    } else if (page == Target && browsing) {
      browsing = false;
      search();
    } else
      show(Home);
  }
  void move(int n) {
    cursor = clamp(cursor + n, 0, max(0, int(list.size()) - 1));
    first = clamp(first, max(0, cursor - visible + 1), cursor);
  }
  void show(Page p) {
    page = p;
    brand.clear();
    browsing = p == Source;
    query.clear();
    disclosure.reset();
    if (page != Home)
      search();
  }
  hp::Curve sample() const {
    if (began < 0)
      return dest;
    auto v = dest;
    float u = motionEase((secondsNow() - began) / .32);
    for (int i = 0; i < 55; i++)
      v[i] = from[i] + u * (dest[i] - from[i]);
    return v;
  }
  void glide() {
    auto &t = effects.tuning;
    from = sample();
    dest = t.plan.correction;
    if (motionAllowed() && from != dest) {
      began = secondsNow();
      frames.start(13);
    } else
      began = -1;
  }
  bool choose(int i) {
    if (i == browse) {
      browsing = true;
      search();
      return false;
    }
    if (brands()) {
      savedFirst = first;
      savedCursor = int(find(list.begin(), list.end(), i) - list.begin());
      brand = hp::models[i].brand;
      search();
      return false;
    }
    auto &t = effects.tuning;
    if (page == Source) {
      t.source = i;
      if (!hp::compatible(i, t.goal) || i == t.goal)
        t.goal = hp::models[i].direct ? hp::Neutral : hp::Harman;
    } else
      t.goal = i;
    t.compare = false;
    t.selected = true;
    t.refresh();
    glide();
    show(Home);
    return true;
  }
} phones;
