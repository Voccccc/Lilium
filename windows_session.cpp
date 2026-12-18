// SPDX-License-Identifier: GPL-3.0-only
#include "windows_session.hpp"
// MinGW aliases BYTE and boolean. Omit the unused duplicate specialization.
#ifdef __MINGW32__
#define ____FIReference_1_boolean_INTERFACE_DEFINED__
#endif
#include <atomic>
#include <mmdeviceapi.h>
#include <roapi.h>
#include <systemmediatransportcontrolsinterop.h>
#include <windows.media.h>
#include <winstring.h>
#include <wrl/client.h>
namespace desktop {
using namespace ABI::Windows::Media;
using Microsoft::WRL::ComPtr;
using Handler = ABI::Windows::Foundation::ITypedEventHandler<
    SystemMediaTransportControls *,
    SystemMediaTransportControlsButtonPressedEventArgs *>;
struct String {
  HSTRING value = nullptr;
  String(const std::wstring &s) {
    WindowsCreateString(s.data(), s.size(), &value);
  }
  ~String() { WindowsDeleteString(value); }
};
template <class Interface> struct Listener : Interface {
  std::atomic<ULONG> count = 1;
  HWND window;
  Listener(HWND h) : window(h) {}
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void **p) override {
    if (!p)
      return E_POINTER;
    *p = nullptr;
    if (id != IID_IUnknown && id != __uuidof(Interface))
      return E_NOINTERFACE;
    *p = static_cast<Interface *>(this);
    AddRef();
    return S_OK;
  }
  ULONG STDMETHODCALLTYPE AddRef() override { return ++count; }
  ULONG STDMETHODCALLTYPE Release() override {
    auto result = --count;
    if (!result)
      delete this;
    return result;
  }
  virtual ~Listener() = default;
};
struct Buttons : Listener<Handler> {
  using Listener::Listener;
  HRESULT STDMETHODCALLTYPE
  Invoke(ISystemMediaTransportControls *,
         ISystemMediaTransportControlsButtonPressedEventArgs *args) override {
    SystemMediaTransportControlsButton code;
    if (FAILED(args->get_Button(&code)))
      return E_FAIL;
    int cmd;
    switch (code) {
    case SystemMediaTransportControlsButton_Play:
      cmd = Play;
      break;
    case SystemMediaTransportControlsButton_Pause:
      cmd = Pause;
      break;
    case SystemMediaTransportControlsButton_Next:
      cmd = Next;
      break;
    case SystemMediaTransportControlsButton_Previous:
      cmd = Previous;
      break;
    default:
      return S_OK;
    }
    PostMessage(window, transportKey, cmd, 0);
    return S_OK;
  }
};
struct DeviceListener : Listener<IMMNotificationClient> {
  using Listener::Listener;
  HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow flow, ERole role,
                                                   LPCWSTR) override {
    if (flow == eRender && role == eMultimedia)
      PostMessage(window, outputChanged, 1, 0);
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR, DWORD) override {
    PostMessage(window, outputChanged, 0, 0);
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR id) override {
    return OnDeviceStateChanged(id, DEVICE_STATE_ACTIVE);
  }
  HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR id) override {
    return OnDeviceStateChanged(id, DEVICE_STATE_NOTPRESENT);
  }
  HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR,
                                                   const PROPERTYKEY) override {
    return S_OK;
  }
};
ComPtr<IMMDeviceEnumerator> devices;
ComPtr<IMMNotificationClient> listener;
ComPtr<ISystemMediaTransportControls> controls;
EventRegistrationToken token{};
bool runtime = false;
bool connect(HWND window) {
  if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr,
                                 CLSCTX_ALL, IID_PPV_ARGS(&devices)))) {
    listener.Attach(new DeviceListener(window));
    devices->RegisterEndpointNotificationCallback(listener.Get());
  }
  runtime = SUCCEEDED(RoInitialize(RO_INIT_SINGLETHREADED));
  if (!runtime)
    return false;
  ComPtr<ISystemMediaTransportControlsInterop> factory;
  if (FAILED(RoGetActivationFactory(
          String(L"Windows.Media.SystemMediaTransportControls").value,
          IID_PPV_ARGS(&factory))))
    return false;
  if (FAILED(factory->GetForWindow(window, IID_PPV_ARGS(&controls))))
    return false;
  ComPtr<Handler> buttons;
  buttons.Attach(new Buttons(window));
  if (FAILED(controls->add_ButtonPressed(buttons.Get(), &token))) {
    controls.Reset();
    return false;
  }
  controls->put_IsPlayEnabled(true);
  controls->put_IsPauseEnabled(true);
  controls->put_IsNextEnabled(true);
  controls->put_IsPreviousEnabled(true);
  controls->put_IsEnabled(false);
  return true;
}
void update(const std::wstring &title, const std::wstring &artist,
            bool playing) {
  if (!controls)
    return;
  if (title.empty()) {
    controls->put_PlaybackStatus(MediaPlaybackStatus_Stopped);
    controls->put_IsEnabled(false);
    return;
  }
  ComPtr<ISystemMediaTransportControlsDisplayUpdater> display;
  ComPtr<IMusicDisplayProperties> music;
  if (SUCCEEDED(controls->get_DisplayUpdater(&display))) {
    display->put_Type(MediaPlaybackType_Music);
    if (SUCCEEDED(display->get_MusicProperties(&music))) {
      music->put_Title(String(title).value);
      music->put_Artist(String(artist).value);
      display->Update();
    }
  }
  controls->put_IsEnabled(true);
  controls->put_PlaybackStatus(playing ? MediaPlaybackStatus_Playing
                                       : MediaPlaybackStatus_Paused);
}
void disconnect() {
  if (devices && listener)
    devices->UnregisterEndpointNotificationCallback(listener.Get());
  listener.Reset();
  devices.Reset();
  if (controls) {
    controls->put_IsEnabled(false);
    controls->remove_ButtonPressed(token);
    controls.Reset();
  }
  if (runtime)
    RoUninitialize();
}
} // namespace desktop
