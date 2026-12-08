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

#ifndef __VNCVIEWER_MSGBOX_H__
#define __VNCVIEWER_MSGBOX_H__

// Simple message dialogs. On Windows these are native dialogs so that
// screen readers can read them, elsewhere they are FLTK dialogs. A
// null title means the default title.

void msgbox_info(const char* title, const char* text);
void msgbox_error(const char* title, const char* text);

// Returns true if the user picked the "yes" choice. The labels are
// only used where the buttons can have custom labels (not on Windows,
// where the buttons are a standard Yes and No).
bool msgbox_ask(const char* title, const char* text,
                const char* yesLabel, const char* noLabel,
                bool defaultYes);

#endif
