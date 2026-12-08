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

#ifndef __VNCVIEWER_WIN32_DIALOG_H__
#define __VNCVIEWER_WIN32_DIALOG_H__

// Must come before anything that pulls in windows.h
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <windows.h>
#include <commctrl.h>

#include <string>

std::wstring utf8_to_wide(const char* str);
std::string wide_to_utf8(const wchar_t* str);

void win32_dialog_set_text(HWND dlg, int id, const char* text);
std::string win32_dialog_get_text(HWND dlg, int id);

// Sets a translated label with an access key (Alt+letter). The key is
// a letter of the translation that isn't in used yet; if it has none
// (e.g. Chinese), a letter of msgid is added in parentheses, as is
// usual on Windows for such languages. The key is added to used.
std::wstring win32_dialog_access_label(const char* msgid,
                                       std::wstring* used);
void win32_dialog_set_label(HWND dlg, int id, const char* msgid,
                            std::wstring* used);

// Gives a control a name for screen readers when it has no label of
// its own in front of it. Clear it before the control is destroyed.
void win32_set_accessible_name(HWND ctrl, const char* name);
void win32_clear_accessible_name(HWND ctrl);

// Runs a native dialog from a resource template while FLTK keeps
// processing its events. The dialog is modal to the currently active
// window. Native dialogs are visible to screen readers, unlike FLTK
// widgets. The dialog procedure finishes the dialog by calling
// win32_dialog_end() (not EndDialog()). Returns that result, or -1 if
// the dialog could not be created.
INT_PTR win32_dialog_run(int resource, DLGPROC proc, LPARAM param);
void win32_dialog_end(HWND dlg, INT_PTR result);

// The same for a property sheet: create it (modeless, owned by the
// active window), fill in its pages, then run it until the user
// presses OK or Cancel. The pages see PSN_APPLY as usual.
HWND win32_dialog_create_sheet(PROPSHEETHEADERW* psh);
void win32_dialog_run_sheet(HWND sheet);

// Hides the controls whose top edge lies in the given band (in dialog
// units), and moves everything below it up to close the gap.
void win32_dialog_collapse(HWND dlg, int top, int height);

#endif
