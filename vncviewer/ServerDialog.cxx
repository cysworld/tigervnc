/* Copyright 2011 Pierre Ossman <ossman@cendio.se> for Cendio AB
 * Copyright 2012 Samuel Mannehed <samuel@cendio.se> for Cendio AB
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

#include <errno.h>
#include <algorithm>
#include <libgen.h>

// FIXME: Workaround for FLTK including windows.h
#ifdef WIN32
#include "win32_dialog.h"
#endif

#include <FL/Fl.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Input_Choice.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Return_Button.H>
#include <FL/fl_draw.H>
#include <FL/fl_ask.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Native_File_Chooser.H>

#include <core/Exception.h>
#include <core/LogWriter.h>
#include <core/i18n.h>
#include <core/string.h>
#include <core/xdgdirs.h>

#include <network/TcpSocket.h>

#include "fltk/layout.h"
#include "fltk/util.h"
#include "fltk/Fl_Suggestion_Input.h"
#include "ServerDialog.h"
#include "OptionsDialog.h"
#include "msgbox.h"
#include "vncviewer.h"
#include "parameters.h"
#ifdef WIN32
#include "resource.h"
#endif

static core::LogWriter vlog("ServerDialog");

const char* SERVER_HISTORY="tigervnc.history";

#ifdef WIN32
struct ServerDialog::Native {
  ServerDialog* dialog;
  std::string servername;

  static std::string run(ServerDialog* dialog, const char* servername);
  static INT_PTR CALLBACK proc(HWND hwnd, UINT msg,
                               WPARAM wParam, LPARAM lParam);

  void init(HWND hwnd);
  void fillHistory(HWND hwnd);
  void removeHistory(HWND hwnd);
};
#endif

ServerDialog::ServerDialog()
  : Fl_Window(450, 0, "TigerVNC")
{
  int x, y, x2;
  Fl_Button *button;
  Fl_Box *divider;

  x = OUTER_MARGIN;
  y = OUTER_MARGIN;

  serverName = new Fl_Suggestion_Input(
    LBLLEFT(x, y, w() - OUTER_MARGIN*2, INPUT_HEIGHT, _("VNC server:")), {}
  );
  serverName->call_on_remove(onServerHistoryRemove, this);
  serverName->call_to_normalize(serverHistoryNormalize);

  y += INPUT_HEIGHT + INNER_MARGIN;

  x2 = x;

  button = new Fl_Button(x2, y, BUTTON_WIDTH, BUTTON_HEIGHT, _("Options..."));
  button->callback(this->handleOptions, this);
  x2 += BUTTON_WIDTH + INNER_MARGIN;

  button = new Fl_Button(x2, y, BUTTON_WIDTH, BUTTON_HEIGHT, _("Load..."));
  button->callback(this->handleLoad, this);
  x2 += BUTTON_WIDTH + INNER_MARGIN;

  button = new Fl_Button(x2, y, BUTTON_WIDTH, BUTTON_HEIGHT, _("Save as..."));
  button->callback(this->handleSaveAs, this);
  x2 += BUTTON_WIDTH + INNER_MARGIN;

  y += BUTTON_HEIGHT + INNER_MARGIN;

  divider = new Fl_Box(0, y, w(), 2);
  divider->box(FL_THIN_DOWN_FRAME);

  y += divider->h() + INNER_MARGIN;

  // Symmetric margin around bottom button bar
  y += OUTER_MARGIN - INNER_MARGIN;

  button = new Fl_Button(x, y, BUTTON_WIDTH, BUTTON_HEIGHT, _("About..."));
  button->callback(this->handleAbout, this);

  x2 = w() - OUTER_MARGIN - BUTTON_WIDTH*2 - INNER_MARGIN*1;

  button = new Fl_Button(x2, y, BUTTON_WIDTH, BUTTON_HEIGHT, _("Cancel"));
  button->callback(this->handleCancel, this);
  x2 += BUTTON_WIDTH + INNER_MARGIN;

  button = new Fl_Return_Button(x2, y, BUTTON_WIDTH, BUTTON_HEIGHT, _("Connect"));
  button->callback(this->handleConnect, this);
  x2 += BUTTON_WIDTH + INNER_MARGIN;

  y += BUTTON_HEIGHT + INNER_MARGIN;

  /* Needed for resize to work sanely */
  resizable(nullptr);
  h(y-INNER_MARGIN+OUTER_MARGIN);

  callback(this->handleCancel, this);
}


ServerDialog::~ServerDialog()
{
}


std::string ServerDialog::run(const char* servername)
{
  ServerDialog dialog;

#ifdef WIN32
  return Native::run(&dialog, servername);
#else
  dialog.serverName->value(servername);

  dialog.show();

  try {
    dialog.loadServerHistory();
    dialog.serverName->set_suggestions(dialog.serverHistory);
  } catch (std::exception& e) {
    vlog.error(_("Unable to load the server history: %s"), e.what());
  }

  while (dialog.shown()) Fl::wait();

  if (dialog.serverName->value() == nullptr) {
    return "";
  }

  return dialog.serverName->value();
#endif
}

void ServerDialog::handleOptions(Fl_Widget* /*widget*/, void* /*data*/)
{
  OptionsDialog::showDialog();
}


void ServerDialog::handleLoad(Fl_Widget* /*widget*/, void* data)
{
  ServerDialog *dialog = (ServerDialog*)data;
  std::string servername;

  if (dialog->loadConfig(&servername))
    dialog->serverName->value(servername.c_str());
}


void ServerDialog::handleSaveAs(Fl_Widget* /*widget*/, void* data)
{
  ServerDialog *dialog = (ServerDialog*)data;

  dialog->saveConfig(dialog->serverName->value());
}


static std::string config_filter()
{
  // Native file choosers want "description<TAB>pattern"
  return std::string(_("TigerVNC configuration (*.tigervnc)")) +
         "\t*.tigervnc";
}


bool ServerDialog::loadConfig(std::string* servername)
{
  Fl_Native_File_Chooser chooser(Fl_Native_File_Chooser::BROWSE_FILE);
  std::string filter, filename;

  if (usedDir.empty())
    usedDir = core::getuserhomedir();

  filter = config_filter();

  chooser.title(_("Select a TigerVNC configuration file"));
  chooser.filter(filter.c_str());
  chooser.directory(usedDir.c_str());

  // Did the user hit cancel?
  if (chooser.show() != 0)
    return false;

  filename = chooser.filename();
  updateUsedDir(filename.c_str());

  try {
    *servername = loadViewerParameters(filename.c_str());
  } catch (std::exception& e) {
    vlog.error("%s", e.what());
    msgbox_error(nullptr,
                 core::format(_("Unable to load the specified "
                                "configuration file:\n\n%s"),
                              e.what()).c_str());
    return false;
  }

  return true;
}


void ServerDialog::saveConfig(const char* servername)
{
  Fl_Native_File_Chooser chooser(Fl_Native_File_Chooser::BROWSE_SAVE_FILE);
  std::string filter, filename;

  if (usedDir.empty())
    usedDir = core::getuserhomedir();

  filter = config_filter();

  chooser.title(_("Save the TigerVNC configuration to file"));
  chooser.filter(filter.c_str());
  chooser.directory(usedDir.c_str());
  // The chooser asks before overwriting an existing file
  chooser.options(Fl_Native_File_Chooser::SAVEAS_CONFIRM |
                  Fl_Native_File_Chooser::NEW_FOLDER);

  // Did the user hit cancel?
  if (chooser.show() != 0)
    return;

  filename = chooser.filename();
  updateUsedDir(filename.c_str());

  try {
    saveViewerParameters(filename.c_str(), servername);
  } catch (std::exception& e) {
    vlog.error("%s", e.what());
    msgbox_error(nullptr,
                 core::format(_("Unable to save the specified "
                                "configuration file:\n\n%s"),
                              e.what()).c_str());
  }
}


void ServerDialog::handleAbout(Fl_Widget* /*widget*/, void* /*data*/)
{
  about_vncviewer();
}


void ServerDialog::handleCancel(Fl_Widget* /*widget*/, void* data)
{
  ServerDialog *dialog = (ServerDialog*)data;

  dialog->serverName->value("");
  dialog->hide();
}


void ServerDialog::handleConnect(Fl_Widget* /*widget*/, void *data)
{
  ServerDialog *dialog = (ServerDialog*)data;
  std::string servername = dialog->serverName->value();

  dialog->hide();

  dialog->commitServer(servername);
}


void ServerDialog::commitServer(const std::string& servername)
{
  try {
    saveViewerParameters(nullptr, servername.c_str());
  } catch (std::exception& e) {
    vlog.error(_("Unable to save the default configuration: %s"),
               e.what());
  }

  // avoid duplicates in the history
  serverHistory.remove(servername);
  serverHistory.insert(serverHistory.begin(), servername);

  try {
    saveServerHistory();
  } catch (std::exception& e) {
    vlog.error(_("Unable to save the server history: %s"), e.what());
  }
}


static bool same_server(const std::string& a, const std::string& b)
{
  std::string hostA, hostB;
  int portA, portB;

#ifndef WIN32
  if ((a.find("/") != std::string::npos) ||
      (b.find("/") != std::string::npos))
    return a == b;
#endif

  try {
    network::getHostAndPort(a.c_str(), &hostA, &portA);
    network::getHostAndPort(b.c_str(), &hostB, &portB);
  } catch (std::exception& e) {
    return false;
  }

  if (hostA != hostB)
    return false;

  if (portA != portB)
    return false;

  return true;
}


void ServerDialog::loadServerHistory()
{
  std::list<std::string> rawHistory;

  serverHistory.clear();

#ifdef _WIN32
  rawHistory = loadHistoryFromRegKey();
#else

  const char* stateDir = core::getvncstatedir();
  if (stateDir == nullptr)
    throw std::runtime_error(_("Could not determine VNC state directory path"));

  char filepath[PATH_MAX];
  snprintf(filepath, sizeof(filepath), "%s/%s", stateDir, SERVER_HISTORY);

  /* Read server history from file */
  FILE* f = fopen(filepath, "r");
  if (!f) {
    if (errno == ENOENT) {
      // no history file
      return;
    }
    throw core::posix_error(
      core::format(_("Failed to open \"%s\""), filepath), errno);
  }

  int lineNr = 0;
  while (!feof(f)) {
    char line[256];

    // Read the next line
    lineNr++;
    if (!fgets(line, sizeof(line), f)) {
      if (feof(f))
        break;

      fclose(f);
      throw core::posix_error(
        core::format(_("Failed to read line %d in file \"%s\""),
                     lineNr, filepath),
        errno);
    }

    int len = strlen(line);

    if (len == (sizeof(line) - 1)) {
      fclose(f);
      std::string msg = core::format(_("Failed to read line %d in "
                                       "file \"%s\""),
                                     lineNr, filepath);
      throw std::runtime_error(
        core::format("%s: %s", msg.c_str(), _("Line too long")));
    }

    if ((len > 0) && (line[len-1] == '\n')) {
      line[len-1] = '\0';
      len--;
    }
    if ((len > 0) && (line[len-1] == '\r')) {
      line[len-1] = '\0';
      len--;
    }

    if (len == 0)
      continue;

    rawHistory.push_back(line);
  }

  fclose(f);
#endif

  // Filter out duplicates, even if they have different formats
  for (const std::string& entry : rawHistory) {
    if (std::find_if(serverHistory.begin(), serverHistory.end(),
                     [&entry](const std::string& s) {
                       return same_server(s, entry);
                     }) != serverHistory.end())
      continue;
    serverHistory.push_back(entry);
  }
}

void ServerDialog::saveServerHistory()
{
#ifdef _WIN32
  saveHistoryToRegKey(serverHistory);
  return;
#endif

  const char* stateDir = core::getvncstatedir();
  if (stateDir == nullptr)
    throw std::runtime_error(_("Could not determine VNC state directory path"));

  char filepath[PATH_MAX];
  snprintf(filepath, sizeof(filepath), "%s/%s", stateDir, SERVER_HISTORY);

  /* Write server history to file */
  FILE* f = fopen(filepath, "w+");
  if (!f) {
    std::string msg = core::format(_("Failed to open \"%s\""), filepath);
    throw core::posix_error(msg.c_str(), errno);
  }

  // Save the last X elements to the config file.
  size_t count = 0;
  for (const std::string& entry : serverHistory) {
    if (++count > SERVER_HISTORY_SIZE)
      break;
    fprintf(f, "%s\n", entry.c_str());
  }

  fclose(f);
}

void ServerDialog::updateUsedDir(const char* filename)
{
  char * name = strdup(filename);
  usedDir = dirname(name);
  free(name);
}

void ServerDialog::onServerHistoryRemove(Fl_Widget*, std::string s, void* data)
{
  ServerDialog *dialog = (ServerDialog*)data;
  dialog->serverHistory.remove(s);
  dialog->saveServerHistory();
}

std::string ServerDialog::serverHistoryNormalize(const std::string s)
{
  // Convert to lowercase for case-insensitity
  std::string result = s;
  transform(result.begin(), result.end(), result.begin(), ::tolower);
  return result;
}

#ifdef WIN32

std::string ServerDialog::Native::run(ServerDialog* dialog,
                                      const char* servername)
{
  Native self;
  INT_PTR result;

  self.dialog = dialog;
  self.servername = servername ? servername : "";

  try {
    dialog->loadServerHistory();
  } catch (std::exception& e) {
    vlog.error(_("Unable to load the server history: %s"), e.what());
  }

  result = win32_dialog_run(IDD_SERVER, proc, (LPARAM)&self);
  if (result != IDOK)
    return "";

  dialog->commitServer(self.servername);

  return self.servername;
}

INT_PTR CALLBACK ServerDialog::Native::proc(HWND hwnd, UINT msg,
                                            WPARAM wParam, LPARAM lParam)
{
  Native* self;

  self = (Native*)GetWindowLongPtrW(hwnd, DWLP_USER);

  switch (msg) {
  case WM_INITDIALOG:
    self = (Native*)lParam;
    SetWindowLongPtrW(hwnd, DWLP_USER, (LONG_PTR)self);
    self->init(hwnd);
    SetFocus(GetDlgItem(hwnd, IDC_SERVER_NAME));
    // We set the focus ourselves
    return FALSE;

  case WM_COMMAND:
    switch (LOWORD(wParam)) {
    case IDC_SERVER_OPTIONS:
      OptionsDialog::showDialog();
      return TRUE;

    case IDC_SERVER_LOAD: {
      std::string servername;
      bool loaded;

      // The file chooser isn't always modal to us
      EnableWindow(hwnd, FALSE);
      loaded = self->dialog->loadConfig(&servername);
      EnableWindow(hwnd, TRUE);
      SetForegroundWindow(hwnd);

      if (loaded)
        win32_dialog_set_text(hwnd, IDC_SERVER_NAME, servername.c_str());
      return TRUE;
    }

    case IDC_SERVER_SAVE: {
      std::string servername;

      servername = win32_dialog_get_text(hwnd, IDC_SERVER_NAME);

      EnableWindow(hwnd, FALSE);
      self->dialog->saveConfig(servername.c_str());
      EnableWindow(hwnd, TRUE);
      SetForegroundWindow(hwnd);
      return TRUE;
    }

    case IDC_SERVER_REMOVE:
      self->removeHistory(hwnd);
      return TRUE;

    case IDC_SERVER_ABOUT:
      about_vncviewer();
      return TRUE;

    case IDOK:
      self->servername = win32_dialog_get_text(hwnd, IDC_SERVER_NAME);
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

void ServerDialog::Native::init(HWND hwnd)
{
  HICON icon;
  std::wstring used;

  // Alt+letter shortcuts, also for translations without Latin letters
  win32_dialog_set_label(hwnd, IDC_SERVER_LABEL, "VNC server:", &used);
  win32_dialog_set_label(hwnd, IDC_SERVER_OPTIONS, "Options...", &used);
  win32_dialog_set_label(hwnd, IDC_SERVER_LOAD, "Load...", &used);
  win32_dialog_set_label(hwnd, IDC_SERVER_SAVE, "Save as...", &used);
  win32_dialog_set_label(hwnd, IDC_SERVER_REMOVE, "Remove from history",
                         &used);
  win32_dialog_set_label(hwnd, IDC_SERVER_ABOUT, "About...", &used);
  win32_dialog_set_text(hwnd, IDCANCEL, _("Cancel"));
  win32_dialog_set_text(hwnd, IDOK, _("Connect"));

  icon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDI_ICON));
  if (icon != nullptr) {
    SendMessageW(hwnd, WM_SETICON, ICON_BIG, (LPARAM)icon);
    SendMessageW(hwnd, WM_SETICON, ICON_SMALL, (LPARAM)icon);
  }

  fillHistory(hwnd);

  win32_dialog_set_text(hwnd, IDC_SERVER_NAME, servername.c_str());
  SendDlgItemMessageW(hwnd, IDC_SERVER_NAME, CB_SETEDITSEL, 0,
                      MAKELPARAM(0, -1));
}

void ServerDialog::Native::fillHistory(HWND hwnd)
{
  HWND combo;
  std::string current;

  combo = GetDlgItem(hwnd, IDC_SERVER_NAME);

  // Clearing the list also clears the text field
  current = win32_dialog_get_text(hwnd, IDC_SERVER_NAME);

  SendMessageW(combo, CB_RESETCONTENT, 0, 0);
  for (const std::string& entry : dialog->serverHistory) {
    std::wstring wentry = utf8_to_wide(entry.c_str());
    SendMessageW(combo, CB_ADDSTRING, 0, (LPARAM)wentry.c_str());
  }

  win32_dialog_set_text(hwnd, IDC_SERVER_NAME, current.c_str());
}

void ServerDialog::Native::removeHistory(HWND hwnd)
{
  std::string servername;
  std::list<std::string>::iterator iter;

  servername = win32_dialog_get_text(hwnd, IDC_SERVER_NAME);

  iter = std::find_if(dialog->serverHistory.begin(),
                      dialog->serverHistory.end(),
                      [&servername](const std::string& s) {
                        return (s == servername) ||
                               same_server(s, servername);
                      });
  if (iter == dialog->serverHistory.end()) {
    MessageBeep(MB_ICONWARNING);
    return;
  }

  dialog->serverHistory.erase(iter);

  try {
    dialog->saveServerHistory();
  } catch (std::exception& e) {
    vlog.error(_("Unable to save the server history: %s"), e.what());
  }

  win32_dialog_set_text(hwnd, IDC_SERVER_NAME, "");
  fillHistory(hwnd);

  SetFocus(GetDlgItem(hwnd, IDC_SERVER_NAME));
}

#endif
