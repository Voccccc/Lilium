// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <unordered_map>

// Identify occurrences by their queue positions, never by file path. The
// same recording may appear twice or be split into several cue entries.
struct TrackSelection {
  int mode = 0, anchor = -1, count = 0, matches = 0;
  vector<unsigned char> marked;
  bool editing() const { return !marked.empty(); }
  void begin(int view) {
    if (!editing())
      marked.resize(source().size());
    mode = view;
    anchor = -1;
  }
  void groupRows() {
    matches = int(rows.size());
    if (!mode)
      return;
    // Preserve the order of first appearance, including nonadjacent tracks.
    unordered_map<wstring_view, int> first;
    vector<int> reps;
    for (int i : rows) {
      auto key = mode == 1 ? queueList.album(i) : queueList.artist(i);
      auto [it, added] = first.emplace(key, i);
      if (added)
        reps.push_back(i);
      groups[it->second].push_back(i);
    }
    rows.swap(reps);
  }
  int checked(int i) const {
    if (!editing())
      return 0;
    if (!mode && !grouped())
      return marked[i];
    auto &members = groups.at(i);
    int n = count_if(members.begin(), members.end(),
                     [&](int j) { return marked[j]; });
    return !n ? 0 : n == int(members.size()) ? 1 : 2;
  }
  void set(int i, bool value) {
    auto mark = [&](int j) {
      count += int(value) - marked[j];
      marked[j] = value;
    };
    if (mode || grouped())
      for (int j : groups.at(i))
        mark(j);
    else
      mark(i);
  }
  void select(int row, bool range = false) {
    if (row < 0 || row >= int(rows.size()))
      return;
    if (!editing())
      begin(0);
    if (range && anchor >= 0) {
      for (int j = min(anchor, row); j <= max(anchor, row); ++j)
        set(rows[j], true);
    } else {
      anchor = row;
      set(rows[row], checked(rows[row]) != 1);
    }
    selected = row;
    redraw();
  }
  void all(bool value) {
    if (rows.empty())
      return;
    if (!editing())
      begin(0);
    for (int i : rows)
      set(i, value);
    anchor = -1;
    redraw();
  }
} picking;

struct RemovedQueue {
  TrackList original;
  vector<int> retained;
  int track = -1, position = 0, cursor = 0;
  bool combined = false, retired = false;
};
optional<RemovedQueue> lastRemoval;
void filterRows(bool keepSelection = false);

// Playback has a snapshot of upcoming files. Rebuild it only if the
// remaining sequence changed, preserving pause state.
void reconcileQueue(int next, bool futureChanged) {
  if (next < 0 && current >= 0) {
    player.cancel();
    active = false;
    KillTimer(win, 1);
    frames.stop(5);
    desktop::update(L"", L"", false);
    SetWindowTextW(win, L"Lilium");
    resumeMs = player.position = 0;
    cover.reset();
    artworkPath.clear();
    ++artGeneration;
    updatePalette();
  }
  firstTrack += next - current;
  current = next;
  if (!active || finishing || !futureChanged)
    return;
  bool paused = player.paused;
  play(current, player.position);
  if (paused) {
    player.pause(true);
    KillTimer(win, 1);
    syncVector();
    desktop::update(now().title, now().artist, false);
  }
}
void removeQueueEntries(const vector<unsigned char> &marked, bool combined) {
  auto count = std::count(marked.begin(), marked.end(), 1);
  if (!count)
    return;
  auto &saved = lastRemoval.emplace();
  saved.combined = combined;
  saved.cursor = successor;
  saved.track = current;
  // Map queue occurrences to the decoder's compressed list of successors.
  int base = finishing ? successor : current + 1;
  if (active && (combined || finishing || current < 0 || !marked[current])) {
    vector<int> skip;
    for (int i = base; i < int(marked.size()); ++i)
      if (marked[i])
        skip.push_back(i - firstTrack - 1);
    if (!skip.empty() && skip.front() >= 0)
      player.omit(std::move(skip));
  }
  if (finishing) {
    int old = successor;
    successor -= std::count(marked.begin(), marked.begin() + successor, 1);
    firstTrack += successor - old;
  }
  if (combined && active && current >= 0 && marked[current]) {
    finishing = now();
    saved.retired = true;
    successor =
        current - std::count(marked.begin(), marked.begin() + current, 1);
    firstTrack += successor - current - 1;
    current = -1;
  }
  saved.position = active ? player.position.load() : resumeMs;
  int next = -1;

  saved.retained.reserve(queueList.size() - count);
  for (int i = 0; i < int(queueList.size()); ++i) {
    if (marked[i]) {

      continue;
    }
    if (i == current)
      next = int(saved.retained.size());
    saved.retained.push_back(i);
  }
  saved.original = std::move(queueList);
  queueList = saved.original.subset(saved.retained);
  reconcileQueue(next, false);
}
void removeMarked() {
  if (page != 3 || !picking.count)
    return;
  int old = selected;
  removeQueueEntries(picking.marked, false);
  filterRows();
  selected = min(old, max(0, int(rows.size()) - 1));
  scrollRow = max(0, selected - visible + 1);
}
void undoRemoval() {
  if (!lastRemoval)
    return;
  auto &saved = *lastRemoval;
  if (finishing) {
    bool changed = queueList.size() - successor !=
                   saved.original.size() -
                       (saved.retired ? saved.track + 1 : saved.cursor);
    queueList = std::move(saved.original);
    if (saved.retired) {
      finishing.reset();
      current = saved.track;
      firstTrack = current - player.advance.load();
    } else {
      firstTrack += saved.cursor - successor;
      successor = saved.cursor;
    }
    if (active && changed && player.ready) {
      bool paused = player.paused;
      play(current, player.position);
      if (paused) {
        player.pause(true);
        KillTimer(win, 1);
        syncVector();
        desktop::update(now().title, now().artist, false);
      }
    }
    lastRemoval.reset();
    filterRows();
    return;
  }
  int restored = current < 0 ? saved.track : saved.retained[current];
  bool changed =
      int(queueList.size()) - current != int(saved.original.size()) - restored;
  queueList = std::move(saved.original);
  if (current < 0 && restored >= 0) {
    resumeMs = player.position = saved.position;
    artwork(queueList[restored], false);
    SetWindowTextW(win, (queueList[restored].title + L"   •   Lilium").c_str());
  }
  reconcileQueue(restored, changed);
  lastRemoval.reset();
  filterRows();
}
