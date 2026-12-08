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

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "win32_dialog.h"

#include <oleacc.h>
#include <wctype.h>

#include <algorithm>
#include <vector>

#include <FL/Fl.H>

#include <core/i18n.h>

#ifndef PSH_NOCONTEXTHELP
#define PSH_NOCONTEXTHELP 0x02000000
#endif

static const wchar_t* const STATE_PROP = L"TigerVNCDialogState";

struct DialogState {
  bool done;
  INT_PTR result;
};

struct OpenDialog {
  HWND hwnd;
  bool sheet;
};

static std::vector<OpenDialog> dialogs;
static HHOOK getmsg_hook = nullptr;

std::wstring utf8_to_wide(const char* str)
{
  std::wstring out;
  int len;

  if ((str == nullptr) || (*str == '\0'))
    return out;

  len = MultiByteToWideChar(CP_UTF8, 0, str, -1, nullptr, 0);
  if (len <= 0)
    return out;

  out.resize(len);
  MultiByteToWideChar(CP_UTF8, 0, str, -1, &out[0], len);
  out.resize(len - 1);

  return out;
}

std::string wide_to_utf8(const wchar_t* str)
{
  std::string out;
  int len;

  if ((str == nullptr) || (*str == L'\0'))
    return out;

  len = WideCharToMultiByte(CP_UTF8, 0, str, -1, nullptr, 0,
                            nullptr, nullptr);
  if (len <= 0)
    return out;

  out.resize(len);
  WideCharToMultiByte(CP_UTF8, 0, str, -1, &out[0], len,
                      nullptr, nullptr);
  out.resize(len - 1);

  return out;
}

void win32_dialog_set_text(HWND dlg, int id, const char* text)
{
  SetDlgItemTextW(dlg, id, utf8_to_wide(text).c_str());
}

std::string win32_dialog_get_text(HWND dlg, int id)
{
  HWND ctrl;
  int len;

  ctrl = GetDlgItem(dlg, id);
  if (ctrl == nullptr)
    return "";

  len = GetWindowTextLengthW(ctrl);
  std::vector<wchar_t> buf(len + 1);
  GetWindowTextW(ctrl, buf.data(), len + 1);

  return wide_to_utf8(buf.data());
}

// FLTK runs the message loop, and it doesn't know about dialog
// keyboard handling (Tab, arrow keys, Enter, Escape, Alt+letter). So
// we catch keyboard messages for our dialogs before FLTK dispatches
// them, give them to IsDialogMessage(), and turn the ones it handled
// into WM_NULL so FLTK doesn't process them a second time.
static LRESULT CALLBACK getmsg_proc(int code, WPARAM wParam,
                                    LPARAM lParam)
{
  if ((code == HC_ACTION) && (wParam == PM_REMOVE)) {
    MSG* msg = (MSG*)lParam;

    if ((msg->message >= WM_KEYFIRST) && (msg->message <= WM_KEYLAST)) {
      for (size_t i = dialogs.size(); i > 0; i--) {
        HWND dlg = dialogs[i - 1].hwnd;
        bool handled;

        if ((msg->hwnd != dlg) && !IsChild(dlg, msg->hwnd))
          continue;

        // Property sheets also need Ctrl+Tab to switch pages
        if (dialogs[i - 1].sheet)
          handled = SendMessageW(dlg, PSM_ISDIALOGMESSAGE, 0, (LPARAM)msg);
        else
          handled = IsDialogMessageW(dlg, msg);
        if (handled) {
          msg->message = WM_NULL;
          msg->wParam = 0;
          msg->lParam = 0;
        }

        break;
      }
    }
  }

  return CallNextHookEx(getmsg_hook, code, wParam, lParam);
}

static void push_dialog(HWND hwnd, bool sheet)
{
  if (dialogs.empty())
    getmsg_hook = SetWindowsHookExW(WH_GETMESSAGE, getmsg_proc,
                                    nullptr, GetCurrentThreadId());
  dialogs.push_back({hwnd, sheet});
}

static void pop_dialog(HWND hwnd)
{
  dialogs.erase(std::remove_if(dialogs.begin(), dialogs.end(),
                               [hwnd](const OpenDialog& d) {
                                 return d.hwnd == hwnd;
                               }),
                dialogs.end());
  if (dialogs.empty() && (getmsg_hook != nullptr)) {
    UnhookWindowsHookEx(getmsg_hook);
    getmsg_hook = nullptr;
  }
}

INT_PTR win32_dialog_run(int resource, DLGPROC proc, LPARAM param)
{
  DialogState state;
  HWND owner, dlg;

  state.done = false;
  state.result = -1;

  owner = GetActiveWindow();

  dlg = CreateDialogParamW(GetModuleHandleW(nullptr),
                           MAKEINTRESOURCEW(resource),
                           owner, proc, param);
  if (dlg == nullptr)
    return -1;

  SetPropW(dlg, STATE_PROP, &state);

  push_dialog(dlg, false);

  if (owner != nullptr)
    EnableWindow(owner, FALSE);

  ShowWindow(dlg, SW_SHOW);
  SetForegroundWindow(dlg);

  // Fl::wait() without a timeout returns immediately if there are no
  // FLTK windows, so give it an explicit (very long) one
  while (!state.done) {
    if (Fl::wait(1e20) < 0.0)
      break;
  }

  // Re-enable the owner before the dialog goes away, so that Windows
  // gives the focus back to it
  if (owner != nullptr)
    EnableWindow(owner, TRUE);

  pop_dialog(dlg);

  RemovePropW(dlg, STATE_PROP);
  DestroyWindow(dlg);

  return state.result;
}

void win32_dialog_end(HWND dlg, INT_PTR result)
{
  DialogState* state;

  state = (DialogState*)GetPropW(dlg, STATE_PROP);
  if (state == nullptr)
    return;

  state->result = result;
  state->done = true;

  ShowWindow(dlg, SW_HIDE);
}

void win32_dialog_collapse(HWND dlg, int top, int height)
{
  RECT band, rect;
  int delta;

  band.left = 0;
  band.right = 0;
  band.top = top;
  band.bottom = top + height;
  MapDialogRect(dlg, &band);

  delta = band.bottom - band.top;

  for (HWND child = GetWindow(dlg, GW_CHILD); child != nullptr;
       child = GetWindow(child, GW_HWNDNEXT)) {
    GetWindowRect(child, &rect);
    MapWindowPoints(nullptr, dlg, (POINT*)&rect, 2);

    if ((rect.top >= band.top) && (rect.top < band.bottom)) {
      ShowWindow(child, SW_HIDE);
      EnableWindow(child, FALSE);
    } else if (rect.top >= band.bottom) {
      SetWindowPos(child, nullptr, rect.left, rect.top - delta, 0, 0,
                   SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
  }

  GetWindowRect(dlg, &rect);
  SetWindowPos(dlg, nullptr, 0, 0,
               rect.right - rect.left, rect.bottom - rect.top - delta,
               SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

HWND win32_dialog_create_sheet(PROPSHEETHEADERW* psh)
{
  INITCOMMONCONTROLSEX icc;
  INT_PTR sheet;

  icc.dwSize = sizeof(icc);
  icc.dwICC = ICC_STANDARD_CLASSES | ICC_TAB_CLASSES |
              ICC_LISTVIEW_CLASSES | ICC_UPDOWN_CLASS;
  InitCommonControlsEx(&icc);

  psh->hwndParent = GetActiveWindow();
  psh->dwFlags |= PSH_MODELESS | PSH_NOCONTEXTHELP;

  sheet = PropertySheetW(psh);
  if ((sheet == 0) || (sheet == -1))
    return nullptr;

  return (HWND)sheet;
}

void win32_dialog_run_sheet(HWND sheet)
{
  HWND owner;

  owner = GetWindow(sheet, GW_OWNER);

  push_dialog(sheet, true);

  if (owner != nullptr)
    EnableWindow(owner, FALSE);

  ShowWindow(sheet, SW_SHOW);
  SetForegroundWindow(sheet);

  // A modeless property sheet has no current page once the user has
  // pressed OK or Cancel
  while (PropSheet_GetCurrentPageHwnd(sheet) != nullptr) {
    if (Fl::wait(1e20) < 0.0)
      break;
  }

  if (owner != nullptr)
    EnableWindow(owner, TRUE);

  pop_dialog(sheet);

  DestroyWindow(sheet);
}

static bool is_key_char(wchar_t c)
{
  return (c < 128) && iswalnum(c);
}

// Picks a character of text that can be typed with Alt and isn't used
// yet, preferring the start of a word. Only letters, unless digits is
// set. Returns its position, or -1.
static int pick_access_key(const std::wstring& text,
                           const std::wstring& used, bool digits)
{
  for (int pass = 0; pass < 2; pass++) {
    for (size_t i = 0; i < text.size(); i++) {
      wchar_t c = text[i];
      if (!is_key_char(c))
        continue;
      if (!digits && !iswalpha(c))
        continue;
      if ((pass == 0) && (i > 0) && is_key_char(text[i - 1]))
        continue;
      if (used.find((wchar_t)towupper(c)) != std::wstring::npos)
        continue;
      return i;
    }
  }

  return -1;
}

std::wstring win32_dialog_access_label(const char* msgid,
                                       std::wstring* used)
{
  std::wstring text, source;
  wchar_t key;
  size_t end;
  int pos;

  text = utf8_to_wide(_(msgid));

  // Already has one?
  if (text.find(L'&') != std::wstring::npos)
    return text;

  pos = pick_access_key(text, *used, false);
  if (pos >= 0) {
    *used += (wchar_t)towupper(text[pos]);
    text.insert(pos, L"&");
    return text;
  }

  // No usable letter in the translation, so take one from the English
  // text and show it in parentheses: "加载(&L)..."
  key = 0;
  source = utf8_to_wide(msgid);
  pos = pick_access_key(source, *used, false);
  if (pos >= 0)
    key = (wchar_t)towupper(source[pos]);

  // Digits are harder to find, but better than nothing ("H.&264")
  if (key == 0) {
    pos = pick_access_key(text, *used, true);
    if (pos >= 0) {
      *used += text[pos];
      text.insert(pos, L"&");
      return text;
    }
  }
  for (wchar_t c = L'A'; (key == 0) && (c <= L'Z'); c++) {
    if (used->find(c) == std::wstring::npos)
      key = c;
  }
  if (key == 0)
    return text;

  *used += key;

  // Before any trailing colon or ellipsis
  end = text.size();
  while (end > 0) {
    wchar_t c = text[end - 1];
    if ((c != L':') && (c != L'\uff1a') && (c != L'.') &&
        (c != L'\u2026') && (c != L' '))
      break;
    end--;
  }

  text.insert(end, std::wstring(L"(&") + key + L")");

  return text;
}

void win32_dialog_set_label(HWND dlg, int id, const char* msgid,
                            std::wstring* used)
{
  SetDlgItemTextW(dlg, id, win32_dialog_access_label(msgid, used).c_str());
}

// Defined here to not depend on what the import libraries provide
static const CLSID CLSID_AccPropServices_ =
  { 0xb5f8350b, 0x0548, 0x48b1,
    { 0xa6, 0xee, 0x88, 0xbd, 0x00, 0xb4, 0xa5, 0xe7 } };
static const IID IID_IAccPropServices_ =
  { 0x6e26e776, 0x04f0, 0x495d,
    { 0x80, 0xe4, 0x33, 0x30, 0x35, 0x2e, 0x31, 0x69 } };
static const GUID PROPID_ACC_NAME_ =
  { 0x608d3df8, 0x8128, 0x4aa7,
    { 0xa4, 0x28, 0xf5, 0x5e, 0x49, 0x26, 0x72, 0x91 } };

static IAccPropServices* get_acc_prop_services()
{
  static IAccPropServices* services = nullptr;
  static bool tried = false;

  if (tried)
    return services;
  tried = true;

  // Fine if COM is already initialised, in any mode
  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

  if (FAILED(CoCreateInstance(CLSID_AccPropServices_, nullptr,
                              CLSCTX_INPROC_SERVER,
                              IID_IAccPropServices_,
                              (void**)&services)))
    services = nullptr;

  return services;
}

void win32_set_accessible_name(HWND ctrl, const char* name)
{
  IAccPropServices* services;
  std::wstring wname;

  services = get_acc_prop_services();
  if ((services == nullptr) || (ctrl == nullptr))
    return;

  // Strip access key markers, they aren't part of the name
  wname = utf8_to_wide(name);
  wname.erase(std::remove(wname.begin(), wname.end(), L'&'),
              wname.end());

  services->SetHwndPropStr(ctrl, OBJID_CLIENT, CHILDID_SELF,
                           PROPID_ACC_NAME_, wname.c_str());
}

void win32_clear_accessible_name(HWND ctrl)
{
  IAccPropServices* services;
  MSAAPROPID props[] = { PROPID_ACC_NAME_ };

  services = get_acc_prop_services();
  if ((services == nullptr) || (ctrl == nullptr))
    return;

  services->ClearHwndProps(ctrl, OBJID_CLIENT, CHILDID_SELF, props, 1);
}
