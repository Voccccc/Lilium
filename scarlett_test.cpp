// SPDX-License-Identifier: GPL-3.0-only
// Opt-in Scarlett test only. No monitoring and no recording to disk.
#include "audio.hpp"
#include <cmath>
#include <cstdio>
#include <fstream>

namespace {
using Samples = vector<float>;
constexpr unsigned rate = 44100;
Samples signalFor(unsigned bits) {
  Samples result;
  uint32_t seed = 0x913a3;
  int last[2]{};
  for (unsigned i = 0; i < 2 * rate; i++) {
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    int v = int(seed % 255) - 127;
    // Smooth the edges and keep both channels below -48 dBFS.
    last[i % 2] = (last[i % 2] * 3 + v) / 4;
    int value = last[i % 2] * 256;
    if (bits == 24)
      value += int(seed >> 24) - 128;
    result.push_back(float(value) / 8388608.f);
  }
  return result;
}
void writeSignal(const W &path, const Samples &ref, unsigned bits) {
  unsigned block = bits / 4, bytes = unsigned(ref.size() / 2) * block;
  uint32_t header[] = {
      0x46464952, 36 + bytes,   0x45564157,           0x20746d66, 16,   131073,
      rate,       rate * block, (bits << 16) | block, 0x61746164, bytes};
  ofstream f(fs::path(path), ios::binary);
  f.write((char *)header, 44);
  for (float x : ref) {
    int32_t v = int(x * (1u << (bits - 1)));
    f.write((char *)&v, bits / 8);
  }
  f.close();
  if (!f)
    throw L"Cannot write test fixture";
}
bool measure(const Samples &ref, const Samples &got, bool analog,
             int side = 0) {
  size_t step = analog ? 1 : 2;
  if (got.size() < step * rate)
    return false;
  double best = -1;
  size_t offset = 0;
  auto correlation = [&](size_t at, size_t first, size_t count) {
    double xx = 0, xy = 0, yy = 0;
    for (size_t i = first; i < first + count; i++) {
      double x = ref[2 * i + side], y = got[at + i * step];
      xx += x * x;
      xy += x * y;
      yy += y * y;
    }
    return yy > 0 && xx > 0 ? xy / sqrt(xx * yy) : 0.;
  };
  for (size_t at = 0; at + step * rate <= got.size(); at += step) {
    double c = correlation(at, 1000, 512);
    if (c > best) {
      best = c;
      offset = at;
    }
  }
  printf("Return starts at capture frame %zu, correlation %.6f\n",
         offset / step, correlation(offset, 0, rate));
  if (analog) {
    double worst = 1, peak = 0;
    for (size_t i = 0; i < rate; i += 4410)
      worst = min(worst, correlation(offset, i, 4410));
    for (size_t i = 0; i < rate; i++)
      peak = max(peak, abs(double(got[offset + i])));
    printf(
        "Analogue path only: minimum 100 ms correlation %.5f, peak %.2f dBFS\n",
        worst, 20 * log10(max(peak, 1e-12)));
    return worst > .85 && peak < .999;
  }
  size_t mismatch = 0;
  double peakError = 0, energy = 0, cross = 0;
  size_t withinOne = 0;
  for (size_t i = 0; i < ref.size(); i++) {
    double error = abs(double(ref[i]) - got[offset + i]);
    mismatch += error != 0;
    withinOne += error <= 1.0 / 8388608;
    energy += double(ref[i]) * ref[i];
    cross += double(ref[i]) * got[offset + i];
    peakError = max(peakError, error);
  }
  printf("Digital loopback: %zu / %zu differing samples, maximum absolute "
         "error %.10g\n",
         mismatch, ref.size(), peakError);
  if (mismatch) {
    size_t first = rate, last = 0, zero = 0, changed = 0;
    for (size_t i = 0; i < ref.size(); i += 2) {
      if (ref[i] == got[offset + i] && ref[i + 1] == got[offset + i + 1])
        continue;
      first = min(first, i / 2);
      last = i / 2;
      changed++;
      zero += got[offset + i] == 0 && got[offset + i + 1] == 0;
    }
    printf("Changed stereo frames: %zu (first %zu, last %zu, both channels "
           "silent %zu)\n",
           changed, first, last, zero);
    // Report timing slips without compensating for them in the comparison.
    for (size_t i = 0; i + 256 <= rate; i += 4410) {
      size_t anchor = i * 2;
      auto match = search(got.begin(), got.end(), ref.begin() + anchor,
                          ref.begin() + anchor + 512);
      if (match == got.end())
        printf(" %zu:unmatched", i);
      else
        printf(" %zu:%lld", i,
               (static_cast<long long>(match - got.begin()) -
                static_cast<long long>(offset + anchor)) /
                   2);
    }
    puts("");
    printf("Estimated linear gain %.9f, %zu samples within one 24-bit step. "
           "Comparison used no correction.\n",
           cross / energy, withinOne);
  }
  return mismatch == 0;
}
float unpack24(const BYTE *p);
int selfTest() {
  const BYTE codes[] = {0, 0, 128, 255, 255, 255, 0, 0, 0, 255, 255, 127};
  if (unpack24(codes) != -1.f || unpack24(codes + 3) != -1.f / 8388608 ||
      unpack24(codes + 6) != 0.f || unpack24(codes + 9) != 8388607.f / 8388608)
    return 8;
  for (unsigned bits : {16, 24}) {
    auto ref = signalFor(bits);
    Samples got(750, 0);
    got.insert(got.end(), ref.begin(), ref.end());
    if (!measure(ref, got, false))
      return 1;
    got.back() += 1.f / 8388608;
    if (measure(ref, got, false))
      return 2;
    Samples left(375, 0);
    for (unsigned i = 0; i < rate; i++)
      left.push_back(ref[2 * i] * .125f);
    if (!measure(ref, left, true) || measure(ref, left, true, 1))
      return 3;
    fill(left.begin(), left.end(), 0);
    if (measure(ref, left, true) || measure(ref, left, false))
      return 4;
  }
  return 0;
}
ComPtr<IMMDevice> selected(const W &id, EDataFlow direction, const W &name) {
  ComPtr<IMMDevice> d;
  check(enumerator()->GetDevice(id.c_str(), &d));
  ComPtr<IMMEndpoint> end;
  check(d.As(&end));
  EDataFlow flow;
  check(end->GetDataFlow(&flow));
  ComPtr<IPropertyStore> props;
  check(d->OpenPropertyStore(STGM_READ, &props));
  PROPVARIANT val{};
  check(props->GetValue(PKEY_Device_FriendlyName, &val));
  bool ok = flow == direction && val.vt == VT_LPWSTR && name == val.pwszVal;
  PropVariantClear(&val);
  if (!ok)
    throw L"Unexpected Focusrite endpoint";
  return d;
}
ComPtr<IAudioClient> client(IMMDevice *d) {
  ComPtr<IAudioClient> a;
  check(d->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                    (void **)a.GetAddressOf()));
  WAVEFORMATEX *m = nullptr;
  check(a->GetMixFormat(&m));
  bool ok = m->nSamplesPerSec == rate && m->nChannels == 2;
  CoTaskMemFree(m);
  if (!ok)
    throw L"Expected 44.1 kHz stereo";
  return a;
}
float unpack24(const BYTE *p) {
  uint32_t raw = p[0] | (p[1] << 8) | (p[2] << 16);
  return (int32_t(raw ^ 0x800000) - 0x800000) / 8388608.f;
}
int run(const W &mode, const W &out, const W &input, unsigned bits) {
  bool split = mode == L"--split" || mode == L"--split-exclusive";
  bool exclusive =
      mode == L"--digital-exclusive" || mode == L"--split-exclusive";
  bool analog = mode == L"--left" || mode == L"--right";
  auto render = selected(out, eRender, L"Speakers (Focusrite USB Audio)");
  client(render.Get());
  auto mic = selected(input, eCapture,
                      analog ? L"Analogue 1 + 2 (Focusrite USB Audio)"
                             : L"Loopback L + R (Focusrite USB Audio)");
  auto a = client(mic.Get());
  auto fmt = endpoint::format(rate, 2, exclusive ? 24 : 32, exclusive, true);
  if (exclusive && a->IsFormatSupported(AUDCLNT_SHAREMODE_EXCLUSIVE,
                                        &fmt.Format, nullptr) != S_OK)
    throw L"Exclusive 24-bit loopback is unavailable";
  check(a->Initialize(
      exclusive ? AUDCLNT_SHAREMODE_EXCLUSIVE : AUDCLNT_SHAREMODE_SHARED, 0,
      1000000, exclusive ? 100000 : 0, &fmt.Format, nullptr));
  ComPtr<IAudioCaptureClient> capture;
  check(a->GetService(IID_PPV_ARGS(&capture)));
  auto ref = signalFor(bits);
  W path = L"return-probe-" + to_wstring(bits) + L".wav";
  if (fs::exists(path))
    throw L"Run in a fresh test directory";
  vector<W> next;
  if (split) {
    W second = path + L"-second.wav";
    if (fs::exists(second))
      throw L"Run in a fresh test directory";
    // Compare the entire original signal across an unaligned file boundary.
    auto splice = ref.begin() + 2 * 22079;
    writeSignal(path, Samples(ref.begin(), splice), bits);
    writeSignal(second, Samples(splice, ref.end()), bits);
    next.push_back(second);
  } else
    writeSignal(path, ref, bits);
  Samples got;
  got.reserve(8 * rate);
  Player p;
  check(a->Start());
  ULONGLONG start = GetTickCount64(), end = start + 3500;
  bool started = false, finished = false, gap = false;
  while (GetTickCount64() < end) {
    if (!started && GetTickCount64() - start >= 200) {
      p.play(path, out, true, 0, 0, 0, next);
      started = true;
    }
    if (started && !finished && p.finished) {
      finished = true;
      end = min(end, GetTickCount64() + 400);
    }
    UINT32 n = 0;
    if (exclusive)
      check(a->GetCurrentPadding(&n));
    else
      check(capture->GetNextPacketSize(&n));
    if (!n) {
      Sleep(2);
      continue;
    }
    BYTE *data = nullptr;
    DWORD flags = 0;
    check(capture->GetBuffer(&data, &n, &flags, nullptr, nullptr));
    if (!got.empty() && (flags & AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY))
      gap = true;
    auto b = reinterpret_cast<const float *>(data);
    // For the cable test discard input 2 (XLR) without reading it.
    for (unsigned i = 0; i < 2 * n; i += analog ? 2 : 1)
      got.push_back(flags & AUDCLNT_BUFFERFLAGS_SILENT ? 0.f
                    : exclusive                        ? unpack24(data + 3 * i)
                                                       : b[i]);
    check(capture->ReleaseBuffer(n));
  }
  check(a->Stop());
  p.cancel();
  printf("%u-bit Pure: %llu frames, %d playback drops, capture discontinuity "
         "%d, %s\n",
         bits, (unsigned long long)p.tail.load(), p.drops.load(), gap,
         utf(p.error).c_str());
  if (!finished || !p.ready || !p.error.empty() || p.tail != rate || p.drops ||
      p.advance != int(split) || gap)
    return 5;
  return measure(ref, got, analog, mode == L"--right") ? 0 : 6;
}
} // namespace
int wmain(int argc, wchar_t **argv) {
  if (argc == 2 && W(argv[1]) == L"--self-test")
    return selfTest();
  if (argc != 5 ||
      (W(argv[1]) != L"--left" && W(argv[1]) != L"--right" &&
       W(argv[1]) != L"--digital" && W(argv[1]) != L"--digital-exclusive" &&
       W(argv[1]) != L"--split" && W(argv[1]) != L"--split-exclusive") ||
      (W(argv[4]) != L"16" && W(argv[4]) != L"24"))
    return 10;
  if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)))
    return 11;
  int rc = 12;
  try {
    rc = run(argv[1], argv[2], argv[3], _wtoi(argv[4]));
  } catch (long hr) {
    printf("Windows audio error 0x%08lx\n", hr);
  } catch (const wchar_t *message) {
    printf("%s\n", utf(message).c_str());
  } catch (...) {
    puts("Test failed");
  }
  CoUninitialize();
  return rc;
}
