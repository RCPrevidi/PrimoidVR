// SPDX-License-Identifier: GPL-3.0-or-later
//
// PrimedGun's launcher window (DolphinQt/MainWindow.cpp ConnectStack) for the
// native port: the tabs, the footer, and the game as a child process. The
// settings are edited in memory and written to port_settings.ini by Save
// Settings or Play. While the game runs, every edit is written as it is made
// and the game applies it in play (platform/debug_ui.cpp PollSettingsFile);
// what the game saves (F1, the headset's menu) shows here in turn.

#pragma once

#include "settings_model.h"
#include "tab_context.h"

#include <QMainWindow>
#include <QProcess>
#include <QSettings>

#include <memory>
#include <string>
#include <string_view>

class QComboBox;
class QFileSystemWatcher;
class QLabel;
class QPushButton;
class QToolButton;
class QTabWidget;
class QTimer;
class QVBoxLayout;

namespace PrimedGunLauncher {

class LauncherMusic;

class LauncherWindow final : public QMainWindow {
public:
  LauncherWindow();
  ~LauncherWindow() override;  // in the .cpp: LauncherMusic is only declared here

protected:
  void closeEvent(QCloseEvent* event) override;

private:
  friend struct LauncherSettingsSyncTest;
  void BuildSetupTab(QTabWidget* tabs);
  void BuildFooter(QVBoxLayout* layout);

  void LoadSettings();
  bool SaveSettings();
  void SaveKeyNow(std::string_view key);
  void WatchSettingsFile();
  void OnSettingsFileChanged();
  void RefreshFromFile();
  void OnEdited();
  void UpdateFooter();

  QString SelectedDisc() const;
  void SetSelectedDisc(const QString& path);
  void UpdateSelectedGame();
  void SelectGame();
  void ShowGameOptions();
  void ShowSetupNotes();
  void TransferOldSave();

  // Primoid VR: the Switch files our mods are imported from (Prime Remastered, Metroid Dread, the
  // console's keys), kept in primedgun_launcher.ini, and their imports run through the game's own command line.
  enum class SwitchFile { Remastered, Dread, Keys };
  QString StoredFile(SwitchFile which) const;
  void PickSwitchFile(SwitchFile which);
  QString ModsFolder() const;
  QString DefaultKeysFile() const;
  QString KeysFile() const;  // the chosen key file, else the default one when it exists, else empty
  void UpdateGameFiles();
  void StartImport(SwitchFile which);
  void OnImportFinished(int exitCode, QProcess::ExitStatus status);

  // Primoid VR: the music bar above the tabs (launcher_music.h): the track, mute, the sound device.
  void BuildMusicBar(QVBoxLayout* layout);
  void StartMusic();
  void UpdateMuteButton();
  // The music stops while the game runs: the Play button's process, or any metroid_prime_port.exe on the PC (checked
  // every second by m_gameWatch; the launcher's own import run does not count).
  bool GameRunningNow() const;
  void UpdateMusicPause();

  void Play(bool optionsOnly = false);
  void OpenPortOptions();
  void Stop();
  void OnGameFinished(int exitCode, QProcess::ExitStatus status);
  void SetRunning(bool running);

  LauncherPaths m_paths;
  SettingsModel m_model;
  TabContext m_ctx;
  QSettings m_ini;

  QTabWidget* m_tabs = nullptr;
  QLabel* m_selectedGame = nullptr;
  QLabel* m_discWarning = nullptr;
  QLabel* m_runStatus = nullptr;
  QPushButton* m_selectButton = nullptr;
  QPushButton* m_playButton = nullptr;
  QPushButton* m_stopButton = nullptr;
  QPushButton* m_optionsButton = nullptr;
  QPushButton* m_transferButton = nullptr;
  QPushButton* m_resetAllButton = nullptr;
  QPushButton* m_saveButton = nullptr;
  QLabel* m_footerStatus = nullptr;

  QLabel* m_remasteredFile = nullptr;
  QLabel* m_remasteredState = nullptr;
  QLabel* m_dreadFile = nullptr;
  QLabel* m_dreadState = nullptr;
  QLabel* m_keysFile = nullptr;
  QLabel* m_importStatus = nullptr;
  QPushButton* m_remasteredPick = nullptr;
  QPushButton* m_remasteredImport = nullptr;
  QPushButton* m_dreadPick = nullptr;
  QPushButton* m_dreadImport = nullptr;
  QPushButton* m_keysPick = nullptr;
  QProcess* m_import = nullptr;
  QString m_importName;     // "Prime Remastered" / "Metroid Dread", for the messages
  QString m_importLogPath;  // <user>/primedgun_import.log

  std::unique_ptr<LauncherMusic> m_music;
  QString m_musicFile;      // <launcher folder>/music/<first audio file>, empty when there is none
  QLabel* m_musicTitle = nullptr;
  QToolButton* m_muteButton = nullptr;
  QComboBox* m_musicDevice = nullptr;
  QTimer* m_gameWatch = nullptr;
  bool m_musicPausedForGame = false;

  QProcess* m_game = nullptr;
  QTimer* m_forceStopTimer = nullptr;
  QTimer* m_liveSaveTimer = nullptr;
  bool m_stopRequested = false;
  bool m_forceStopOffered = false;
  bool m_closeAfterStop = false;

  QFileSystemWatcher* m_watcher = nullptr;
  std::string m_lastSettingsText; // most recently loaded or saved contents, for duplicate notifications
  bool m_changedOnDisk = false;
};

} // namespace PrimedGunLauncher
