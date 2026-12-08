/* This is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This software is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this software; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307,
 * USA.
 */

// Screen reader announcements for FLTK windows on Windows.
//
// The session window shows tips and errors as overlays that are only
// drawn. Screen readers need to be told about them, which is done with
// UI Automation notification events (Windows 10 1709 and later). Those
// need a UI Automation provider for the window, so a minimal one is
// added that leaves everything else to the default one for the window.

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "win32_dialog.h"

#include <objbase.h>
#include <oleauto.h>

#include <string>
#include <vector>

#include <FL/Fl.H>
#include <FL/x.H>

#include <core/LogWriter.h>

#include "win32.h"

static core::LogWriter vlog("Win32UIA");

// Notifications raised right as a window appears are silently lost, as
// screen readers haven't picked up the window yet. They would also be
// cut off when the screen reader announces the newly focused window.
// So anything said during this time after creation is held back.
static const unsigned SETTLE_MS = 1000;

// Avoid depending on the UI Automation headers and import library,
// which vary a lot between toolchains

static const long UiaRootObjectId = -25;

static const int ProviderOptions_ServerSideProvider = 0x2;
static const int ProviderOptions_UseComThreading = 0x20;

static const int NotificationKind_Other = 4;
static const int NotificationProcessing_ImportantAll = 0;

static const IID IID_IUnknown_ =
  { 0x00000000, 0x0000, 0x0000,
    { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
static const IID IID_IRawElementProviderSimple_ =
  { 0xd6dd68d1, 0x86fd, 0x4332,
    { 0x86, 0x66, 0x9a, 0xbe, 0xde, 0xa2, 0xd2, 0x4c } };

// Same layout as IRawElementProviderSimple
struct RawElementProviderSimple : public IUnknown {
  virtual HRESULT STDMETHODCALLTYPE get_ProviderOptions(int* options) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetPatternProvider(int patternId,
                                                       IUnknown** ret) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetPropertyValue(int propertyId,
                                                     VARIANT* ret) = 0;
  virtual HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(
    RawElementProviderSimple** ret) = 0;
};

typedef LRESULT (WINAPI *UiaReturnRawElementProviderFn)(
  HWND, WPARAM, LPARAM, RawElementProviderSimple*);
typedef HRESULT (WINAPI *UiaHostProviderFromHwndFn)(
  HWND, RawElementProviderSimple**);
typedef HRESULT (WINAPI *UiaRaiseNotificationEventFn)(
  RawElementProviderSimple*, int, int, BSTR, BSTR);
typedef HRESULT (WINAPI *UiaDisconnectProviderFn)(
  RawElementProviderSimple*);

static UiaReturnRawElementProviderFn pUiaReturnRawElementProvider;
static UiaHostProviderFromHwndFn pUiaHostProviderFromHwnd;
static UiaRaiseNotificationEventFn pUiaRaiseNotificationEvent;
static UiaDisconnectProviderFn pUiaDisconnectProvider;

static bool load_uia()
{
  static bool tried = false;
  HMODULE uia;

  if (tried)
    return pUiaRaiseNotificationEvent != nullptr;
  tried = true;

  // UI Automation talks to screen readers through COM, and without COM
  // on this (UI) thread the events are silently dropped. Fine if it is
  // already initialised.
  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

  uia = LoadLibraryW(L"UIAutomationCore.dll");
  if (uia == nullptr)
    return false;

  pUiaReturnRawElementProvider = (UiaReturnRawElementProviderFn)
    (void*)GetProcAddress(uia, "UiaReturnRawElementProvider");
  pUiaHostProviderFromHwnd = (UiaHostProviderFromHwndFn)
    (void*)GetProcAddress(uia, "UiaHostProviderFromHwnd");
  pUiaRaiseNotificationEvent = (UiaRaiseNotificationEventFn)
    (void*)GetProcAddress(uia, "UiaRaiseNotificationEvent");
  pUiaDisconnectProvider = (UiaDisconnectProviderFn)
    (void*)GetProcAddress(uia, "UiaDisconnectProvider");

  if ((pUiaReturnRawElementProvider == nullptr) ||
      (pUiaHostProviderFromHwnd == nullptr) ||
      (pUiaRaiseNotificationEvent == nullptr)) {
    pUiaRaiseNotificationEvent = nullptr;
    return false;
  }

  return true;
}

class WindowProvider : public RawElementProviderSimple {
public:
  WindowProvider(HWND hwnd_)
    : refs(1), hwnd(hwnd_), created(GetTickCount64()), scheduled(false) {}

  void detach() { hwnd = nullptr; }

  void announce(const char* text);

  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid,
                                           void** ret) override
  {
    if (ret == nullptr)
      return E_POINTER;
    if (IsEqualIID(riid, IID_IUnknown_) ||
        IsEqualIID(riid, IID_IRawElementProviderSimple_)) {
      *ret = static_cast<RawElementProviderSimple*>(this);
      AddRef();
      return S_OK;
    }
    *ret = nullptr;
    return E_NOINTERFACE;
  }

  ULONG STDMETHODCALLTYPE AddRef() override
  {
    return InterlockedIncrement(&refs);
  }

  ULONG STDMETHODCALLTYPE Release() override
  {
    LONG count = InterlockedDecrement(&refs);
    if (count == 0)
      delete this;
    return count;
  }

  HRESULT STDMETHODCALLTYPE get_ProviderOptions(int* options) override
  {
    if (options == nullptr)
      return E_INVALIDARG;
    // Called on this thread through COM, like Microsoft's example
    *options = ProviderOptions_ServerSideProvider |
               ProviderOptions_UseComThreading;
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE GetPatternProvider(int /*patternId*/,
                                               IUnknown** ret) override
  {
    if (ret == nullptr)
      return E_INVALIDARG;
    *ret = nullptr;
    return S_OK;
  }

  // Everything (name, role, focus, ...) comes from the host provider
  HRESULT STDMETHODCALLTYPE GetPropertyValue(int /*propertyId*/,
                                             VARIANT* ret) override
  {
    if (ret == nullptr)
      return E_INVALIDARG;
    VariantInit(ret);
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(
    RawElementProviderSimple** ret) override
  {
    if (ret == nullptr)
      return E_INVALIDARG;
    *ret = nullptr;
    if (hwnd == nullptr)
      return S_OK;
    return pUiaHostProviderFromHwnd(hwnd, ret);
  }

private:
  virtual ~WindowProvider() {}

  void raise(const std::wstring& text);
  static void flush(void* data);

  LONG refs;
  HWND hwnd;
  ULONGLONG created;
  std::vector<std::wstring> pending;
  bool scheduled;
};

void WindowProvider::raise(const std::wstring& text)
{
  BSTR message, activity;
  HRESULT hr;

  message = SysAllocString(text.c_str());
  activity = SysAllocString(L"TigerVNC");

  // Queued after whatever is being said
  hr = pUiaRaiseNotificationEvent(this, NotificationKind_Other,
                                  NotificationProcessing_ImportantAll,
                                  message, activity);
  if (FAILED(hr))
    vlog.error("UiaRaiseNotificationEvent failed: 0x%08lx", (long)hr);
  else
    vlog.debug("Notification raised");

  SysFreeString(message);
  SysFreeString(activity);
}

void WindowProvider::flush(void* data)
{
  WindowProvider* self = (WindowProvider*)data;

  self->scheduled = false;
  if (self->hwnd != nullptr) {
    for (const std::wstring& text : self->pending)
      self->raise(text);
  }
  self->pending.clear();

  self->Release();
}

void WindowProvider::announce(const char* text)
{
  ULONGLONG age;

  vlog.debug("Announcing: %s", text);

  pending.push_back(utf8_to_wide(text));

  if (scheduled)
    return;

  age = GetTickCount64() - created;
  if (age >= SETTLE_MS) {
    AddRef();
    flush(this);
    return;
  }

  scheduled = true;
  AddRef();
  Fl::add_timeout((SETTLE_MS - age) / 1000.0, flush, this);
}

// Classic subclassing, as SetWindowSubclass() isn't exported by name
// from the comctl32 we get without a manifest
static const wchar_t* const PROVIDER_PROP = L"TigerVNCUiaProvider";
static const wchar_t* const WNDPROC_PROP = L"TigerVNCUiaWndProc";

static LRESULT CALLBACK subclass_proc(HWND hwnd, UINT msg,
                                      WPARAM wParam, LPARAM lParam)
{
  WindowProvider* provider;
  WNDPROC orig;

  provider = (WindowProvider*)GetPropW(hwnd, PROVIDER_PROP);
  orig = (WNDPROC)GetPropW(hwnd, WNDPROC_PROP);

  switch (msg) {
  case WM_GETOBJECT:
    if (static_cast<long>(lParam) == UiaRootObjectId)
      return pUiaReturnRawElementProvider(hwnd, wParam, lParam, provider);
    break;
  case WM_NCDESTROY:
    pUiaReturnRawElementProvider(hwnd, 0, 0, nullptr);
    provider->detach();
    if (pUiaDisconnectProvider != nullptr)
      pUiaDisconnectProvider(provider);
    provider->Release();
    SetWindowLongPtrW(hwnd, GWLP_WNDPROC, (LONG_PTR)orig);
    RemovePropW(hwnd, PROVIDER_PROP);
    RemovePropW(hwnd, WNDPROC_PROP);
    break;
  }

  return CallWindowProcW(orig, hwnd, msg, wParam, lParam);
}

static WindowProvider* get_provider(Fl_Window* win)
{
  HWND hwnd;
  WindowProvider* provider;
  LONG_PTR orig;

  if (!load_uia())
    return nullptr;

  hwnd = fl_xid(win);
  if (hwnd == nullptr)
    return nullptr;

  provider = (WindowProvider*)GetPropW(hwnd, PROVIDER_PROP);
  if (provider != nullptr)
    return provider;

  provider = new WindowProvider(hwnd);
  SetPropW(hwnd, PROVIDER_PROP, provider);

  orig = GetWindowLongPtrW(hwnd, GWLP_WNDPROC);
  SetPropW(hwnd, WNDPROC_PROP, (HANDLE)orig);
  SetWindowLongPtrW(hwnd, GWLP_WNDPROC, (LONG_PTR)subclass_proc);

  return provider;
}

void win32_enable_announcements(Fl_Window* win)
{
  get_provider(win);
}

void win32_announce(Fl_Window* win, const char* text)
{
  WindowProvider* provider;

  if ((text == nullptr) || (*text == '\0'))
    return;

  provider = get_provider(win);
  if (provider == nullptr) {
    vlog.debug("Cannot announce (no UI Automation): %s", text);
    return;
  }

  provider->announce(text);
}
