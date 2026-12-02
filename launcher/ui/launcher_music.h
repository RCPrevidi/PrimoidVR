// SPDX-License-Identifier: GPL-3.0-or-later
//
// Primoid VR: the launcher's background music (Nishirasu 2026-11-28: his own track, "The Swordman Cage").
// The first audio file in <launcher folder>/music/ plays on a loop, on the chosen output device, through miniaudio
// (ui/miniaudio.h, v0.11.26, public domain / MIT-0; compiled at the end of launcher_window.cpp, so the launcher's
// CMake list did not change). It stops while the game runs.

#pragma once

#include <QString>
#include <QStringList>

#include <memory>

namespace PrimedGunLauncher {

class LauncherMusic {
public:
  LauncherMusic();
  ~LauncherMusic();
  LauncherMusic(const LauncherMusic&) = delete;
  LauncherMusic& operator=(const LauncherMusic&) = delete;

  // The playback devices as Windows names them (re-read on each call).
  QStringList DeviceNames();
  // Plays `file` on a loop on the named device (empty or not found = the system default). Called again with only
  // another device, it carries on from the same moment. False with the reason in `error`.
  bool Play(const QString& file, const QString& deviceName, QString* error);
  void SetMuted(bool muted);
  // The game runs: the music stops (and the device is let go) until it is unpaused.
  void SetPaused(bool paused);
  // The device it is playing on, empty when nothing plays.
  QString DeviceInUse() const;

private:
  struct Impl;
  std::unique_ptr<Impl> m;
};

// Whether a metroid_prime_port.exe runs anywhere on this PC (Nishirasu 2026-11-28: the music stops for the game however
// it was started, not only through Play), other than the process `ignorePid` (the launcher's own import run; 0 = none).
bool GameProcessRunning(unsigned long ignorePid = 0);

} // namespace PrimedGunLauncher
