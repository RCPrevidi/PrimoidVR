// SPDX-License-Identifier: GPL-3.0-or-later
//
// LauncherMusic's implementation and miniaudio itself (launcher_music.h). Included once, at the very END of
// launcher_window.cpp: miniaudio brings in <windows.h>, whose macros must not reach the Qt code above. The launcher's
// CMake source list stays as it was (a change there re-runs the configure step, which rebuilds the whole game).

#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"
#elif defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#include "miniaudio.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(_MSC_VER)
#pragma warning(pop)
#endif

#include <tlhelp32.h>
#include <wchar.h>

#include <vector>

namespace PrimedGunLauncher {

bool GameProcessRunning(unsigned long ignorePid) {
  HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  if (snapshot == INVALID_HANDLE_VALUE) {
    return false;
  }
  PROCESSENTRY32W entry{};
  entry.dwSize = sizeof(entry);
  bool found = false;
  for (BOOL ok = Process32FirstW(snapshot, &entry); ok && !found; ok = Process32NextW(snapshot, &entry)) {
    found = entry.th32ProcessID != ignorePid && (_wcsicmp(entry.szExeFile, L"metroid_prime_port.exe") == 0 || _wcsicmp(entry.szExeFile, L"primoid_vr.exe") == 0);
  }
  CloseHandle(snapshot);
  return found;
}

namespace {
// The music's level: under the system volume, so the launcher never blares.
constexpr float kMusicVolume = 0.5f;
}

struct LauncherMusic::Impl {
  ma_context context{};
  bool contextOk = false;
  ma_engine engine{};
  bool engineOk = false;
  ma_sound sound{};
  bool soundOk = false;
  QString file;
  QString device;  // the one in use, by name
  bool muted = false;
  bool paused = false;

  struct Device {
    QString name;
    ma_device_id id;
  };
  std::vector<Device> Devices() {
    std::vector<Device> list;
    if (!contextOk) return list;
    ma_device_info* playback = nullptr;
    ma_uint32 playbackCount = 0;
    if (ma_context_get_devices(&context, &playback, &playbackCount, nullptr, nullptr) != MA_SUCCESS) return list;
    for (ma_uint32 i = 0; i < playbackCount; ++i) {
      list.push_back({QString::fromUtf8(playback[i].name), playback[i].id});
    }
    return list;
  }

  void Close() {
    if (soundOk) {
      ma_sound_uninit(&sound);
      soundOk = false;
    }
    if (engineOk) {
      ma_engine_uninit(&engine);
      engineOk = false;
    }
    device.clear();
  }

  // Started while neither muted nor paused; stopped (the device let go of its stream) otherwise. Muted or paused
  // also sets the volume to 0, so nothing can be heard even if the device runs anyway (one unexplained muted run
  // played during the 2026-11-28 tests).
  void Apply() {
    if (!engineOk) return;
    if (muted || paused) {
      ma_engine_set_volume(&engine, 0.0f);
      ma_engine_stop(&engine);
    } else {
      ma_engine_set_volume(&engine, kMusicVolume);
      ma_engine_start(&engine);
    }
  }
};

LauncherMusic::LauncherMusic() : m(std::make_unique<Impl>()) {
  m->contextOk = ma_context_init(nullptr, 0, nullptr, &m->context) == MA_SUCCESS;
}

LauncherMusic::~LauncherMusic() {
  m->Close();
  if (m->contextOk) ma_context_uninit(&m->context);
}

QStringList LauncherMusic::DeviceNames() {
  QStringList names;
  for (const Impl::Device& d : m->Devices()) names.append(d.name);
  return names;
}

bool LauncherMusic::Play(const QString& file, const QString& deviceName, QString* error) {
  if (!m->contextOk) {
    if (error) *error = QStringLiteral("no audio system");
    return false;
  }
  // The same track on another device carries on from where it was.
  ma_uint64 at = 0;
  if (m->soundOk && file == m->file) ma_sound_get_cursor_in_pcm_frames(&m->sound, &at);
  m->Close();

  ma_engine_config config = ma_engine_config_init();
  config.pContext = &m->context;
  ma_device_id chosen{};
  QString used;
  for (const Impl::Device& d : m->Devices()) {
    if (!deviceName.isEmpty() && d.name == deviceName) {
      chosen = d.id;
      config.pPlaybackDeviceID = &chosen;
      used = d.name;
      break;
    }
  }
  config.noAutoStart = MA_TRUE;
  if (ma_engine_init(&config, &m->engine) != MA_SUCCESS) {
    if (error) *error = QStringLiteral("the sound device could not be opened");
    return false;
  }
  m->engineOk = true;
  ma_engine_set_volume(&m->engine, kMusicVolume);
  const std::wstring path = file.toStdWString();
  if (ma_sound_init_from_file_w(&m->engine, path.c_str(), MA_SOUND_FLAG_STREAM, nullptr, nullptr, &m->sound) !=
      MA_SUCCESS) {
    m->Close();
    if (error) *error = QStringLiteral("the music file could not be read");
    return false;
  }
  m->soundOk = true;
  ma_sound_set_looping(&m->sound, MA_TRUE);
  if (at > 0) ma_sound_seek_to_pcm_frame(&m->sound, at);
  ma_sound_start(&m->sound);
  m->file = file;
  m->device = used.isEmpty() ? QStringLiteral("System default") : used;
  m->Apply();
  return true;
}

void LauncherMusic::SetMuted(bool muted) {
  m->muted = muted;
  m->Apply();
}

void LauncherMusic::SetPaused(bool paused) {
  m->paused = paused;
  m->Apply();
}

QString LauncherMusic::DeviceInUse() const { return m->engineOk ? m->device : QString(); }

} // namespace PrimedGunLauncher
