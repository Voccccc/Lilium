// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>
#include <string_view>
// Small records reference immutable, NUL-terminated UTF-16 ranges. Copies of
// the queue share existing blocks. An append never mutates a shared block.
class TrackList {
  static constexpr unsigned width = 65536;
  using Block = array<wchar_t, width>;
  vector<shared_ptr<Block>> blocks;
  unsigned used = width;
  vector<uint32_t> cache;
  wstring_view get(uint32_t id) const {
    return blocks[id / width]->data() + id % width;
  }
  uint32_t put(wstring_view s, bool reuse = false) {
    if (s.size() >= width)
      throw length_error("oversized metadata");
    // Keep colliding folder and album names in adjacent slots. Bound probes
    // so libraries with mostly unique names retain predictable insertion cost.
    uint32_t *slot = nullptr;
    if (reuse) {
      if (cache.empty())
        cache.resize(65536);
      size_t start = hash<wstring_view>{}(s);
      for (size_t probe = 0; probe < 12; ++probe) {
        slot = &cache[(start + probe) % cache.size()];
        if (!*slot)
          break;
        if (get(*slot - 1) == s)
          return *slot - 1;
      }
    }
    if (used + s.size() + 1 > width || blocks.back().use_count() > 1) {
      if (blocks.size() >= 65535)
        throw length_error("library text limit");
      blocks.emplace_back(new Block);
      used = 0;
    }
    auto id = uint32_t((blocks.size() - 1) * width + used);
    auto out = blocks.back()->data() + used;
    copy(s.begin(), s.end(), out);
    out[s.size()] = 0;
    used += s.size() + 1;
    if (reuse)
      *slot = id + 1;
    return id;
  }

public:
  struct Record {
    uint32_t folder, name, title, artist, album;
    int duration, offset;
    bool segment;
  };
  vector<Record> records;
  size_t size() const { return records.size(); }
  void reserve(size_t n) { records.reserve(n); }
  void clear() { *this = TrackList(); }
  void push_back(const Track &t) {
    wstring_view path = t.path;
    auto split = path.find_last_of(L"\\/") + 1;
    records.push_back({put(path.substr(0, split), true),
                       put(path.substr(split)), put(t.title),
                       put(t.artist, true), put(t.album, true), t.duration,
                       t.offset, t.segment});
  }
  W path(size_t i) const {
    auto &r = records[i];
    W p(get(r.folder));
    p += get(r.name);
    return p;
  }
  wstring_view title(size_t i) const { return get(records[i].title); }
  wstring_view artist(size_t i) const { return get(records[i].artist); }
  wstring_view album(size_t i) const { return get(records[i].album); }
  Track operator[](size_t i) const {
    auto &r = records[i];
    return {path(i),    W(title(i)), W(artist(i)), W(album(i)),
            r.duration, r.offset,    r.segment};
  }
  TrackList subset(const vector<int> &indices) const {
    TrackList out;
    out.blocks = blocks;
    out.reserve(indices.size());
    for (int i : indices)
      out.records.push_back(records[i]);
    return out;
  }
  // Snapshot only file names and block references, not a copy of every path.
  function<W(size_t)> paths(size_t start, size_t count) const {
    vector<pair<uint32_t, uint32_t>> ids;
    ids.reserve(count);
    for (size_t i = start; i < start + count; ++i)
      ids.emplace_back(records[i].folder, records[i].name);
    return [data = blocks, ids = std::move(ids)](size_t i) {
      auto [d, n] = ids[i];
      return W(data[d / width]->data() + d % width) +
             (data[n / width]->data() + n % width);
    };
  }
};
