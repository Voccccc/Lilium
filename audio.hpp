// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "acoustics/dsp.hpp"
#include <algorithm>
#include <atomic>
#include <audioclient.h>
#include <deque>
#include <filesystem>
#include <functional>
#include <functiondiscoverykeys_devpkey.h>
#include <memory>
#include <mmdeviceapi.h>
#include <mutex>
#include <numeric>
#include <string>
#include <thread>
#include <vector>
#include <windows.h>
#include <wrl/client.h>
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libswresample/swresample.h>
}
using namespace std;
using Microsoft::WRL::ComPtr;
namespace fs = std::filesystem;
using W = wstring;
inline string utf(W s) {
  auto a = fs::path(s).u8string();
  return {(char *)a.data(), a.size()};
}
inline W wide(string s) {
  return fs::path(u8string((const char8_t *)s.data(), s.size())).wstring();
}
inline void check(long n) {
  if (n < 0)
    throw n;
}
#include "endpoint.hpp"
struct Media {
  AVFormatContext *f = nullptr;
  AVCodecContext *c = nullptr;
  AVPacket *p = av_packet_alloc();
  AVFrame *b = av_frame_alloc();
  SwrContext *s = nullptr;
  AVStream *t = nullptr;
  int id = 0, rate = 0, ch = 0, bits = 0;
  ~Media() {
    av_frame_free(&b);
    av_packet_free(&p);
    avcodec_free_context(&c);
    avformat_close_input(&f);
    swr_free(&s);
  }
  void open(W path) {
    AVDictionary *opts = nullptr;
    av_dict_set(&opts, "protocol_whitelist", "file", 0);
    auto result = avformat_open_input(&f, utf(path).c_str(), nullptr, &opts);
    av_dict_free(&opts);
    check(result);
    check(avformat_find_stream_info(f, nullptr));
    const AVCodec *d = nullptr;
    check(id = av_find_best_stream(f, AVMEDIA_TYPE_AUDIO, -1, -1, &d, 0));
    t = f->streams[id];
    c = avcodec_alloc_context3(d);
    check(avcodec_parameters_to_context(c, t->codecpar));
    c->pkt_timebase = t->time_base;
    check(avcodec_open2(c, d, nullptr));
    rate = c->sample_rate;
    ch = c->ch_layout.nb_channels;
    bits = c->bits_per_raw_sample ? c->bits_per_raw_sample
                                  : av_get_bytes_per_sample(c->sample_fmt) * 8;
    if (!rate || !ch)
      throw L"Unknown format";
  }
  W tag(const char *k) {
    for (auto m : {f->metadata, t->metadata})
      if (auto e = av_dict_get(m, k, nullptr, 0))
        return wide(e->value);
    return {};
  }
  void decode(bool pure, int ms, atomic_bool &stop,
              function<void(BYTE *, int)> send, int output = 0) {
    if (!output)
      output = rate;
    auto type = av_get_packed_sample_fmt(c->sample_fmt);
    if (pure && (ch > 2 ||
                 !((type == AV_SAMPLE_FMT_S16 && bits == 16) ||
                   (type == AV_SAMPLE_FMT_S32 && (bits == 24 || bits == 32)))))
      throw L"Pure requires mono/stereo integer PCM (16, 24 or 32 bits).";
    AVChannelLayout stereo = AV_CHANNEL_LAYOUT_STEREO;
    if (!pure) {
      check(swr_alloc_set_opts2(&s, &stereo, AV_SAMPLE_FMT_FLT, output,
                                &c->ch_layout, c->sample_fmt, rate, 0,
                                nullptr));
      check(swr_init(s));
    }
    auto start = t->start_time == AV_NOPTS_VALUE ? 0 : t->start_time;
    if (ms > 0)
      check(av_seek_frame(
          f, id,
          start + av_rescale_q(max(0, ms - 1000), {1, 1000}, t->time_base),
          AVSEEK_FLAG_BACKWARD));
    vector<BYTE> data;
    while (!stop) {
      int r = av_read_frame(f, p);
      if (r < 0 && r != AVERROR_EOF)
        check(r);
      if (r >= 0 && p->stream_index != id) {
        av_packet_unref(p);
        continue;
      }
      check(avcodec_send_packet(c, r < 0 ? nullptr : p));
      av_packet_unref(p);
      while (!stop) {
        int rc = avcodec_receive_frame(c, b);
        if (rc == AVERROR(EAGAIN) || rc == AVERROR_EOF)
          break;
        check(rc);
        if (b->sample_rate != rate || b->format != c->sample_fmt ||
            b->ch_layout.nb_channels != ch)
          throw L"Format changed during playback";
        int n = b->nb_samples, skip = 0;
        if (ms) {
          if (b->best_effort_timestamp == AV_NOPTS_VALUE)
            throw L"Seek timestamps unavailable";
          skip =
              clamp<int64_t>(int64_t(ms) * rate / 1000 -
                                 av_rescale_q(b->best_effort_timestamp - start,
                                              t->time_base, {1, rate}),
                             0, n);
          if (skip == n)
            continue;
          ms = 0;
        }
        data.resize(n * 8);
        BYTE *out = data.data();
        if (pure) {
          int bytes = bits / 8, stride = av_get_bytes_per_sample(type);
          bool planar = av_sample_fmt_is_planar(AVSampleFormat(b->format));
          for (int i = skip; i < n; i++)
            for (int j = 0; j < ch; j++) {
              auto src = b->extended_data[planar ? j : 0] +
                         (planar ? i : i * ch + j) * stride;
              memcpy(out, src + stride - bytes, bytes);
              out += bytes;
            }
          send(data.data(), n - skip);
        } else {
          int capacity = swr_get_out_samples(s, n);
          check(capacity);
          data.resize(size_t(capacity) * 8);
          out = data.data();
          vector<const uint8_t *> planes(
              av_sample_fmt_is_planar(c->sample_fmt) ? ch : 1);
          for (int j = 0; j < int(planes.size()); j++)
            planes[j] =
                b->extended_data[j] + skip * av_get_bytes_per_sample(type) *
                                          (planes.size() == 1 ? ch : 1);
          check(n = swr_convert(s, &out, capacity, planes.data(), n - skip));
          if (n)
            send(out, n);
        }
      }
      if (r < 0)
        break;
    }
    if (!pure && !stop) {
      data.resize(8192);
      BYTE *out = data.data();
      while (!stop) {
        int n = swr_convert(s, &out, 1024, nullptr, 0);
        check(n);
        if (!n)
          break;
        send(out, n);
      }
    }
  }
};
using Devices = vector<pair<W, W>>;
inline ComPtr<IMMDeviceEnumerator> enumerator() {
  ComPtr<IMMDeviceEnumerator> e;
  check(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                         IID_PPV_ARGS(&e)));
  return e;
}
inline Devices devices() {
  Devices v{{L"", L"Default output"}};
  try {
    ComPtr<IMMDeviceCollection> l;
    check(enumerator()->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &l));
    UINT n;
    check(l->GetCount(&n));
    for (UINT i = 0; i < n; i++) {
      ComPtr<IMMDevice> d;
      ComPtr<IPropertyStore> props;
      LPWSTR id;
      PROPVARIANT val{};
      check(l->Item(i, &d));
      check(d->OpenPropertyStore(STGM_READ, &props));
      check(props->GetValue(PKEY_Device_FriendlyName, &val));
      check(d->GetId(&id));
      if (val.vt == VT_LPWSTR)
        v.emplace_back(id, val.pwszVal);
      CoTaskMemFree(id);
      PropVariantClear(&val);
    }
  } catch (...) {
  }
  return v;
}
struct Player {
  atomic_bool visualize = false;
  array<atomic<float>, 48> envelope{};
  void observe(const BYTE *data, int n, int block, bool pure,
               int bits) noexcept {
    if (!visualize.load(memory_order_relaxed) || !n)
      return;
    for (int k = 0; k < 48; k++) {
      float sum = 0;
      int count = 0;
      for (int i = k * n / 48; i < (k + 1) * n / 48; i += 2) {
        for (int c = 0; c < block; c += bits / 8) {
          float sample;
          auto p = data + i * block + c;
          if (pure) {
            int32_t word = 0;
            memcpy(reinterpret_cast<BYTE *>(&word) + 4 - bits / 8, p, bits / 8);
            sample = word / 2147483648.f;
          } else
            memcpy(&sample, p, 4);
          if (isfinite(sample)) {
            sum += sample * sample;
            ++count;
          }
        }
      }
      envelope[k].store(min(sqrtf(sum / max(1, count)), 1.f),
                        memory_order_relaxed);
    }
  }
#ifdef LILIUM_PACKET_TEST
  vector<BYTE> observed;
  size_t recorded = 0;
#endif
  atomic_bool ready = false, stop = false, paused = false, done = false,
              finished = false;
  bool outputLost = false; // Read only after finished or joining the worker.
  atomic<int> position = 0, volume = 90, drops = 0;
  atomic<uint64_t> head = 0, tail = 0;
  vector<BYTE> ring;
  thread worker;
  atomic<int> advance = 0;
  // The UI and decoder exchange batches of indices in the current play order.
  // The WASAPI thread never locks this mutex or touches the edit lists.
  mutex editMutex;
  vector<vector<int>> edits;
  atomic<int> earliest{INT_MAX};
  void omit(vector<int> indices) {
    if (indices.empty())
      return;
    lock_guard guard(editMutex);
    edits.push_back(std::move(indices));
    earliest = min(earliest.load(), edits.back().front());
    space.signal();
  }
  W signal, error;
  vector<W> codecs;
  acoustics::Live live;
  W description() const {
    if (!ready)
      return {};
    auto i = advance.load();
    auto pos = signal.find(L"\n");
    W detail = i > 0 && i <= int(codecs.size()) && !codecs[i - 1].empty() &&
                       pos != W::npos
                   ? codecs[i - 1] + signal.substr(pos)
                   : signal;
    int active = live.mask();
    if (active) {
      detail += L"\nProcessing";
      if (active & 1)
        detail += L" · Clarity";
      if (active & 2)
        detail += L" · Depth";
      if (active & 4)
        detail += L" · Balance";
      if (active & 8)
        detail += L" · Parametric EQ";
      if (active & 16)
        detail += L" · Graphic EQ";
      if (active & 32)
        detail += L" · Space";
      if (active & 64)
        detail += L" · Signature";
      if (active & 128)
        detail += L" · Signature reference";
    }
    return detail;
  }
  endpoint::Event control, space, dataReady;
  void pause(bool value) {
    paused = value;
    control.signal();
  }
  ~Player() { cancel(); }
  void cancel() {
    stop = true;
    control.signal();
    space.signal();
    if (worker.joinable())
      worker.join();
  }
  void play(W file, W device, bool pure, int ms, int offset = 0, int limit = 0,
            vector<W> following = {}, acoustics::Settings fx = {},
            vector<int> cueMarks = {}, size_t queued = 0,
            function<W(size_t)> pathAt = {}) {
    cancel();
    outputLost = false;
    stop = paused = done = finished = false;
    position = ms;
    head = tail = drops = 0;
    for (auto &v : envelope)
      v = 0;
    advance = 0;
    edits.clear();
    earliest = INT_MAX;
    ready = false;
    signal.clear();
    codecs.clear();
    codecs.resize(following.size() + queued + cueMarks.size());
    error.clear();
    worker = thread([=, this, pathAt = std::move(pathAt)] {
      CoInitializeEx(nullptr, COINIT_MULTITHREADED);
      try {
        Media m;
        m.open(file);
        int rate =
                (!pure && fx.restore && m.rate <= 48000) ? m.rate * 2 : m.rate,
            channels = pure ? m.ch : 2, bits = pure ? m.bits : 32,
            block = channels * bits / 8, cap = rate * 2;
        if (rate > 768000 || channels > 2 || block > 8)
          throw L"Unsupported format";
        if (pure) {
          auto format = av_get_packed_sample_fmt(m.c->sample_fmt);
          if (!((format == AV_SAMPLE_FMT_S16 && bits == 16) ||
                (format == AV_SAMPLE_FMT_S32 && (bits == 24 || bits == 32))))
            throw L"Pure can’t play this format. Turn Pure off to use Shared playback.";
        }
        ComPtr<IMMDevice> d;
        auto e = enumerator();
        auto result = device.empty()
                          ? e->GetDefaultAudioEndpoint(eRender, eMultimedia, &d)
                          : e->GetDevice(device.c_str(), &d);
        DWORD state = 0;
        if (FAILED(result) || FAILED(d->GetState(&state)) ||
            state != DEVICE_STATE_ACTIVE) {
          outputLost = true;
          throw L"Audio output unavailable";
        }
        endpoint::Stream stream;
        stream.open(d.Get(), rate, channels, bits, pure);
        auto &a = stream.client;
        auto &render = stream.render;
        auto size = stream.size;
        if (size > cap)
          throw L"Device buffer exceeds ring capacity";
        ring.resize(cap * block);
        signal =
            wide(m.c->codec->name) + L"  ·  " + to_wstring(m.rate) +
            L" Hz  ·  " + to_wstring(m.ch) + L" ch " +
            wide(av_get_sample_fmt_name(m.c->sample_fmt)) + L"\n" +
            (pure ? L"Exclusive PCM " + to_wstring(bits) +
                        L" bit · exact packing, hardware unverified"
                  : L"Shared float stereo · Windows mixing / possible SRC");
        if (!pure) {
          signal +=
              L"\nClient " + to_wstring(rate) + L" Hz · volume / peak clamp";
          if (fx.restore)
            signal += L" · Restore";
          if (fx.replay)
            signal += m.tag("REPLAYGAIN_TRACK_GAIN").empty()
                          ? L" · no ReplayGain tag"
                          : L" · ReplayGain";
        }
        if (!pure) {
          WAVEFORMATEX *mix = nullptr;
          if (SUCCEEDED(a->GetMixFormat(&mix))) {
            signal += L"\nSystem mix " + to_wstring(mix->nSamplesPerSec) +
                      L" Hz · " + to_wstring(mix->wBitsPerSample) + L" bit · " +
                      to_wstring(mix->nChannels) + L" ch";
            CoTaskMemFree(mix);
          }
        }
        signal += L"\nEvent buffer " + to_wstring(size) + L" frames" +
                  (stream.extended ? L" · WAVEFORMATEXTENSIBLE" : L"");
        vector<atomic<uint64_t>> boundaries(following.size() + queued +
                                            cueMarks.size());
        atomic<int> published = 0;
        atomic_bool reading = false;
        atomic<uint64_t> ceiling = UINT64_MAX;

        live.start(rate, pure ? acoustics::Settings{} : fx);
        ready = true;
        W failure;
        thread producer([&] {
          try {
            int64_t remaining =
                limit ? int64_t(limit - ms) * rate / 1000 : INT64_MAX;
            auto config = fx;
            config.clarity = config.depth = config.balance = config.eq =
                config.graphic = false;
            config.tuning = {};
            if (!pure && fx.replay)
              config.replayDb = _wtof(m.tag("REPLAYGAIN_TRACK_GAIN").c_str());
            acoustics::Processor dsp(rate, config);
            // A boundary index also identifies the file following it. Only
            // the producer mutates this order. Unread PCM before the first
            // affected boundary stays in the ring, including any partial
            // packet.
            vector<size_t> order(boundaries.size());
            iota(order.begin(), order.end(), 0);
            size_t index = 0;
            struct Restart {};
            deque<pair<size_t, acoustics::Processor>> history;
            auto remember = [&] {
              if (!pure && (fx.restore || fx.replay)) {
                while (!history.empty() &&
                       boundaries[history.front().first] < tail.load())
                  history.pop_front();
                history.emplace_back(index, dsp);
              }
            };
            auto updateOrder = [&] {
              bool rewound = false;
              lock_guard guard(editMutex);
              for (auto &batch : edits) {
                if (batch.front() < int(order.size()) &&
                    batch.front() < published.load()) {
                  int cut = batch.front();
                  auto frame = boundaries[cut].load();
                  // Cap future reads before recycling bytes. A packet already
                  // being submitted has priority. Only this thread ever waits.
                  ceiling = frame;
                  while (reading.load())
                    this_thread::yield();
                  if (tail.load() > frame) {
                    // Audio already handed to the device cannot be withdrawn.
                    ceiling = UINT64_MAX;
                    continue;
                  }
                  done = false;
                  published = cut;
                  head = frame;
                  ceiling = UINT64_MAX;
                  index = cut;
                  rewound = true;
                  while (!history.empty() && history.back().first >= index) {
                    dsp = history.back().second;
                    history.pop_back();
                  }
                }
                size_t dst = 0, skip = 0;
                for (size_t k = 0; k < order.size(); ++k) {
                  if (skip < batch.size() && int(k) == batch[skip]) {
                    ++skip;
                    continue;
                  }
                  order[dst++] = order[k];
                }
                order.resize(dst);
              }
              edits.clear();
              earliest = INT_MAX;
              return rewound;
            };
            auto send = [&](BYTE *data, int count) {
              if (remaining <= 0)
                throw 0;
              count = int(min<int64_t>(count, remaining));
              remaining -= count;
              if (!pure)
                dsp.process(reinterpret_cast<float *>(data), count);
              while (count && !stop) {
                if (earliest.load() < published.load() && updateOrder())
                  throw Restart{};
                auto h = head.load();
                int at = h % cap,
                    n = min({count, cap - at, int(cap - (h - tail.load()))});
                if (!n) {
                  WaitForSingleObject(space.h, 250);
                  continue;
                }
                memcpy(ring.data() + at * block, data, n * block);
                data += n * block;
                count -= n;
                head += n;
                dataReady.signal();
              }
            };
            // A contiguous CUE normally decodes in one pass. Split at exact
            // output-frame offsets, skipping removed ranges before the DSP.
            // Only reopen when replacing samples already decoded ahead.
            bool firstPass = true;
            struct SegmentEnd {};
            auto cuePass = [&] {
              Media replacement;
              bool first = firstPass;
              firstPass = false;
              size_t marker = first ? 0 : order[index];
              int start = first ? ms : cueMarks[marker];
              if (!first)
                replacement.open(file);
              auto at = [&](int stamp) {
                return int64_t(stamp - ms) * rate / 1000;
              };
              int64_t pos = at(start);
              bool keep = first;
              auto split = [&](BYTE *data, int count) {
                while (count && !stop) {
                  if (pos >= at(limit))
                    throw SegmentEnd{};
                  while (marker < cueMarks.size() &&
                         pos >= at(cueMarks[marker])) {
                    if (earliest != INT_MAX && updateOrder())
                      throw Restart{};
                    if (index >= order.size())
                      throw SegmentEnd{};
                    keep = order[index] == marker++;
                    if (keep) {
                      remember();
                      boundaries[index++] = head.load();
                      ++published;
                    }
                  }
                  int64_t end = marker < cueMarks.size() ? at(cueMarks[marker])
                                                         : at(limit);
                  int n = int(min<int64_t>(count, end - pos));
                  if (keep)
                    send(data, n);
                  data += n * block;
                  count -= n;
                  pos += n;
                }
              };
              try {
                (first ? m : replacement)
                    .decode(pure, offset + start, stop, split, rate);
              } catch (SegmentEnd &) {
              }
            };
            if (cueMarks.empty())
              m.decode(pure, ms + offset, stop, send, rate);
            else
              remaining = INT64_MAX;
            while (!stop) {
              if (earliest != INT_MAX)
                updateOrder();
              try {
                if (!cueMarks.empty()) {
                  if (firstPass || index < order.size())
                    cuePass();
                } else
                  while (index < order.size() && !stop) {
                    if (earliest != INT_MAX)
                      break;
                    auto source = order[index];
                    auto path = source < following.size()
                                    ? following[source]
                                    : pathAt(source - following.size());
                    error_code missing;
                    if (!fs::exists(path, missing))
                      break;
                    Media other;
                    other.open(path);
                    if (other.rate != m.rate ||
                        (pure &&
                         (other.bits != m.bits || other.ch != m.ch ||
                          av_get_packed_sample_fmt(other.c->sample_fmt) !=
                              av_get_packed_sample_fmt(m.c->sample_fmt))) ||
                        (!pure && fx.replay &&
                         other.tag("REPLAYGAIN_TRACK_GAIN").empty() !=
                             m.tag("REPLAYGAIN_TRACK_GAIN").empty()))
                      break;
                    remember();
                    if (!pure && fx.replay) {
                      config.replayDb =
                          _wtof(other.tag("REPLAYGAIN_TRACK_GAIN").c_str());
                      dsp = acoustics::Processor(rate, config);
                    }
                    codecs[index] =
                        wide(other.c->codec->name) + L"  ·  " +
                        to_wstring(other.rate) + L" Hz  ·  " +
                        to_wstring(other.ch) + L" ch " +
                        wide(av_get_sample_fmt_name(other.c->sample_fmt));
                    boundaries[index] = head.load();
                    ++published;
                    other.decode(pure, 0, stop, send, rate);
                    ++index;
                  }
              } catch (Restart &) {
                continue;
              }
              if (earliest != INT_MAX)
                continue;
              done = true;
              dataReady.signal();
              // An entire short queue can be buffered before the first edit.
              while (!stop && earliest == INT_MAX)
                WaitForSingleObject(space.h, INFINITE);
              done = false;
            }
          } catch (int) {
          } catch (const wchar_t *msg) {
            failure = msg;
          } catch (...) {
            failure = L"Decode failed";
          }
          done = true;
          dataReady.signal();
        });
        try {
          endpoint::Scheduling scheduling;
          bool running = false;
          HANDLE events[] = {control.h, stream.wake.h},
                 initial[] = {control.h, dataReady.h};
          uint64_t previous = 0;
          // Some USB drivers mute the first packet or discard queued output
          // on Stop. Prime only the initial stream and drain only at EOF.
          // Neither guard advances the source timeline or separates tracks.
          unsigned prime = pure ? 2 : 0;
          unsigned drain = pure ? (rate / 8 + size - 1) / size : 0;
          while (!stop) {
            if (paused) {
              if (running)
                check(a->Stop());
              running = false;
              WaitForSingleObject(control.h, INFINITE);
              continue;
            }
            if (running) {
              auto status = WaitForMultipleObjects(2, events, FALSE, 2000);
              if (status == WAIT_OBJECT_0)
                continue;
              if (status != WAIT_OBJECT_0 + 1) {
                outputLost = true;
                throw L"Audio device stopped responding";
              }
            }
            reading = true;
            auto t = tail.load();
            auto limit = ceiling.load();
            bool end = done.load() && limit == UINT64_MAX;
            auto available = min(head.load(), limit);
            int avail = available > t ? int(available - t) : 0;
            UINT32 pad = 0;
            if (!pure)
              check(a->GetCurrentPadding(&pad));
            auto played = pure ? previous : t >= pad ? t - pad : 0;
            previous = t;
            int track = advance.load();
            while (track < published.load() && boundaries[track] < limit &&
                   played >= boundaries[track])
              track++;
            position =
                (track ? 0 : ms) +
                int((played - (track ? boundaries[track - 1].load() : 0)) *
                    1000 / rate);
            advance = track;
            if (end && !avail && !pad && played == t) {
              if (!running || !drain)
                break;
              --drain;
            }
            if (!running && !end && avail < int(size)) {
              reading = false;
              WaitForMultipleObjects(2, initial, FALSE, INFINITE);
              continue;
            }
            if (prime) {
              BYTE *out;
              check(render->GetBuffer(size, &out));
              check(render->ReleaseBuffer(size, AUDCLNT_BUFFERFLAGS_SILENT));
              --prime;
              reading = false;
              if (!running) {
                check(a->Start());
                running = true;
              }
              continue;
            }
            if (running && !end &&
                ((pure && avail < int(size)) || (!pure && !pad)))
              ++drops;
            int n = min(int(size - pad), avail);
            int requested = pure ? int(size) : n;
            if (requested) {
              BYTE *out;
              check(render->GetBuffer(requested, &out));
              endpoint::packet(out, ring.data(), cap, t % cap, n, requested,
                               block, pure, volume.load(),
                               pure ? nullptr : &live,
                               [&] { observe(out, n, block, false, bits); });
              if (pure)
                observe(out, n, block, true, bits);
#ifdef LILIUM_PACKET_TEST
              // Verification build only. Reserve storage before starting the
              // stream.
              {
                size_t nbytes = size_t(requested) * block;
                if (recorded + nbytes <= observed.size())
                  memcpy(observed.data() + recorded, out, nbytes);
                recorded += nbytes;
              }
#endif
              check(render->ReleaseBuffer(requested, 0));
              tail += n;
              space.signal();
            }
            reading = false;
            if (!running) {
              check(a->Start());
              running = true;
            }
          }
          reading = false;
          stop = true;
          space.signal();
          a->Stop();
        } catch (...) {
          reading = false;
          stop = true;
          space.signal();
          producer.join();
          throw;
        }
        producer.join();
        error = failure;
      } catch (const wchar_t *x) {
        error = x;
      } catch (long code) {
        outputLost = code == AUDCLNT_E_DEVICE_INVALIDATED ||
                     code == AUDCLNT_E_SERVICE_NOT_RUNNING ||
                     code == AUDCLNT_E_RESOURCES_INVALIDATED;
        wchar_t msg[128];
        swprintf(msg, 128, L"Audio or file error 0x%08lX", code);
        error = msg;
      } catch (...) {
        error = L"Playback failed";
      }
      CoUninitialize();
      finished = true;
    });
  }
};
