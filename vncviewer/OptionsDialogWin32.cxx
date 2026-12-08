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

// Native version of the options dialog for Windows. FLTK widgets are
// invisible to screen readers there, so the options are shown in a
// standard property sheet instead. The (never shown) FLTK dialog is
// used as the model: its loadOptions() fills in its widgets, those
// values are copied to the native controls and back, and its
// storeOptions() saves them. That way the parameters are handled
// exactly as on other platforms.

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "win32_dialog.h"

#include <string.h>

#include <set>
#include <string>
#include <vector>

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Int_Input.H>
#include <FL/Fl_Round_Button.H>
#include <FL/Fl_Toggle_Button.H>

#include <core/i18n.h>
#include <core/string.h>

#include "fltk/Fl_Monitor_Arrangement.h"
#include "OptionsDialog.h"
#include "resource.h"

#ifndef PSP_PREMATURE
#define PSP_PREMATURE 0x00000400
#endif

struct OptionsDialog::Native {
  OptionsDialog* dialog;
  std::vector<HWND> pages;
  bool stored;

  HWND item(int id) const;
  bool checked(int id) const;
  void check(int id, bool on);
  void enable(int id, bool on);
  void hide(int id);
  void setText(int id, const char* text);
  std::string getText(int id) const;

  void initPage(HWND page, int resource);
  void load();
  void store();
  void fillMonitors();
  void updateStates();
  void updateShortcutsText();
  void command(int id);

  static INT_PTR CALLBACK proc(HWND hwnd, UINT msg,
                               WPARAM wParam, LPARAM lParam);
};

HWND OptionsDialog::Native::item(int id) const
{
  for (HWND page : pages) {
    HWND ctrl = GetDlgItem(page, id);
    if (ctrl != nullptr)
      return ctrl;
  }
  return nullptr;
}

bool OptionsDialog::Native::checked(int id) const
{
  HWND ctrl = item(id);
  if (ctrl == nullptr)
    return false;
  return SendMessageW(ctrl, BM_GETCHECK, 0, 0) == BST_CHECKED;
}

void OptionsDialog::Native::check(int id, bool on)
{
  HWND ctrl = item(id);
  if (ctrl != nullptr)
    SendMessageW(ctrl, BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0);
}

void OptionsDialog::Native::enable(int id, bool on)
{
  HWND ctrl = item(id);
  if (ctrl != nullptr)
    EnableWindow(ctrl, on);
}

void OptionsDialog::Native::hide(int id)
{
  HWND ctrl = item(id);
  if (ctrl != nullptr) {
    ShowWindow(ctrl, SW_HIDE);
    EnableWindow(ctrl, FALSE);
  }
}

void OptionsDialog::Native::setText(int id, const char* text)
{
  HWND ctrl = item(id);
  if (ctrl != nullptr)
    SetWindowTextW(ctrl, utf8_to_wide(text).c_str());
}

std::string OptionsDialog::Native::getText(int id) const
{
  HWND ctrl = item(id);
  if (ctrl == nullptr)
    return "";
  return win32_dialog_get_text(GetParent(ctrl), id);
}

void OptionsDialog::Native::initPage(HWND page, int resource)
{
  // Access keys only need to be unique within a page
  std::wstring used;

  switch (resource) {
  case IDD_OPT_COMPRESSION:
    win32_dialog_set_label(page, IDC_OPT_AUTOSELECT, "Auto select", &used);
    win32_dialog_set_label(page, IDC_OPT_JPEG,
                           "Allow JPEG compression", &used);
    win32_dialog_set_text(page, IDC_OPT_ENCODING_GROUP,
                          _("Preferred encoding"));
    win32_dialog_set_label(page, IDC_OPT_TIGHT, "Tight", &used);
    win32_dialog_set_label(page, IDC_OPT_ENC_JPEG, "JPEG", &used);
    win32_dialog_set_label(page, IDC_OPT_ZRLE, "ZRLE", &used);
    win32_dialog_set_label(page, IDC_OPT_HEXTILE, "Hextile", &used);
    win32_dialog_set_label(page, IDC_OPT_H264, "H.264", &used);
    win32_dialog_set_label(page, IDC_OPT_RAW, "Raw", &used);
    win32_dialog_set_text(page, IDC_OPT_COLOR_GROUP, _("Color level"));
    win32_dialog_set_label(page, IDC_OPT_COLOR_FULL, "Full", &used);
    win32_dialog_set_label(page, IDC_OPT_COLOR_MEDIUM, "Medium", &used);
    win32_dialog_set_label(page, IDC_OPT_COLOR_LOW, "Low", &used);
    win32_dialog_set_label(page, IDC_OPT_COLOR_VERYLOW, "Very low", &used);
    win32_dialog_set_label(page, IDC_OPT_COMPRESS,
                           "Custom compression level", &used);
    win32_dialog_set_label(page, IDC_OPT_COMPRESS_LABEL,
                           "level (0=fast, 9=best)", &used);
    win32_dialog_set_text(page, IDC_OPT_QUALITY_GROUP, _("Quality level"));
    win32_dialog_set_label(page, IDC_OPT_QUALITY_LABEL,
                           "quality (0=poor, 9=best)", &used);
    SendDlgItemMessageW(page, IDC_OPT_COMPRESS_SPIN, UDM_SETRANGE32, 0, 9);
    SendDlgItemMessageW(page, IDC_OPT_QUALITY_SPIN, UDM_SETRANGE32, 0, 9);
    SendDlgItemMessageW(page, IDC_OPT_COMPRESS_LEVEL, EM_SETLIMITTEXT, 1, 0);
    SendDlgItemMessageW(page, IDC_OPT_QUALITY_LEVEL, EM_SETLIMITTEXT, 1, 0);
    break;
  case IDD_OPT_SECURITY:
    win32_dialog_set_text(page, IDC_OPT_ENC_GROUP, _("Encryption"));
    win32_dialog_set_label(page, IDC_OPT_ENC_NONE, "None", &used);
    win32_dialog_set_label(page, IDC_OPT_ENC_TLS,
                           "TLS with anonymous certificates", &used);
    win32_dialog_set_label(page, IDC_OPT_ENC_X509,
                           "TLS with X509 certificates", &used);
    win32_dialog_set_label(page, IDC_OPT_CA_LABEL,
                           "Path to X509 CA certificate", &used);
    win32_dialog_set_label(page, IDC_OPT_CRL_LABEL,
                           "Path to X509 CRL file", &used);
    win32_dialog_set_label(page, IDC_OPT_ENC_RSAAES, "RSA-AES", &used);
    win32_dialog_set_text(page, IDC_OPT_AUTH_GROUP, _("Authentication"));
    win32_dialog_set_label(page, IDC_OPT_AUTH_NONE, "None", &used);
    win32_dialog_set_label(page, IDC_OPT_AUTH_VNC,
                           "Standard VNC (insecure without encryption)",
                           &used);
    win32_dialog_set_label(page, IDC_OPT_AUTH_PLAIN,
                           "Username and password (insecure without "
                           "encryption)", &used);
    break;
  case IDD_OPT_INPUT:
    win32_dialog_set_label(page, IDC_OPT_VIEWONLY,
                           "View only (ignore mouse and keyboard)", &used);
    win32_dialog_set_text(page, IDC_OPT_MOUSE_GROUP, _("Mouse"));
    win32_dialog_set_label(page, IDC_OPT_EMULATEMB,
                           "Emulate middle mouse button", &used);
    win32_dialog_set_label(page, IDC_OPT_ALWAYSCURSOR,
                           "Show local cursor when not provided by server",
                           &used);
    win32_dialog_set_label(page, IDC_OPT_CURSORTYPE_LABEL,
                           "Cursor type", &used);
    SendDlgItemMessageW(page, IDC_OPT_CURSORTYPE, CB_ADDSTRING, 0,
                        (LPARAM)utf8_to_wide(_("Dot")).c_str());
    SendDlgItemMessageW(page, IDC_OPT_CURSORTYPE, CB_ADDSTRING, 0,
                        (LPARAM)utf8_to_wide(_("System")).c_str());
    win32_dialog_set_text(page, IDC_OPT_KEYBOARD_GROUP, _("Keyboard"));
    win32_dialog_set_label(page, IDC_OPT_SYSTEMKEYS,
                           "Always send all keyboard input in full screen",
                           &used);
    win32_dialog_set_text(page, IDC_OPT_CLIPBOARD_GROUP, _("Clipboard"));
    win32_dialog_set_label(page, IDC_OPT_ACCEPTCLIP,
                           "Accept clipboard from server", &used);
    win32_dialog_set_label(page, IDC_OPT_SENDCLIP,
                           "Send clipboard to server", &used);
    break;
  case IDD_OPT_SHORTCUTS:
    win32_dialog_set_text(page, IDC_OPT_MODIFIERS_GROUP,
                          _("Modifier keys for keyboard shortcuts:"));
    win32_dialog_set_label(page, IDC_OPT_CTRL, "Ctrl", &used);
    win32_dialog_set_label(page, IDC_OPT_SHIFT, "Shift", &used);
    win32_dialog_set_label(page, IDC_OPT_ALT, "Alt", &used);
    win32_dialog_set_label(page, IDC_OPT_SUPER, "Win", &used);
    // The explanation is a read only text field, so that it can be
    // reached with Tab and read line by line. It has no label.
    win32_set_accessible_name(GetDlgItem(page, IDC_OPT_SHORTCUTS_TEXT),
                              _("Keyboard shortcuts"));
    break;
  case IDD_OPT_DISPLAY:
    {
      HWND list;
      LVCOLUMNW column;
      RECT rect;

      win32_dialog_set_text(page, IDC_OPT_DISPLAYMODE_GROUP,
                            _("Display mode"));
      win32_dialog_set_label(page, IDC_OPT_WINDOWED, "Windowed", &used);
      win32_dialog_set_label(page, IDC_OPT_FS_CURRENT,
                             "Full screen on current monitor", &used);
      win32_dialog_set_label(page, IDC_OPT_FS_ALL,
                             "Full screen on all monitors", &used);
      win32_dialog_set_label(page, IDC_OPT_FS_SELECTED,
                             "Full screen on selected monitor(s)", &used);

      // A list with check boxes replaces the monitor picture
      list = GetDlgItem(page, IDC_OPT_MONITORS);
      ListView_SetExtendedListViewStyle(list, LVS_EX_CHECKBOXES |
                                              LVS_EX_FULLROWSELECT);
      GetClientRect(list, &rect);
      memset(&column, 0, sizeof(column));
      column.mask = LVCF_WIDTH;
      column.cx = rect.right - rect.left - GetSystemMetrics(SM_CXVSCROLL);
      // Explicit W messages, as the ListView_* macros follow UNICODE
      SendMessageW(list, LVM_INSERTCOLUMNW, 0, (LPARAM)&column);
      win32_set_accessible_name(list,
                                _("Full screen on selected monitor(s)"));
    }
    break;
  case IDD_OPT_MISC:
    win32_dialog_set_label(page, IDC_OPT_SHARED,
                           "Shared (don't disconnect other viewers)", &used);
    win32_dialog_set_label(page, IDC_OPT_RECONNECT,
                           "Ask to reconnect on connection errors", &used);
    win32_dialog_set_label(page, IDC_OPT_AUDIO,
                           "Play audio from the server", &used);
    break;
  }
}

// FLTK widgets -> native controls
void OptionsDialog::Native::load()
{
  OptionsDialog* d = dialog;

  /* Compression */
  check(IDC_OPT_AUTOSELECT, d->autoselectCheckbox->value());
  check(IDC_OPT_JPEG, d->jpegCheckbox->value());

  check(IDC_OPT_TIGHT, d->tightButton->value());
  check(IDC_OPT_ENC_JPEG, d->jpegButton->value());
  check(IDC_OPT_ZRLE, d->zrleButton->value());
  check(IDC_OPT_HEXTILE, d->hextileButton->value());
#ifdef HAVE_H264
  check(IDC_OPT_H264, d->h264Button->value());
#else
  hide(IDC_OPT_H264);
#endif
  check(IDC_OPT_RAW, d->rawButton->value());

  check(IDC_OPT_COLOR_FULL, d->fullcolorCheckbox->value());
  check(IDC_OPT_COLOR_MEDIUM, d->mediumcolorCheckbox->value());
  check(IDC_OPT_COLOR_LOW, d->lowcolorCheckbox->value());
  check(IDC_OPT_COLOR_VERYLOW, d->verylowcolorCheckbox->value());

  check(IDC_OPT_COMPRESS, d->compressionCheckbox->value());
  setText(IDC_OPT_COMPRESS_LEVEL, d->compressionInput->value());
  setText(IDC_OPT_QUALITY_LEVEL, d->jpegInput->value());

  /* Security */
#if defined(HAVE_GNUTLS) || defined(HAVE_NETTLE)
  check(IDC_OPT_ENC_NONE, d->encNoneCheckbox->value());
#ifdef HAVE_GNUTLS
  check(IDC_OPT_ENC_TLS, d->encTLSCheckbox->value());
  check(IDC_OPT_ENC_X509, d->encX509Checkbox->value());
  setText(IDC_OPT_CA, d->caInput->value());
  setText(IDC_OPT_CRL, d->crlInput->value());
#else
  hide(IDC_OPT_ENC_TLS);
  hide(IDC_OPT_ENC_X509);
  hide(IDC_OPT_CA_LABEL);
  hide(IDC_OPT_CA);
  hide(IDC_OPT_CRL_LABEL);
  hide(IDC_OPT_CRL);
#endif
#ifdef HAVE_NETTLE
  check(IDC_OPT_ENC_RSAAES, d->encRSAAESCheckbox->value());
#else
  hide(IDC_OPT_ENC_RSAAES);
#endif
  check(IDC_OPT_AUTH_NONE, d->authNoneCheckbox->value());
  check(IDC_OPT_AUTH_VNC, d->authVncCheckbox->value());
  check(IDC_OPT_AUTH_PLAIN, d->authPlainCheckbox->value());
#endif

  /* Input */
  check(IDC_OPT_VIEWONLY, d->viewOnlyCheckbox->value());
  check(IDC_OPT_EMULATEMB, d->emulateMBCheckbox->value());
  check(IDC_OPT_ALWAYSCURSOR, d->alwaysCursorCheckbox->value());
  SendMessageW(item(IDC_OPT_CURSORTYPE), CB_SETCURSEL,
               d->cursorTypeChoice->value() == 1 ? 1 : 0, 0);
  check(IDC_OPT_SYSTEMKEYS, d->systemKeysCheckbox->value());
  check(IDC_OPT_ACCEPTCLIP, d->acceptClipboardCheckbox->value());
  check(IDC_OPT_SENDCLIP, d->sendClipboardCheckbox->value());

  /* Keyboard shortcuts */
  check(IDC_OPT_CTRL, d->ctrlButton->value());
  check(IDC_OPT_SHIFT, d->shiftButton->value());
  check(IDC_OPT_ALT, d->altButton->value());
  check(IDC_OPT_SUPER, d->superButton->value());

  /* Display */
  check(IDC_OPT_WINDOWED, d->windowedButton->value());
  check(IDC_OPT_FS_CURRENT, d->currentMonitorButton->value());
  check(IDC_OPT_FS_ALL, d->allMonitorsButton->value());
  check(IDC_OPT_FS_SELECTED, d->selectedMonitorsButton->value());
  fillMonitors();

  /* Misc. */
  check(IDC_OPT_SHARED, d->sharedCheckbox->value());
  check(IDC_OPT_RECONNECT, d->reconnectCheckbox->value());
#ifdef HAVE_AUDIO
  check(IDC_OPT_AUDIO, d->audioCheckbox->value());
#else
  hide(IDC_OPT_AUDIO);
#endif

  updateStates();
  updateShortcutsText();
}

void OptionsDialog::Native::fillMonitors()
{
  HWND list;
  std::set<int> selected;

  list = item(IDC_OPT_MONITORS);
  if (list == nullptr)
    return;

  selected = dialog->monitorArrangement->value();

  ListView_DeleteAllItems(list);

  for (int i = 0; i < Fl::screen_count(); i++) {
    LVITEMW lvi;
    std::wstring text;

    // Numbered, as several monitors can have the same description
    text = utf8_to_wide(core::format("%d. %s", i + 1,
                                     dialog->monitorArrangement->description(i).c_str()).c_str());

    memset(&lvi, 0, sizeof(lvi));
    lvi.mask = LVIF_TEXT | LVIF_PARAM;
    lvi.iItem = i;
    lvi.pszText = (LPWSTR)text.c_str();
    lvi.lParam = i;
    SendMessageW(list, LVM_INSERTITEMW, 0, (LPARAM)&lvi);

    ListView_SetCheckState(list, i, selected.count(i) > 0);
  }

  // Something has to have the focus for the list to be read sensibly
  ListView_SetItemState(list, 0, LVIS_FOCUSED | LVIS_SELECTED,
                        LVIS_FOCUSED | LVIS_SELECTED);
}

// Native controls -> FLTK widgets
void OptionsDialog::Native::store()
{
  OptionsDialog* d = dialog;

  /* Compression */
  d->autoselectCheckbox->value(checked(IDC_OPT_AUTOSELECT));
  d->jpegCheckbox->value(checked(IDC_OPT_JPEG));

  d->tightButton->value(checked(IDC_OPT_TIGHT));
  d->jpegButton->value(checked(IDC_OPT_ENC_JPEG));
  d->zrleButton->value(checked(IDC_OPT_ZRLE));
  d->hextileButton->value(checked(IDC_OPT_HEXTILE));
#ifdef HAVE_H264
  d->h264Button->value(checked(IDC_OPT_H264));
#endif
  d->rawButton->value(checked(IDC_OPT_RAW));

  d->fullcolorCheckbox->value(checked(IDC_OPT_COLOR_FULL));
  d->mediumcolorCheckbox->value(checked(IDC_OPT_COLOR_MEDIUM));
  d->lowcolorCheckbox->value(checked(IDC_OPT_COLOR_LOW));
  d->verylowcolorCheckbox->value(checked(IDC_OPT_COLOR_VERYLOW));

  d->compressionCheckbox->value(checked(IDC_OPT_COMPRESS));
  d->compressionInput->value(getText(IDC_OPT_COMPRESS_LEVEL).c_str());
  d->jpegInput->value(getText(IDC_OPT_QUALITY_LEVEL).c_str());

  /* Security */
#if defined(HAVE_GNUTLS) || defined(HAVE_NETTLE)
  d->encNoneCheckbox->value(checked(IDC_OPT_ENC_NONE));
#ifdef HAVE_GNUTLS
  d->encTLSCheckbox->value(checked(IDC_OPT_ENC_TLS));
  d->encX509Checkbox->value(checked(IDC_OPT_ENC_X509));
  d->caInput->value(getText(IDC_OPT_CA).c_str());
  d->crlInput->value(getText(IDC_OPT_CRL).c_str());
#endif
#ifdef HAVE_NETTLE
  d->encRSAAESCheckbox->value(checked(IDC_OPT_ENC_RSAAES));
#endif
  d->authNoneCheckbox->value(checked(IDC_OPT_AUTH_NONE));
  d->authVncCheckbox->value(checked(IDC_OPT_AUTH_VNC));
  d->authPlainCheckbox->value(checked(IDC_OPT_AUTH_PLAIN));
#endif

  /* Input */
  d->viewOnlyCheckbox->value(checked(IDC_OPT_VIEWONLY));
  d->emulateMBCheckbox->value(checked(IDC_OPT_EMULATEMB));
  d->alwaysCursorCheckbox->value(checked(IDC_OPT_ALWAYSCURSOR));
  d->cursorTypeChoice->value(
    SendMessageW(item(IDC_OPT_CURSORTYPE), CB_GETCURSEL, 0, 0) == 1 ? 1 : 0);
  d->systemKeysCheckbox->value(checked(IDC_OPT_SYSTEMKEYS));
  d->acceptClipboardCheckbox->value(checked(IDC_OPT_ACCEPTCLIP));
  d->sendClipboardCheckbox->value(checked(IDC_OPT_SENDCLIP));

  /* Keyboard shortcuts */
  d->ctrlButton->value(checked(IDC_OPT_CTRL));
  d->shiftButton->value(checked(IDC_OPT_SHIFT));
  d->altButton->value(checked(IDC_OPT_ALT));
  d->superButton->value(checked(IDC_OPT_SUPER));

  /* Display */
  d->windowedButton->value(checked(IDC_OPT_WINDOWED));
  d->currentMonitorButton->value(checked(IDC_OPT_FS_CURRENT));
  d->allMonitorsButton->value(checked(IDC_OPT_FS_ALL));
  d->selectedMonitorsButton->value(checked(IDC_OPT_FS_SELECTED));

  {
    HWND list;
    std::set<int> selected;

    list = item(IDC_OPT_MONITORS);
    for (int i = 0; i < ListView_GetItemCount(list); i++) {
      if (ListView_GetCheckState(list, i))
        selected.insert(i);
    }

    d->monitorArrangement->value(selected);
  }

  /* Misc. */
  d->sharedCheckbox->value(checked(IDC_OPT_SHARED));
  d->reconnectCheckbox->value(checked(IDC_OPT_RECONNECT));
#ifdef HAVE_AUDIO
  d->audioCheckbox->value(checked(IDC_OPT_AUDIO));
#endif
}

// Same dependencies as the handle*() callbacks of the FLTK dialog
void OptionsDialog::Native::updateStates()
{
  bool on;

  on = !checked(IDC_OPT_AUTOSELECT);
  for (int id : { IDC_OPT_ENCODING_GROUP, IDC_OPT_TIGHT, IDC_OPT_ENC_JPEG,
                  IDC_OPT_ZRLE, IDC_OPT_HEXTILE, IDC_OPT_RAW,
                  IDC_OPT_COLOR_GROUP, IDC_OPT_COLOR_FULL,
                  IDC_OPT_COLOR_MEDIUM, IDC_OPT_COLOR_LOW,
                  IDC_OPT_COLOR_VERYLOW, IDC_OPT_QUALITY_GROUP,
                  IDC_OPT_QUALITY_LABEL, IDC_OPT_QUALITY_LEVEL,
                  IDC_OPT_QUALITY_SPIN })
    enable(id, on);
#ifdef HAVE_H264
  enable(IDC_OPT_H264, on);
#endif

  on = checked(IDC_OPT_COMPRESS);
  enable(IDC_OPT_COMPRESS_LABEL, on);
  enable(IDC_OPT_COMPRESS_LEVEL, on);
  enable(IDC_OPT_COMPRESS_SPIN, on);

#ifdef HAVE_GNUTLS
  on = checked(IDC_OPT_ENC_X509);
  enable(IDC_OPT_CA_LABEL, on);
  enable(IDC_OPT_CA, on);
  enable(IDC_OPT_CRL_LABEL, on);
  enable(IDC_OPT_CRL, on);
#endif

  on = checked(IDC_OPT_ALWAYSCURSOR);
  enable(IDC_OPT_CURSORTYPE_LABEL, on);
  enable(IDC_OPT_CURSORTYPE, on);

  enable(IDC_OPT_MONITORS, checked(IDC_OPT_FS_SELECTED));
}

void OptionsDialog::Native::updateShortcutsText()
{
  OptionsDialog* d = dialog;
  std::string text, out;

  // Let the FLTK dialog compose the text, as it knows how
  d->ctrlButton->value(checked(IDC_OPT_CTRL));
  d->shiftButton->value(checked(IDC_OPT_SHIFT));
  d->altButton->value(checked(IDC_OPT_ALT));
  d->superButton->value(checked(IDC_OPT_SUPER));
  handleModifier(nullptr, d);

  if (d->shortcutsText->label() != nullptr)
    text = d->shortcutsText->label();

  // Edit controls want CR LF
  for (char c : text) {
    if (c == '\n')
      out += '\r';
    out += c;
  }

  setText(IDC_OPT_SHORTCUTS_TEXT, out.c_str());
}

void OptionsDialog::Native::command(int id)
{
  switch (id) {
  case IDC_OPT_AUTOSELECT:
  case IDC_OPT_COMPRESS:
  case IDC_OPT_ENC_X509:
  case IDC_OPT_ALWAYSCURSOR:
  case IDC_OPT_WINDOWED:
  case IDC_OPT_FS_CURRENT:
  case IDC_OPT_FS_ALL:
  case IDC_OPT_FS_SELECTED:
    updateStates();
    break;
  case IDC_OPT_ENC_RSAAES:
    // RSA-AES always authenticates with a password
    if (checked(IDC_OPT_ENC_RSAAES)) {
      check(IDC_OPT_AUTH_VNC, true);
      check(IDC_OPT_AUTH_PLAIN, true);
    }
    break;
  case IDC_OPT_CTRL:
  case IDC_OPT_SHIFT:
  case IDC_OPT_ALT:
  case IDC_OPT_SUPER:
    updateShortcutsText();
    break;
  }
}

INT_PTR CALLBACK OptionsDialog::Native::proc(HWND hwnd, UINT msg,
                                             WPARAM wParam, LPARAM lParam)
{
  Native* self;

  if (msg == WM_INITDIALOG) {
    PROPSHEETPAGEW* page = (PROPSHEETPAGEW*)lParam;

    self = (Native*)page->lParam;
    SetWindowLongPtrW(hwnd, DWLP_USER, (LONG_PTR)self);

    self->pages.push_back(hwnd);
    self->initPage(hwnd, (int)(INT_PTR)page->pszTemplate);

    return TRUE;
  }

  self = (Native*)GetWindowLongPtrW(hwnd, DWLP_USER);
  if (self == nullptr)
    return FALSE;

  switch (msg) {
  case WM_DESTROY:
    // Annotations outlive the controls otherwise
    win32_clear_accessible_name(GetDlgItem(hwnd, IDC_OPT_SHORTCUTS_TEXT));
    win32_clear_accessible_name(GetDlgItem(hwnd, IDC_OPT_MONITORS));
    break;
  case WM_COMMAND:
    if (HIWORD(wParam) == BN_CLICKED)
      self->command(LOWORD(wParam));
    break;
  case WM_NOTIFY:
    // Sent to every page, but everything is stored at once
    if ((((NMHDR*)lParam)->code == PSN_APPLY) && !self->stored) {
      self->stored = true;
      self->store();
      self->dialog->storeOptions();
    }
    break;
  }

  return FALSE;
}

void OptionsDialog::runNative()
{
  static bool running = false;

  struct PageInfo {
    int resource;
    const char* title;
  };

  static const PageInfo pageInfo[] = {
    { IDD_OPT_COMPRESSION, N_("Compression") },
#if defined(HAVE_GNUTLS) || defined(HAVE_NETTLE)
    { IDD_OPT_SECURITY, N_("Security") },
#endif
    { IDD_OPT_INPUT, N_("Input") },
    { IDD_OPT_SHORTCUTS, N_("Keyboard shortcuts") },
    { IDD_OPT_DISPLAY, N_("Display") },
    { IDD_OPT_MISC, N_("Miscellaneous") },
  };
  const size_t pageCount = sizeof(pageInfo) / sizeof(pageInfo[0]);

  Native native;
  std::vector<std::wstring> titles;
  std::vector<PROPSHEETPAGEW> pages;
  std::vector<HPROPSHEETPAGE> handles;
  std::wstring caption;
  PROPSHEETHEADERW header;
  HWND sheet;

  // Already open (e.g. from both the connection dialog and a session)
  if (running)
    return;

  native.dialog = this;
  native.stored = false;

  loadOptions();

  titles.resize(pageCount);
  pages.resize(pageCount);
  for (size_t i = 0; i < pageCount; i++) {
    titles[i] = utf8_to_wide(_(pageInfo[i].title));

    memset(&pages[i], 0, sizeof(pages[i]));
    // Only what the oldest version has, as comctl32 5 is what we get
    // without a manifest
    pages[i].dwSize = PROPSHEETPAGEW_V1_SIZE;
    // Create all pages up front, so that all values can be loaded and
    // stored no matter which pages the user looked at
    pages[i].dwFlags = PSP_USETITLE | PSP_PREMATURE;
    pages[i].hInstance = GetModuleHandleW(nullptr);
    pages[i].pszTemplate = MAKEINTRESOURCEW(pageInfo[i].resource);
    pages[i].pfnDlgProc = Native::proc;
    pages[i].pszTitle = titles[i].c_str();
    pages[i].lParam = (LPARAM)&native;

    // One by one, as an array of them is walked by dwSize
    handles.push_back(CreatePropertySheetPageW(&pages[i]));
    if (handles.back() == nullptr) {
      handles.pop_back();
      for (HPROPSHEETPAGE handle : handles)
        DestroyPropertySheetPage(handle);
      return;
    }
  }

  caption = utf8_to_wide(_("TigerVNC options"));

  memset(&header, 0, sizeof(header));
  header.dwSize = PROPSHEETHEADERW_V1_SIZE;
  header.dwFlags = PSH_NOAPPLYNOW | PSH_USEICONID;
  header.hInstance = GetModuleHandleW(nullptr);
  header.pszIcon = MAKEINTRESOURCEW(IDI_ICON);
  header.pszCaption = caption.c_str();
  header.nPages = handles.size();
  header.nStartPage = 0;
  header.phpage = handles.data();

  sheet = win32_dialog_create_sheet(&header);
  if (sheet == nullptr) {
    for (HPROPSHEETPAGE handle : handles)
      DestroyPropertySheetPage(handle);
    return;
  }

  running = true;

  native.load();

  win32_dialog_run_sheet(sheet);

  running = false;
}
