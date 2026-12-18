// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "acoustics/live.hpp"
#include <atomic>
#include <audioclient.h>
#include <avrt.h>
#include <mmdeviceapi.h>
#include <stdexcept>
#include <wrl/client.h>
namespace endpoint {
using Microsoft::WRL::ComPtr;
struct Event {
  HANDLE h = CreateEvent(nullptr, FALSE, FALSE, nullptr);
  Event() {
    if (!h)
      throw std::runtime_error("event");
  }
  Event(const Event &) = delete;
  ~Event() { CloseHandle(h); }
  void signal() { SetEvent(h); }
};
struct Scheduling {
  DWORD index = 0;
  HANDLE task = AvSetMmThreadCharacteristicsW(L"Audio", &index);
  ~Scheduling() {
    if (task)
      AvRevertMmThreadCharacteristics(task);
  }
};
inline WAVEFORMATEXTENSIBLE format(int rate, int channels, int bits, bool pure,
                                   bool extended) {
  WAVEFORMATEXTENSIBLE f{};
  auto block = WORD(channels * bits / 8);
  f.Format = {WORD(extended ? WAVE_FORMAT_EXTENSIBLE
                   : pure   ? WAVE_FORMAT_PCM
                            : WAVE_FORMAT_IEEE_FLOAT),
              WORD(channels),
              DWORD(rate),
              DWORD(rate * block),
              block,
              WORD(bits),
              WORD(extended ? 22 : 0)};
  f.Samples.wValidBitsPerSample = bits;
  f.dwChannelMask = channels == 1 ? 4 : 3;
  f.SubFormat = {
      DWORD(pure ? 1 : 3), 0, 0x10, {0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71}};
  return f;
}
struct Stream {
  Event wake;
  ComPtr<IAudioClient> client;
  ComPtr<IAudioRenderClient> render;
  UINT32 size = 0;
  bool extended = false;
  void open(IMMDevice *device, int rate, int channels, int bits, bool pure) {
    auto activate = [&] {
      client.Reset();
      check(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                             (void **)client.GetAddressOf()));
    };
    activate();
    auto fmt = format(rate, channels, bits, pure, false);
    if (pure && client->IsFormatSupported(AUDCLNT_SHAREMODE_EXCLUSIVE,
                                          &fmt.Format, nullptr) != S_OK) {
      extended = true;
      fmt = format(rate, channels, bits, true, true);
      HRESULT support = client->IsFormatSupported(AUDCLNT_SHAREMODE_EXCLUSIVE,
                                                  &fmt.Format, nullptr);
      if (support == AUDCLNT_E_UNSUPPORTED_FORMAT || support == S_FALSE)
        throw L"Pure rejected: match the device rate to the track or use "
              L"Shared.";
      check(support);
    }
    auto init = [&](REFERENCE_TIME duration) {
      return client->Initialize(
          pure ? AUDCLNT_SHAREMODE_EXCLUSIVE : AUDCLNT_SHAREMODE_SHARED,
          AUDCLNT_STREAMFLAGS_EVENTCALLBACK |
              (pure ? 0
                    : AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM |
                          AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY),
          duration, pure ? duration : 0, &fmt.Format, nullptr);
    };
    REFERENCE_TIME period = 0;
    if (pure) {
      check(client->GetDevicePeriod(&period, nullptr));
      period = std::max<REFERENCE_TIME>(period, 200000);
    }
    HRESULT result = init(pure ? period : 1000000);
    if (pure && result == AUDCLNT_E_BUFFER_SIZE_NOT_ALIGNED) {
      check(client->GetBufferSize(&size));
      activate();
      result = init((10000000LL * size + rate / 2) / rate);
    }
    if (result == HRESULT_FROM_WIN32(ERROR_INTERNAL_ERROR))
      throw L"Windows couldn't start audio. Reconnect the device or choose "
            L"another output. (0x8007054F)";
    if (result == AUDCLNT_E_DEVICE_IN_USE)
      throw L"Output is in use by another application";
    if (result == AUDCLNT_E_EXCLUSIVE_MODE_NOT_ALLOWED)
      throw L"Windows has disabled exclusive mode on this device";
    check(result);
    check(client->SetEventHandle(wake.h));
    check(client->GetBufferSize(&size));
    check(client->GetService(IID_PPV_ARGS(&render)));
  }
};
// This is the only copy into a WASAPI packet. No sample arithmetic on Pure
// data.
template <class Observe = std::nullptr_t>
inline void packet(BYTE *out, const BYTE *ring, int capacity, int at,
                   int frames, int requested, int block, bool pure, int volume,
                   acoustics::Live *fx = nullptr, Observe observe = nullptr) {
  int first = std::min(frames, capacity - at);
  memcpy(out, ring + at * block, first * block);
  memcpy(out + first * block, ring, (frames - first) * block);
  if (requested > frames)
    memset(out + frames * block, 0, (requested - frames) * block);
  if (!pure) {
    float g = volume / 100.f;
    float *pcm = reinterpret_cast<float *>(out);
    if (fx)
      fx->process(pcm, frames);
    if constexpr (!std::is_same_v<Observe, std::nullptr_t>)
      observe();
    for (int i = 0; i < frames * 2; i++) {
      float v = pcm[i] * g;
      pcm[i] = std::isfinite(v) ? std::clamp(v, -1.f, 1.f) : 0;
    }
  }
}
} // namespace endpoint
