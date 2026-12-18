// SPDX-License-Identifier: GPL-3.0-only
#pragma once
namespace hp = acoustics::contour;
struct Headphones {
  enum Page { Home, Source, Target } page = Home;
  W query;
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
    W needle = key(query);
    for (int i = page == Source ? 0 : hp::Harman; i < int(size(hp::models));
         ++i) {
      if (page == Target && !hp::compatible(effects.tuning.source, i))
        continue;
      if (key(hp::targetName(i)).find(needle) != W::npos)
        list.push_back(i);
    }
    if (page == Target) {
      for (int i = hp::Neutral; i >= hp::Bright; --i)
        if (key(hp::targetName(i)).find(needle) != W::npos)
          list.insert(
              find_if(list.begin(), list.end(), [](int x) { return x >= 0; }),
              i);
    }
    cursor = first = 0;
  }
  void move(int n) {
    cursor = clamp(cursor + n, 0, max(0, int(list.size()) - 1));
    first = clamp(first, max(0, cursor - visible + 1), cursor);
  }
  void show(Page p) {
    page = p;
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
  void choose(int i) {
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
  }
} phones;
