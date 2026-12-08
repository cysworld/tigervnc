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

#ifdef WIN32
#include "win32_dialog.h"
#endif

#include <string>

#include <FL/fl_ask.H>

#include "fltk/util.h"
#include "msgbox.h"

#ifdef WIN32
static int show_native(const char* title, const char* text, UINT type)
{
  std::wstring wtitle, wtext;
  HWND owner;

  wtitle = utf8_to_wide(title ? title : "TigerVNC");
  wtext = utf8_to_wide(text ? text : "");

  // Modal to whatever window of ours is currently active
  owner = GetActiveWindow();

  type |= MB_SETFOREGROUND;
  if (owner == nullptr)
    type |= MB_TASKMODAL;

  return MessageBoxW(owner, wtext.c_str(), wtitle.c_str(), type);
}
#endif

void msgbox_info(const char* title, const char* text)
{
#ifdef WIN32
  show_native(title, text, MB_OK | MB_ICONINFORMATION);
#else
  if (title)
    fl_message_title(title);
  fl_message("%s", fltk_escape(text ? text : "").c_str());
#endif
}

void msgbox_error(const char* title, const char* text)
{
#ifdef WIN32
  show_native(title, text, MB_OK | MB_ICONERROR);
#else
  if (title)
    fl_message_title(title);
  fl_alert("%s", fltk_escape(text ? text : "").c_str());
#endif
}

bool msgbox_ask(const char* title, const char* text,
                const char* yesLabel, const char* noLabel,
                bool defaultYes)
{
#ifdef WIN32
  UINT type;

  (void)yesLabel;
  (void)noLabel;

  type = MB_YESNO | MB_ICONWARNING;
  type |= defaultYes ? MB_DEFBUTTON1 : MB_DEFBUTTON2;

  return show_native(title, text, type) == IDYES;
#else
  std::string escaped;

  escaped = fltk_escape(text ? text : "");

  if (title)
    fl_message_title(title);

  // The second button is the default one in fl_choice()
  if (defaultYes)
    return fl_choice("%s", nullptr, yesLabel, noLabel,
                     escaped.c_str()) == 1;
  else
    return fl_choice("%s", nullptr, noLabel, yesLabel,
                     escaped.c_str()) == 2;
#endif
}
