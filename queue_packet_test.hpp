// SPDX-License-Identifier: GPL-3.0-only
#include "packet_fixture.hpp"
// Compare complete submitted packets against distinct input sequences,
// including both samples adjacent to each unaligned splice. No latency search
// or tolerance.
int editCheck(FILE *report, const W &target) {
  prefs.open(L":memory:");
  restore();
  device = target;
  if (!device.empty())
    fprintf(report, "Endpoint %s\n", utf(device).c_str());
  fflush(report);
  auto &p = player;
  int tested[2] = {};
  bool unavailable = false;
  for (bool pure : {false, true})
    for (unsigned bits : {16, 24, 32})
      for (unsigned hz : {44100, 48000}) {
        for (int scenario = 0; scenario < 3; ++scenario) {
          vector<W> paths;
          Bytes expected;
          int stride = pure ? bits / 4 : 8;
          for (unsigned j = 0; j < 4; ++j) {
            W file = L"edit-probe-" + to_wstring(j) + L".wav";
            paths.push_back(file);
            unsigned frames = (j == 0                    ? hz * 3 / 4
                               : j == 1 && scenario == 1 ? hz * 3
                                                         : hz / 4) +
                              79 + j;
            auto raw = fixture(hz, bits, file, frames, 0x13bb21 + j * 137);
            if ((j == 1 && scenario != 0) || (j == 2 && scenario == 2))
              continue;
            if (pure)
              expected.insert(expected.end(), raw.begin(), raw.end());
            else {
              for (size_t i = 0; i < raw.size(); i += bits / 8) {
                int32_t v = 0;
                memcpy(reinterpret_cast<BYTE *>(&v) + 4 - bits / 8,
                       raw.data() + i, bits / 8);
                float f = v / 2147483648.f;
                auto bytes = reinterpret_cast<const BYTE *>(&f);
                expected.insert(expected.end(), bytes, bytes + 4);
              }
            }
          }
          ::pure = pure;
          active = false;
          current = -1;
          finishing.reset();
          lastRemoval.reset();
          library.clear();
          prefs.sql("DELETE FROM excluded");
          for (auto &file : paths)
            library.push_back({file, file, L"Test", L"Album"});
          queueList = library;
          filterRows();
          p.recorded = 0;
          p.volume = 100;
          p.visualize = true;
          p.observed.resize(expected.size() + hz * stride * 4, 0xcc);
          play(0);
          auto until = GetTickCount64() + 6000;
          while (!p.finished && p.position < 150 && GetTickCount64() < until)
            Sleep(5);
          if (!p.ready) {
            p.cancel();
            fprintf(report, "%s %u/%u unavailable: %s\n",
                    pure ? "Pure" : "Shared", hz, bits, utf(p.error).c_str());
            fflush(report);
            if (!pure || p.error.find(L"Pure rejected:") != 0 ||
                (bits != 32 && target.empty()) || scenario != 0)
              unavailable = true;
            break;
          }
          if (p.finished || p.position < 150)
            return 13;
          // Exercise the actual library selection, prompt, queue compaction
          // and track retirement with a live endpoint and isolated profile.
          if (scenario != 1)
            picking.select(0);
          if (scenario >= 1)
            picking.select(1);
          if (scenario == 2)
            picking.select(2);
          removeSelection();
          auto click = [](const W &name) {
            Bitmap image(1040, 700);
            Graphics g(&image);
            paint(g, 1040, 700);
            auto it = find_if(hits.begin(), hits.end(),
                              [&](auto &h) { return h.name == name; });
            if (it == hits.end())
              return false;
            focusControl(int(it - hits.begin()), true);
            return true;
          };
          if (!click(L"Also remove from queue") || !click(L"Remove") ||
              queueList.size() != (scenario == 2 ? 1 : 3) ||
              library.size() != queueList.size() ||
              bool(finishing) != (scenario != 1))
            return 14;
          while (!p.finished && !p.advance && GetTickCount64() < until)
            Sleep(5);
          if (p.finished || !p.advance)
            return 15;
          SendMessage(win, WM_TIMER, 1, 0);
          if (finishing || now().path != paths[scenario + 1])
            return 16;
          while (!p.finished && GetTickCount64() < until)
            Sleep(5);
          bool natural = p.finished;
          p.cancel();
          bool exact =
              natural && p.error.empty() && !p.drops &&
              p.advance == 3 - scenario && p.tail == expected.size() / stride &&
              p.recorded >= expected.size() &&
              p.recorded <= p.observed.size() &&
              equal(expected.begin(), expected.end(), p.observed.begin()) &&
              all_of(p.observed.begin() + expected.size(),
                     p.observed.begin() + p.recorded,
                     [](BYTE b) { return !b; });
          fprintf(report,
                  "%s %u/%u case %d: %llu/%zu frames, %d transitions, %d drops "
                  "%s\n",
                  pure ? "Pure" : "Shared", hz, bits, scenario,
                  (unsigned long long)p.tail.load(), expected.size() / stride,
                  p.advance.load(), p.drops.load(), exact ? "exact" : "FAIL");
          fflush(report);
          if (!exact)
            return 11;
          tested[pure]++;
        }
      }
  if (unavailable)
    return 10;
  return tested[0] && tested[1] ? 0 : 12;
}
