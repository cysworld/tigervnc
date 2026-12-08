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

#include <string>

std::wstring utf8_to_wide(const char* str);
std::string wide_to_utf8(const wchar_t* str);

void win32_dialog_set_text(HWND dlg, int id, const char* text);
std::string win32_dialog_get_text(HWND dlg, int id);

// Runs a native dialog from a resource template while FLTK keeps
// processing its events. The dialog is modal to the currently active
// window. Native dialogs are visible to screen readers, unlike FLTK
// widgets. The dialog procedure finishes the dialog by calling
// win32_dialog_end() (not EndDialog()). Returns that result, or -1 if
// the dialog could not be created.
INT_PTR win32_dialog_run(int resource, DLGPROC proc, LPARAM param);
void win32_dialog_end(HWND dlg, INT_PTR result);

// Hides the controls whose top edge lies in the given band (in dialog
// units), and moves everything below it up to close the gap.
void win32_dialog_collapse(HWND dlg, int top, int height);

#endif
