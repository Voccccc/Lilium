// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <oleacc.h>
constexpr UINT accessInvoke = WM_APP + 14;
int keyboard = -1;
W sliderValue(int id) {
  switch (id) {
  case 0:
    return stamp(player.position) + L" / " + stamp(now().duration);
  case 1:
    return number(effects.frequency) + L" Hz";
  case 2:
    return number(effects.gain) + L" dB";
  case 3:
    return number(effects.q);
  case 4:
    return to_wstring(player.volume.load()) + L"%";
  case 6:
    return to_wstring(effects.tuning.amount) + L"%";
  case 5:
    return number(effects.depthAmount) + L" / 10";
  default:
    return id >= 10 && id < 20 ? number(effects.bands[id - 10]) + L" dB" : W{};
  }
}
struct Accessible : IAccessible {
  struct Item {
    W name;
    RECT bounds;
    long role, state;
    W value;
    Guide guide = Guide::None;
  };
  vector<Item> items;
  HWND window;
  int focus;
  atomic_ulong refs = 1;
  Accessible(HWND h) : window(h), focus(keyboard + 1) {
    RECT rc;
    GetWindowRect(h, &rc);
    items.push_back({L"Lilium " + now().title, rc, ROLE_SYSTEM_CLIENT, 0});
    POINT p{};
    ClientToScreen(h, &p);
    p.y += captionPixels();
    for (auto &hit : hits) {
      auto b = hit.box;
      items.push_back(
          {hit.name,
           {p.x + LONG(b.X * dpi), p.y + LONG(b.Y * dpi),
            p.x + LONG(b.GetRight() * dpi), p.y + LONG(b.GetBottom() * dpi)},
           hit.role,
           long(STATE_SYSTEM_FOCUSABLE) |
               (hit.guide == Guide::None           ? 0L
                : hit.guide == disclosure.selected ? STATE_SYSTEM_EXPANDED
                                                   : STATE_SYSTEM_COLLAPSED) |
               (hit.check == 1   ? STATE_SYSTEM_CHECKED
                : hit.check == 2 ? STATE_SYSTEM_MIXED
                                 : 0L) |
               (int(items.size()) == focus ? STATE_SYSTEM_FOCUSED : 0L),
           hit.role == ROLE_SYSTEM_SLIDER ? sliderValue(hit.parameterIndex)
                                          : W{},
           hit.guide});
    }
  }
  bool valid(VARIANT v) {
    return v.vt == VT_I4 && v.lVal >= 0 && v.lVal < long(items.size());
  }
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void **p) override {
    if (!p)
      return E_POINTER;
    *p = nullptr;
    if (id != IID_IUnknown && id != IID_IDispatch && id != IID_IAccessible)
      return E_NOINTERFACE;
    *p = this;
    AddRef();
    return S_OK;
  }
  ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
  ULONG STDMETHODCALLTYPE Release() override {
    ULONG result = --refs;
    if (!result)
      delete this;
    return result;
  }
  HRESULT STDMETHODCALLTYPE GetTypeInfoCount(UINT *p) override {
    *p = 0;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE GetTypeInfo(UINT, LCID, ITypeInfo **) override {
    return E_NOTIMPL;
  }
  HRESULT STDMETHODCALLTYPE GetIDsOfNames(REFIID, LPOLESTR *, UINT, LCID,
                                          DISPID *) override {
    return E_NOTIMPL;
  }
  HRESULT STDMETHODCALLTYPE Invoke(DISPID, REFIID, LCID, WORD, DISPPARAMS *,
                                   VARIANT *, EXCEPINFO *, UINT *) override {
    return E_NOTIMPL;
  }
  HRESULT STDMETHODCALLTYPE get_accParent(IDispatch **p) override {
    return AccessibleObjectFromWindow(window, OBJID_WINDOW, IID_IDispatch,
                                      (void **)p);
  }
  HRESULT STDMETHODCALLTYPE get_accChildCount(long *p) override {
    *p = long(items.size() - 1);
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE get_accChild(VARIANT v, IDispatch **p) override {
    *p = nullptr;
    return S_FALSE;
  }
  HRESULT STDMETHODCALLTYPE get_accName(VARIANT v, BSTR *p) override {
    if (!valid(v))
      return E_INVALIDARG;
    *p = SysAllocString(items[v.lVal].name.c_str());
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE get_accValue(VARIANT v, BSTR *p) override {
    if (!p)
      return E_POINTER;
    *p = nullptr;
    if (!valid(v))
      return E_INVALIDARG;
    if (items[v.lVal].value.empty())
      return S_FALSE;
    *p = SysAllocString(items[v.lVal].value.c_str());
    return *p ? S_OK : E_OUTOFMEMORY;
  }
  HRESULT STDMETHODCALLTYPE get_accDescription(VARIANT v, BSTR *p) override {
    if (!p)
      return E_POINTER;
    *p = nullptr;
    if (!valid(v))
      return E_INVALIDARG;
    auto id = items[v.lVal].guide;
    if (id == Guide::None)
      return S_FALSE;
    auto note = explain(id);
    *p = SysAllocString((W(note.action) + L" " + note.advice).c_str());
    return *p ? S_OK : E_OUTOFMEMORY;
  }
  HRESULT STDMETHODCALLTYPE get_accRole(VARIANT v, VARIANT *p) override {
    if (!valid(v))
      return E_INVALIDARG;
    p->vt = VT_I4;
    p->lVal = items[v.lVal].role;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE get_accState(VARIANT v, VARIANT *p) override {
    if (!valid(v))
      return E_INVALIDARG;
    p->vt = VT_I4;
    p->lVal = items[v.lVal].state;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE get_accHelp(VARIANT, BSTR *) override {
    return E_NOTIMPL;
  }
  HRESULT STDMETHODCALLTYPE get_accHelpTopic(BSTR *, VARIANT, long *) override {
    return E_NOTIMPL;
  }
  HRESULT STDMETHODCALLTYPE get_accKeyboardShortcut(VARIANT, BSTR *) override {
    return E_NOTIMPL;
  }
  HRESULT STDMETHODCALLTYPE get_accFocus(VARIANT *p) override {
    p->vt = VT_I4;
    p->lVal = focus;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE get_accSelection(VARIANT *p) override {
    p->vt = VT_EMPTY;
    return S_FALSE;
  }
  HRESULT STDMETHODCALLTYPE get_accDefaultAction(VARIANT v, BSTR *p) override {
    if (!valid(v) || !v.lVal)
      return E_INVALIDARG;
    if (items[v.lVal].role == ROLE_SYSTEM_SLIDER) {
      *p = nullptr;
      return S_FALSE;
    }
    *p = SysAllocString(L"Activate");
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE accSelect(long, VARIANT v) override {
    if (!valid(v) || !v.lVal)
      return E_INVALIDARG;
    PostMessage(window, accessInvoke, v.lVal - 1, 0);
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE accLocation(long *x, long *y, long *w, long *h,
                                        VARIANT v) override {
    if (!valid(v))
      return E_INVALIDARG;
    auto r = items[v.lVal].bounds;
    *x = r.left;
    *y = r.top;
    *w = r.right - r.left;
    *h = r.bottom - r.top;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE accNavigate(long, VARIANT, VARIANT *) override {
    return E_NOTIMPL;
  }
  HRESULT STDMETHODCALLTYPE accHitTest(long x, long y, VARIANT *p) override {
    p->vt = VT_I4;
    p->lVal = 0;
    for (int i = 1; i < int(items.size()); ++i)
      if (PtInRect(&items[i].bounds, {x, y}))
        p->lVal = i;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE accDoDefaultAction(VARIANT v) override {
    if (!valid(v) || !v.lVal)
      return E_INVALIDARG;
    if (items[v.lVal].role == ROLE_SYSTEM_SLIDER)
      return S_FALSE;
    PostMessage(window, accessInvoke, v.lVal - 1, 1);
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE put_accName(VARIANT, BSTR) override {
    return E_NOTIMPL;
  }
  HRESULT STDMETHODCALLTYPE put_accValue(VARIANT, BSTR) override {
    return E_NOTIMPL;
  }
};
void focusControl(int i, bool invoke) {
  if (i < 0 || i >= int(hits.size()))
    return;
  keyboard = i;
  auto hit = hits[i];
  NotifyWinEvent(EVENT_OBJECT_FOCUS, win, OBJID_CLIENT, i + 1);
  if (invoke) {
    keyboard = -1;
    if (hit.role != ROLE_SYSTEM_SLIDER)
      hit.fn(.5f);
    if (hit.role == ROLE_SYSTEM_LISTITEM && !picking.editing())
      chooseRow();
  }
  redraw();
}
