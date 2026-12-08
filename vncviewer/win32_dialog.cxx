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

#include <algorithm>
#include <vector>

#include <FL/Fl.H>

static const wchar_t* const STATE_PROP = L"TigerVNCDialogState";

struct DialogState {
  bool done;
  INT_PTR result;
};

static std::vector<HWND> dialogs;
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
        HWND dlg = dialogs[i - 1];

        if ((msg->hwnd != dlg) && !IsChild(dlg, msg->hwnd))
          continue;

        if (IsDialogMessageW(dlg, msg)) {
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

  if (dialogs.empty())
    getmsg_hook = SetWindowsHookExW(WH_GETMESSAGE, getmsg_proc,
                                    nullptr, GetCurrentThreadId());
  dialogs.push_back(dlg);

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

  dialogs.erase(std::remove(dialogs.begin(), dialogs.end(), dlg),
                dialogs.end());
  if (dialogs.empty() && (getmsg_hook != nullptr)) {
    UnhookWindowsHookEx(getmsg_hook);
    getmsg_hook = nullptr;
  }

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
