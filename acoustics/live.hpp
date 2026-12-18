// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "dsp.hpp"
#include "space.hpp"
#include <array>
#include <atomic>
#include <optional>
namespace acoustics {
// The control thread builds coefficients in a free slot. The render thread
// consumes at most one update at a time without allocation or synchronization
// waits.
class Live {
  struct Slot {
    Processor filter;
    int mask;
  };
  std::array<std::optional<Slot>, 8> slots;
  std::atomic<unsigned> read{0}, write{0};
  std::atomic<int> enabled{0};
  Space spatial;
  std::atomic<bool> spaceOn{false};
  Settings queued{};
  int rate = 0, fade = 0, span = 0;
  std::optional<Processor> current;
  std::array<float, 512> tmp{};
  Slot make(Settings settings) const {
    settings.restore = settings.replay = false;
    if (settings.tuning.enabled())
      settings.eq = settings.graphic = false;
    int mode = settings.tuning.enabled() && settings.tuning.plan.count
                   ? (settings.tuning.compare ? 128 : 64)
                   : 0;
    return {Processor(rate, settings),
            settings.clarity + 2 * settings.depth + 4 * settings.balance +
                8 * settings.eq + 16 * settings.graphic + mode};
  }

public:
  void start(int hz, Settings s) {
    rate = hz;
    spatial.start(hz);
    spaceOn = s.space;
    s.space = false;
    queued = s;
    span = std::max(1, hz / 50);
    fade = 0;
    read = write = 0;
    auto p = make(s);
    current = p.filter;
    enabled = p.mask;
  }
  int mask() const { return enabled.load() | (spaceOn.load() ? 32 : 0); }
  bool change(Settings s) {
    // Keep spatial history independent of the tone-filter crossfades.
    bool requested = s.space;
    s.space = false;
    if (s == queued) {
      spaceOn = requested;
      return true;
    }
    unsigned i = write.load();
    if (i - read.load() >= slots.size())
      return false;
    slots[i % slots.size()] = make(s);
    queued = s;
    spaceOn = requested;
    write = i + 1;
    return true;
  }
  void process(float *pcm, int frames) noexcept {
    tone(pcm, frames);
    spatial.process(pcm, frames, spaceOn.load());
  }

private:
  void tone(float *pcm, int frames) noexcept {
    auto i = read.load();
    if (i == write.load()) {
      current->process(pcm, frames);
      return;
    }
    auto &next = *slots[i % slots.size()];
    while (frames > 0) {
      int n = std::min({frames, 256, span - fade});
      std::copy_n(pcm, 2 * n, tmp.data());
      current->process(pcm, n);
      next.filter.process(tmp.data(), n);
      for (int j = 0; j < n; j++) {
        float t = float(++fade) / span;
        for (int c = 0; c < 2; c++) {
          auto k = 2 * j + c;
          pcm[k] += t * (tmp[k] - pcm[k]);
        }
      }
      frames -= n;
      pcm += n * 2;
      if (fade == span) {
        *current = next.filter;
        enabled = next.mask;
        fade = 0;
        read = i + 1;
        current->process(pcm, frames);
        break;
      }
    }
  }
};
} // namespace acoustics
