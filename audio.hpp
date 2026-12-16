#pragma once
#include "acoustics/dsp.hpp"
#include <algorithm>
#include <atomic>
#include <audioclient.h>
#include <filesystem>
#include <functional>
#include <functiondiscoverykeys_devpkey.h>
#include <memory>
#include <mmdeviceapi.h>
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
  atomic_bool ready = false, stop = false, paused = false, done = false,
              finished = false;
  atomic<int> position = 0, volume = 90, drops = 0;
  atomic<uint64_t> head = 0, tail = 0;
  vector<BYTE> ring;
  thread worker;
  atomic<int> advance = 0;
  W signal, error;
  ~Player() { cancel(); }
  void cancel() {
    stop = true;
    if (worker.joinable())
      worker.join();
  }
  void play(W file, W device, bool pure, int ms, int offset = 0, int limit = 0,
            vector<W> following = {}, acoustics::Settings fx = {}) {
    cancel();
    stop = paused = done = finished = false;
    position = ms;
    head = tail = drops = 0;
    advance = 0;
    ready = false;
    signal.clear();
    error.clear();
    worker = thread([=, this] {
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
        WAVEFORMATEX fmt{WORD(pure ? 1 : 3),
                         WORD(channels),
                         DWORD(rate),
                         DWORD(rate * block),
                         WORD(block),
                         WORD(bits),
                         0};
        ComPtr<IMMDevice> d;
        auto e = enumerator();
        check(device.empty()
                  ? e->GetDefaultAudioEndpoint(eRender, eMultimedia, &d)
                  : e->GetDevice(device.c_str(), &d));
        ComPtr<IAudioClient> a;
        check(d->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                          (void **)a.GetAddressOf()));
        if (pure && a->IsFormatSupported(AUDCLNT_SHAREMODE_EXCLUSIVE, &fmt,
                                         nullptr) != S_OK)
          throw L"Exclusive source format rejected by device";
        check(a->Initialize(pure ? AUDCLNT_SHAREMODE_EXCLUSIVE
                                 : AUDCLNT_SHAREMODE_SHARED,
                            pure ? 0
                                 : AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM |
                                       AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY,
                            1000000, 0, &fmt, nullptr));
        UINT32 size;
        check(a->GetBufferSize(&size));
        ComPtr<IAudioRenderClient> render;
        check(a->GetService(IID_PPV_ARGS(&render)));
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
          if (fx.clarity)
            signal += L" · Clarity";
          if (fx.depth)
            signal += L" · Depth";
          if (fx.balance)
            signal += L" · Balance";
          if (fx.eq)
            signal += L" · EQ";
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
        vector<uint64_t> boundaries(following.size());
        atomic<int> published = 0;
        ready = true;
        W failure;
        thread producer([&] {
          try {
            int64_t remaining =
                limit ? int64_t(limit - ms) * rate / 1000 : INT64_MAX;
            auto config = fx;
            if (!pure && fx.replay)
              config.replayDb = _wtof(m.tag("REPLAYGAIN_TRACK_GAIN").c_str());
            acoustics::Processor dsp(rate, config);
            auto send = [&](BYTE *data, int count) {
              if (remaining <= 0)
                throw 0;
              count = int(min<int64_t>(count, remaining));
              remaining -= count;
              if (!pure)
                dsp.process(reinterpret_cast<float *>(data), count);
              while (count && !stop) {
                auto h = head.load();
                int at = h % cap,
                    n = min({count, cap - at, int(cap - (h - tail.load()))});
                if (!n) {
                  Sleep(5);
                  continue;
                }
                memcpy(ring.data() + at * block, data, n * block);
                data += n * block;
                count -= n;
                head += n;
              }
            };
            m.decode(pure, ms + offset, stop, send, rate);
            for (auto &path : following) {
              if (stop)
                break;
              Media other;
              other.open(path);
              if (other.rate != m.rate || (!pure && fx.replay) ||
                  other.bits != m.bits || other.ch != m.ch ||
                  other.c->sample_fmt != m.c->sample_fmt ||
                  other.c->codec_id != m.c->codec_id)
                break;
              boundaries[published.load()] = head.load();
              ++published;
              other.decode(pure, 0, stop, send, rate);
            }
          } catch (int) {
          } catch (const wchar_t *msg) {
            failure = msg;
          } catch (...) {
            failure = L"Decode failed";
          }
          done = true;
        });
        try {
          bool running = false;
          while (!stop) {
            if (paused) {
              if (running)
                check(a->Stop());
              running = false;
              Sleep(15);
              continue;
            }
            UINT32 pad;
            check(a->GetCurrentPadding(&pad));
            auto t = tail.load();
            bool end = done.load();
            int avail = head.load() - t;
            auto played = t >= pad ? t - pad : 0;
            int track = advance.load();
            while (track < published.load() && played >= boundaries[track])
              track++;
            position = (track ? 0 : ms) +
                       int((played - (track ? boundaries[track - 1] : 0)) *
                           1000 / rate);
            advance = track;
            if (end && !avail && !pad)
              break;
            if (!running && !end && avail < int(size)) {
              Sleep(3);
              continue;
            }
            if (running && !pad && !end)
              ++drops;
            int n = min(int(size - pad), avail);
            if (n) {
              BYTE *out;
              check(render->GetBuffer(n, &out));
              int at = t % cap, k = min(n, cap - at);
              memcpy(out, ring.data() + at * block, k * block);
              memcpy(out + k * block, ring.data(), (n - k) * block);
              if (!pure) {
                float g = volume.load() / 100.f;
                for (int i = 0; i < n * 2; i++)
                  ((float *)out)[i] = clamp(((float *)out)[i] * g, -1.f, 1.f);
              }
              check(render->ReleaseBuffer(n, 0));
              tail += n;
            }

            if (!running) {
              check(a->Start());
              running = true;
            }
            Sleep(4);
          }
          a->Stop();
        } catch (...) {
          stop = true;
          producer.join();
          throw;
        }
        producer.join();
        error = failure;
      } catch (const wchar_t *x) {
        error = x;
      } catch (long code) {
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
