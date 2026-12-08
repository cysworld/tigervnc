/* Copyright 2024 Adam Halim for Cendio AB
 * Copyright 2011-2026 Pierre Ossman for Cendio AB
 *
 * This is free software; you can redistribute it and/or modify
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

#ifdef WIN32
#include "win32_dialog.h"
#endif

#include <assert.h>

#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Pixmap.H>
#include <FL/Fl_Return_Button.H>
#include <FL/fl_ask.H>

#include <core/Configuration.h>
#include <core/i18n.h>

#include "fltk/Fl_Password_Input.h"
#include "fltk/layout.h"

#include "AuthDialog.h"
#include "parameters.h"
#ifdef WIN32
#include "resource.h"
#endif

/* xpm:s predate const, so they have invalid definitions */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wwrite-strings"
#include "../media/secure.xpm"
#include "../media/insecure.xpm"
#pragma GCC diagnostic pop

static Fl_Pixmap secure_icon(secure);
static Fl_Pixmap insecure_icon(insecure);

AuthDialog::AuthDialog(bool secure_, bool needsUser, bool needsPassword)
  : Fl_Window(410, 0, _("VNC authentication"))
{
  int x, y;

  Fl_Box* banner;
  Fl_Box* icon;
  Fl_Button* button;

  result_ = 0;

  banner = new Fl_Box(0, 0,  w(), 20);
  banner->align(FL_ALIGN_CENTER|FL_ALIGN_INSIDE|FL_ALIGN_IMAGE_NEXT_TO_TEXT);
  banner->box(FL_FLAT_BOX);
  if (secure_) {
    banner->label(_("This connection is secure"));
    banner->color(FL_GREEN);
    banner->image(secure_icon);
  } else {
    banner->label(_("This connection is not secure"));
    banner->color(FL_RED);
    banner->image(insecure_icon);
  }

  x = OUTER_MARGIN;
  y = banner->h() + OUTER_MARGIN;

  /* Mimic a fl_ask() box */
  icon = new Fl_Box(x, y, 50, 50, "?");
  icon->box(FL_UP_BOX);
  icon->labelfont(FL_TIMES_BOLD);
  icon->labelsize(34);
  icon->color(FL_WHITE);
  icon->labelcolor(FL_BLUE);

  x += icon->w() + INNER_MARGIN;
  y += INNER_MARGIN;

  if (needsUser) {
    y += INPUT_LABEL_OFFSET;
    username = new Fl_Input(x, y,  w()- x - OUTER_MARGIN,
                            INPUT_HEIGHT, _("Username:"));
    username->align(FL_ALIGN_LEFT | FL_ALIGN_TOP);
    y += INPUT_HEIGHT + INNER_MARGIN;
  } else {
    username = nullptr;
  }

  if (needsPassword) {
    y += INPUT_LABEL_OFFSET;
    passwd = new Fl_Password_Input(x, y,  w()- x - OUTER_MARGIN,
                                   INPUT_HEIGHT, _("Password:"));
    passwd->align(FL_ALIGN_LEFT | FL_ALIGN_TOP);
    y += INPUT_HEIGHT + INNER_MARGIN;

    if (reconnectOnError) {
      keepPasswdCheckbox = new Fl_Check_Button(LBLRIGHT(x, y,
                                                        CHECK_MIN_WIDTH,
                                                        CHECK_HEIGHT,
                                                        _("Keep password for reconnect")));
      y += CHECK_HEIGHT + INNER_MARGIN;
    } else {
      keepPasswdCheckbox = nullptr;
    }
  } else {
    passwd = nullptr;
    keepPasswdCheckbox = nullptr;
  }

  x = w() - OUTER_MARGIN;
  y += OUTER_MARGIN - INNER_MARGIN;

  x -= BUTTON_WIDTH;
  button = new Fl_Return_Button(x, y, BUTTON_WIDTH,
                                BUTTON_HEIGHT, fl_ok);
  button->callback(button_cb, 1);
  x -= INNER_MARGIN;

  x -= BUTTON_WIDTH;
  button = new Fl_Button(x, y, BUTTON_WIDTH, BUTTON_HEIGHT, fl_cancel);
  button->callback(button_cb, 0);
  button->shortcut(FL_Escape);
  x -= INNER_MARGIN;

  y += BUTTON_HEIGHT;

  y += OUTER_MARGIN;

  end();

  size(w(), y);

  set_modal();
}

AuthDialog::~AuthDialog()
{
}

int AuthDialog::result()
{
  return result_;
}

std::string AuthDialog::getUser()
{
  return username->value();
}

std::string AuthDialog::getPassword()
{
  if (passwd)
    return passwd->value();
  return "";
}

bool AuthDialog::getKeepPassword()
{
  if (keepPasswdCheckbox)
    return keepPasswdCheckbox->value();
  return false;
}

void AuthDialog::button_cb(Fl_Widget *w, long val)
{
  AuthDialog* self;

  self = dynamic_cast<AuthDialog*>(w->window());
  assert(self != nullptr);

  self->result_ = val;
  self->hide();
}

#ifdef WIN32

// Rows of IDD_AUTH in vncviewer.rc.in, in dialog units
static const int AUTH_ROW_USER_TOP = 22;
static const int AUTH_ROW_USER_HEIGHT = 30;
static const int AUTH_ROW_PASSWORD_TOP = 52;
static const int AUTH_ROW_PASSWORD_HEIGHT = 42;
static const int AUTH_ROW_KEEP_TOP = 94;
static const int AUTH_ROW_KEEP_HEIGHT = 14;

struct NativeAuth {
  bool secure;
  bool needsUser;
  bool needsPassword;
  bool showKeep;

  WCHAR passwordChar;

  std::string user;
  std::string password;
  bool keep;
};

static void native_auth_init(HWND hwnd, NativeAuth* self)
{
  HICON icon;
  std::string label;

  SetWindowTextW(hwnd, utf8_to_wide(_("VNC authentication")).c_str());

  win32_dialog_set_text(hwnd, IDC_AUTH_SECURITY,
                        self->secure ? _("This connection is secure")
                                     : _("This connection is not secure"));

  // "&" gives Alt+letter shortcuts to the input fields
  label = std::string("&") + _("Username:");
  win32_dialog_set_text(hwnd, IDC_AUTH_USER_LABEL, label.c_str());
  label = std::string("&") + _("Password:");
  win32_dialog_set_text(hwnd, IDC_AUTH_PASSWORD_LABEL, label.c_str());

  win32_dialog_set_text(hwnd, IDC_AUTH_SHOW, _("Show password"));
  win32_dialog_set_text(hwnd, IDC_AUTH_KEEP,
                        _("Keep password for reconnect"));
  win32_dialog_set_text(hwnd, IDOK, fl_ok);
  win32_dialog_set_text(hwnd, IDCANCEL, fl_cancel);

  icon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDI_ICON));
  if (icon != nullptr) {
    SendMessageW(hwnd, WM_SETICON, ICON_BIG, (LPARAM)icon);
    SendMessageW(hwnd, WM_SETICON, ICON_SMALL, (LPARAM)icon);
  }

  self->passwordChar = (WCHAR)SendDlgItemMessageW(hwnd, IDC_AUTH_PASSWORD,
                                                  EM_GETPASSWORDCHAR,
                                                  0, 0);

  // Remove what isn't needed, from the bottom up
  if (!self->showKeep)
    win32_dialog_collapse(hwnd, AUTH_ROW_KEEP_TOP, AUTH_ROW_KEEP_HEIGHT);
  if (!self->needsPassword)
    win32_dialog_collapse(hwnd, AUTH_ROW_PASSWORD_TOP,
                          AUTH_ROW_PASSWORD_HEIGHT);
  if (!self->needsUser)
    win32_dialog_collapse(hwnd, AUTH_ROW_USER_TOP, AUTH_ROW_USER_HEIGHT);

  SetFocus(GetDlgItem(hwnd, self->needsUser ? IDC_AUTH_USER
                                            : IDC_AUTH_PASSWORD));
}

static INT_PTR CALLBACK native_auth_proc(HWND hwnd, UINT msg,
                                         WPARAM wParam, LPARAM lParam)
{
  NativeAuth* self;

  self = (NativeAuth*)GetWindowLongPtrW(hwnd, DWLP_USER);

  switch (msg) {
  case WM_INITDIALOG:
    self = (NativeAuth*)lParam;
    SetWindowLongPtrW(hwnd, DWLP_USER, (LONG_PTR)self);
    native_auth_init(hwnd, self);
    // We set the focus ourselves
    return FALSE;

  case WM_COMMAND:
    switch (LOWORD(wParam)) {
    case IDC_AUTH_SHOW: {
      HWND edit;
      bool show;

      show = IsDlgButtonChecked(hwnd, IDC_AUTH_SHOW) == BST_CHECKED;
      edit = GetDlgItem(hwnd, IDC_AUTH_PASSWORD);

      SendMessageW(edit, EM_SETPASSWORDCHAR,
                   show ? 0 : self->passwordChar, 0);
      InvalidateRect(edit, nullptr, TRUE);
      return TRUE;
    }

    case IDOK:
      self->user = win32_dialog_get_text(hwnd, IDC_AUTH_USER);
      self->password = win32_dialog_get_text(hwnd, IDC_AUTH_PASSWORD);
      self->keep = IsDlgButtonChecked(hwnd, IDC_AUTH_KEEP) == BST_CHECKED;
      win32_dialog_end(hwnd, IDOK);
      return TRUE;

    case IDCANCEL:
      win32_dialog_end(hwnd, IDCANCEL);
      return TRUE;
    }
    break;
  }

  return FALSE;
}

bool AuthDialog::runNative(bool secure, bool needsUser,
                           bool needsPassword, std::string* user,
                           std::string* password, bool* keepPassword)
{
  NativeAuth self;

  self.secure = secure;
  self.needsUser = needsUser;
  self.needsPassword = needsPassword;
  self.showKeep = needsPassword && reconnectOnError;
  self.passwordChar = L'*';
  self.keep = false;

  if (win32_dialog_run(IDD_AUTH, native_auth_proc,
                       (LPARAM)&self) != IDOK)
    return false;

  if (user)
    *user = self.user;
  if (password)
    *password = self.password;
  if (keepPassword)
    *keepPassword = self.showKeep && self.keep;

  return true;
}

#endif
