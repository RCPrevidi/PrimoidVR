#include "debug_ui_internal.h"

#include "port_env.h"
#include "port_debug.h"
#include "port_graphics_backend.h"
#include "port_pointer.h"
#include "port_paths.h"
#include "port_config_reset.h"
#include "port_importers.h"
#include "port_discord.h"
#include "port_build_info.h"
#include "port_textures.h"
#include "port_log.h"
#include "port_log_file.h"
#include <SDL3/SDL_timer.h>

#include "MetroidPrime/Cameras/CCameraManager.hpp"

#include <aurora/aurora.h>
#include <aurora/gfx.h>
#include <aurora/imgui.h>
#include <dolphin/vi.h>
#include <imgui_internal.h>
#include <SDL3/SDL_dialog.h>

#if defined(__ANDROID__)
#include "touch_pad.h"
#endif

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <string>

namespace PortDebug {

namespace {
bool sAudioSettingsApplied = false;
bool sPresentationSettingsApplied = false;
}

bool IsResizeGrip(ImGuiWindow* window, ImGuiID id) {
  for (int n = 0; n < 4; ++n) {
    if (id == ImGui::GetWindowResizeCornerID(window, n) ||
        id == ImGui::GetWindowResizeBorderID(window, static_cast< ImGuiDir >(n))) {
      return true;
    }
  }
  return false;
}

struct TouchScroll {
  ImGuiWindow* window = nullptr;
  bool decided = false;
  bool dragging = false;
  float velocity = 0.f;
};
TouchScroll sTouchScroll;

bool TouchScrolling() { return sTouchScroll.dragging; }

void UpdateTouchScroll() {
  ImGuiContext& g = *ImGui::GetCurrentContext();
  const ImGuiIO& io = g.IO;
  TouchScroll& scroll = sTouchScroll;
  const bool touch = io.MouseSource == ImGuiMouseSource_TouchScreen;

  if (io.MouseClicked[0]) {
    scroll = TouchScroll{};
    if (touch) {
      ImGuiWindow* window = ScrollableWindowAt(g.HoveredWindow);
      if (window != nullptr && window->InnerClipRect.Contains(io.MouseClickedPos[0])) {
        scroll.window = window;
      }
    }
  }
  if (scroll.window == nullptr) {
    return;
  }

  if (io.MouseDown[0]) {
    if (!scroll.decided) {
      const ImVec2 delta = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left, 0.f);
      const float threshold = g.FontSize * 0.6f;
      if (delta.x * delta.x + delta.y * delta.y < threshold * threshold) {
        return;
      }
      scroll.decided = true;
      ImGuiWindow* activeWindow = g.ActiveIdWindow;
      const bool ownDrag =
          g.MovingWindow != nullptr ||
          (g.ActiveId != 0 && activeWindow != nullptr &&
           (g.ActiveId == ImGui::GetWindowScrollbarID(activeWindow, ImGuiAxis_X) ||
            g.ActiveId == ImGui::GetWindowScrollbarID(activeWindow, ImGuiAxis_Y) ||
            IsResizeGrip(activeWindow, g.ActiveId)));
      if (std::fabs(delta.y) <= std::fabs(delta.x) || ownDrag) {
        scroll.window = nullptr;
        return;
      }
      scroll.dragging = true;
    }
    if (!scroll.dragging) {
      return;
    }
    if (g.ActiveId != 0) {
      ImGui::ClearActiveID();
    }
    ImGui::SetScrollY(scroll.window, scroll.window->Scroll.y - io.MouseDelta.y);
    if (io.DeltaTime > 0.f) {
      const float instant = -io.MouseDelta.y / io.DeltaTime;
      scroll.velocity += (instant - scroll.velocity) * 0.4f;
    }
    return;
  }

  if (!scroll.dragging) {
    scroll.window = nullptr;
    return;
  }
  const float y = scroll.window->Scroll.y;
  const bool atEdge = (scroll.velocity < 0.f && y <= 0.f) ||
                      (scroll.velocity > 0.f && y >= scroll.window->ScrollMax.y);
  if (atEdge || std::fabs(scroll.velocity) < g.FontSize) {
    scroll = TouchScroll{};
    return;
  }
  ImGui::SetScrollY(scroll.window, y + scroll.velocity * io.DeltaTime);
  scroll.velocity *= std::exp(-4.f * io.DeltaTime);
}

void ClearTouchHover() {
  ImGuiIO& io = ImGui::GetIO();
  if (io.MouseSource == ImGuiMouseSource_TouchScreen && io.MouseReleased[0] &&
      !ImGui::IsAnyMouseDown()) {
    io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
  }
}

static bool DrawArea(SDL_Window* window, SDL_Rect* area) {
  if (!SDL_GetWindowSafeArea(window, area))
    return false;
#if defined(__ANDROID__)
  int left, top, right, bottom;
  int h = 0, ph = 0;
  if (DrawInsetsPx(left, top, right, bottom) && SDL_GetWindowSize(window, nullptr, &h) &&
      SDL_GetWindowSizeInPixels(window, nullptr, &ph) && h > 0 && ph > 0) {
    const int drawTop = static_cast< int >(top * static_cast< float >(h) / static_cast< float >(ph));
    if (drawTop < area->y) {
      area->h += area->y - drawTop;
      area->y = drawTop;
    }
  }
#endif
  return true;
}

bool DrawPageWindow() {
  const ImGuiViewport* viewport = ImGui::GetMainViewport();
  ImVec2 pos = viewport->WorkPos;
  ImVec2 size = viewport->WorkSize;
  SDL_Window* window = MainWindow();
  SDL_Rect safe;
  int windowWidth = 0, windowHeight = 0;
  if (window != nullptr && DrawArea(window, &safe) &&
      SDL_GetWindowSize(window, &windowWidth, &windowHeight) && windowWidth > 0 &&
      windowHeight > 0 && safe.w > 0 && safe.h > 0) {
    const float sx = size.x / static_cast< float >(windowWidth);
    const float sy = size.y / static_cast< float >(windowHeight);
    pos = ImVec2(pos.x + safe.x * sx, pos.y + safe.y * sy);
    size = ImVec2(safe.w * sx, safe.h * sy);
  }
  ImGui::SetNextWindowPos(pos, ImGuiCond_Always);
  ImGui::SetNextWindowSize(size, ImGuiCond_Always);
  constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove |
                                      ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                                      ImGuiWindowFlags_NoSavedSettings |
                                      ImGuiWindowFlags_NoScrollbar |
                                      ImGuiWindowFlags_NoScrollWithMouse;
  bool open = true;
  if (ImGui::Begin("Primoid VR###Metroid Prime Port##touch", nullptr, kFlags)) {
    const ImGuiStyle& style = ImGui::GetStyle();
    const char* const kClose = "Close";
    const float closeWidth = ImGui::CalcTextSize(kClose).x + style.FramePadding.x * 4.f;
    const char* const kTitle = "Primoid VR";
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(kTitle);
    const char* const kBuild = MP_BUILD_REVISION;
    const float buildWidth = ImGui::CalcTextSize(kBuild).x;
    const bool buildFits = ImGui::GetContentRegionAvail().x >
                           ImGui::CalcTextSize(kTitle).x + buildWidth + closeWidth +
                               style.ItemSpacing.x * 5.f;
    if (buildFits) {
      ImGui::SameLine(0.f, style.ItemSpacing.x * 2.f);
      ImGui::TextDisabled("%s", kBuild);
    }
#if !defined(__ANDROID__)
    const std::string keyHint = HotkeyHint();
    const char* const kKeys = keyHint.c_str();
    if (ImGui::GetContentRegionAvail().x > ImGui::CalcTextSize(kTitle).x + buildWidth +
                                               ImGui::CalcTextSize(kKeys).x + closeWidth +
                                               style.ItemSpacing.x * 8.f) {
      ImGui::SameLine(0.f, style.ItemSpacing.x * 3.f);
      ImGui::TextDisabled("%s", kKeys);
    }
#endif
    ImGui::SameLine();
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - closeWidth);
    if (ImGui::Button(kClose, ImVec2(closeWidth, 0.f))) {
      open = false;
    }
    ImGui::Separator();
    DrawSearchField();

    static int sPage = 0;
    if (const int jumpPage = TakeJumpPage(); jumpPage >= 0) {
      sPage = jumpPage;
    }
    static bool sStartPending = true;
    if (sStartPending) {
      for (int i = 0; i < kDebugPageCount; ++i) {
        if (SDL_strcasecmp(GetStartTarget().page.c_str(), kDebugPages[i].name) == 0) {
          sPage = i;
        }
      }
      sStartPending = false;
    }
    float listWidth = 0.f;
    for (int i = 0; i < kDebugPageCount; ++i) {
      listWidth = std::max(listWidth, ImGui::CalcTextSize(kDebugPages[i].name).x);
    }
    listWidth += style.FramePadding.x * 2.f + style.WindowPadding.x * 2.f;
    const float rowHeight = ImGui::GetFrameHeight() * 1.2f;
    if (ImGui::BeginChild("##pages", ImVec2(listWidth, 0.f), ImGuiChildFlags_Borders)) {
      for (int i = 0; i < kDebugPageCount; ++i) {
        if (ImGui::Selectable(kDebugPages[i].name, sPage == i && !Searching(),
                              ImGuiSelectableFlags_None, ImVec2(0.f, rowHeight))) {
          sPage = i;
          sSearch[0] = '\0';
        }
      }
    }
    ImGui::EndChild();
    ImGui::SameLine();
    const bool searching = Searching();
    ImGui::PushID(searching ? -1 : sPage);
    if (ImGui::BeginChild("##page", ImVec2(0.f, 0.f), ImGuiChildFlags_Borders)) {
      if (searching) {
        DrawSearchResults();
      } else {
        DrawPageBody(kDebugPages[sPage]);
      }
    }
    ImGui::EndChild();
    ImGui::PopID();
  }
  ImGui::End();
  return open;
}

bool DrawDesktopWindow() {
  ImGui::SetNextWindowPos(ImVec2(8.f, 8.f), ImGuiCond_FirstUseEver);
  ImGui::SetNextWindowSize(ImVec2(440.f, 200.f), ImGuiCond_FirstUseEver);
  if (port::EnvString("MP_DEBUG_TAB") != nullptr)
    ImGui::SetNextWindowSize(ImVec2(520.f, 620.f), ImGuiCond_Once);
  bool open = true;
  if (ImGui::Begin("Primoid VR###Metroid Prime Port", &open, ImGuiWindowFlags_MenuBar)) {
    if (ImGui::BeginMenuBar()) {
      ImGui::TextUnformatted(HotkeyHint().c_str());
      const ImGuiStyle& style = ImGui::GetStyle();
      if (ImGui::GetContentRegionAvail().x >
          ImGui::CalcTextSize(MP_BUILD_REVISION).x + style.ItemSpacing.x * 3.f) {
        ImGui::SameLine(0.f, style.ItemSpacing.x * 3.f);
        ImGui::TextDisabled("%s", MP_BUILD_REVISION);
      }
      ImGui::EndMenuBar();
    }

    DrawSearchField();
    if (Searching()) {
      if (ImGui::BeginChild("##search-results")) {
        DrawSearchResults();
      }
      ImGui::EndChild();
    } else if (ImGui::BeginTabBar("##debug_tabs", ImGuiTabBarFlags_FittingPolicyScroll)) {
      static bool sStartPending = true;
      const int jumpPage = TakeJumpPage();
      for (int i = 0; i < kDebugPageCount; ++i) {
        const DebugPage& page = kDebugPages[i];
        const bool start =
            sStartPending && SDL_strcasecmp(GetStartTarget().page.c_str(), page.name) == 0;
        if (ImGui::BeginTabItem(page.name, nullptr,
                                start || i == jumpPage ? ImGuiTabItemFlags_SetSelected : 0)) {
          if (start)
            sStartPending = false;
          DrawPageBody(page);
          ImGui::EndTabItem();
        }
      }
      ImGui::EndTabBar();
    }
  }
  ImGui::End();
  return open;
}

static bool ApplyChangedSetting(const std::string& key, const std::string& value) {
  if (key == "cannon_textures_applied") {
    PortTextures::RequestUserPackReload();
    return true;
  }
  if (key.compare(0, 3, "vr_") == 0) {
    return PortVr::ApplyVrSetting(key, value);
  }
  if (key == "logging") {
    ApplySetting(key, value);
    const bool on = sLogFile || port::EnvFlag("MP_LOG");
    if (on && !PortLogFile::Active()) {
      PortLogFile::Start();
    }
    if (!on) {
      PortLog::Write("metroid_prime_port: logging=0 changed in the settings file: log off until it is turned on\n");
    }
    PortLog::SetEnabled(on);
#if !defined(__ANDROID__)
    aurora_set_log_level(on ? LOG_DEBUG : LOG_FATAL);
#endif
  } else if (key == "vsync") {
    ApplySetting(key, value);
    ApplyVsync();
  } else if (key == "fullscreen") {
    ApplySetting(key, value);
    VISetWindowFullscreen(sFullscreen);
  } else if (key == "render_scale") {
    ApplySetting(key, value);
    sDynScale = 0.f;
    ResetDynamicRes();
    VISetFrameBufferScale(EffectiveRenderScale());
  } else if (key == "msaa" || key == "anisotropy") {
    ApplySetting(key, value);
    ApplyGraphicsQuality();
  } else if (key == "graphics_backend") {
    PortDebug::EGraphicsBackend backend = sGraphicsBackend;
    const auto choices = PortGraphicsBackend::Choices();
    if (!PortDebug::ParseGraphicsBackend(value, backend) ||
        std::find(choices.begin(), choices.end(), backend) == choices.end()) {
      return false;
    }
    sGraphicsBackend = backend;
  } else {
    return false;
  }
  return true;
}

void PollSettingsFile(bool now) {
  const uint64_t ms = SDL_GetTicks();
  if (!now && ms - sSettingsPollMs < 250) {
    return;
  }
  sSettingsPollMs = ms;
  const std::filesystem::path path = PortPaths::detail::FromUtf8(SettingsFilePath());
  std::error_code ec;
  const std::filesystem::file_time_type time = std::filesystem::last_write_time(path, ec);
  if (ec) {
    return;
  }
  const std::uintmax_t size = std::filesystem::file_size(path, ec);
  if (ec) {
    return;
  }
  std::map< std::string, std::string > changed;
  {
    std::lock_guard< std::mutex > lock(sSettingsFileMutex);
    if (time == sSettingsFileTime && size == sSettingsFileSize) {
      return;
    }
    std::ifstream file(path);
    if (!file.is_open()) {
      return;
    }
    std::map< std::string, std::string > values = SettingValues(file);
    for (const auto& [key, value] : values) {
      const auto known = sSettingsFileValues.find(key);
      if (known == sSettingsFileValues.end() || known->second != value) {
        changed.emplace(key, value);
      }
    }
    sSettingsFileValues = std::move(values);
    sSettingsFileTime = time;
    sSettingsFileSize = size;
  }
  for (const auto& [key, value] : changed) {
    if (ApplyChangedSetting(key, value)) {
      PortLog::Write("metroid_prime_port: %s=%s changed in the settings file, applied\n", key.c_str(),
                     value.c_str());
    }
  }
}

void DrawUI() {
  EnsureInitialized();
  PollSettingsFile(false);
#if !defined(__ANDROID__)
  static Uint64 nextOptionsRequestPoll = 0;
  if (SDL_GetTicks() >= nextOptionsRequestPoll) {
    nextOptionsRequestPoll = SDL_GetTicks() + 250;
    if (!PortPaths::UserFolder().empty()) {
      std::error_code ec;
      const auto request = PortPaths::detail::FromUtf8(PortPaths::UserFolder()) / "open_options.request";
      if (std::filesystem::remove(request, ec)) {
        sVisible = true;
        if (SDL_Window* window = MainWindow()) {
          SDL_RestoreWindow(window);
          SDL_RaiseWindow(window);
        }
      }
    }
  }
#endif
  if (!sAudioSettingsApplied) {
    sAudioSettingsApplied = true;
    SetAiAudioEnabled(sAiAudioEnabled);
    SetMusyxAudioEnabled(sMusyxAudioEnabled);
  }
  if (!sPresentationSettingsApplied) {
    sPresentationSettingsApplied = true;
    ApplyVsync();
    ApplyPresentSharpness();
    aurora_set_per_pixel_lighting(sPerPixelLighting && !sOriginalExperience);
  } else if (EffectiveVsync() != sAppliedVsync) {
    ApplyVsync();
  }
  if (sFullscreenHotkey.exchange(false, std::memory_order_acq_rel)) {
    SetFullscreen(!VIGetWindowFullscreen());
  }
#if !defined(__ANDROID__)
  else if (const int window = sWindowFullscreen.exchange(-1, std::memory_order_acq_rel);
           window >= 0 && (window != 0) != sFullscreen) {
    sFullscreen = window != 0;
    MarkDirty();
  }
#endif
  ProcessCardPicks();
  ProcessGpuDriverPick();
#if !defined(__ANDROID__)
  PortImporters::Poll();
#endif
  FinishRemasteredImport();
  DrawMenuHintToast();
  DrawStaleImportToast();
  HoldBackgroundShadersOnFrontEnd();
  BeginTopToastStack();
  DrawDiscReadFailedAlert();
  DrawShaderCompilationToast();
  DrawUpdateToast();
  DrawNoteToast();
  DrawPhotoUI();
  DrawResumePrompt();
#if defined(PORT_TOUCH_OVERLAY)
  DrawTouchOverlay();
#endif
  if (sTouchLayoutSavePending.exchange(false, std::memory_order_acq_rel)) {
    MarkDirty();
    SaveSettings();
  }
  SyncGameOptions();
  if (!sVisible) {
    static auto sLastChangeLog = std::chrono::steady_clock::now();
    if (sSettingsDirty && sSettingsLogged && std::chrono::steady_clock::now() - sLastChangeLog > std::chrono::seconds(1)) {
      sLastChangeLog = std::chrono::steady_clock::now();
      LogSettingChanges(SettingsText());
    }
    UpdateMenuSounds(false);
    sTouchScroll = TouchScroll{};
    if (sGalleryOpen) {
      CloseGallery();
    }
    FreeRetiredGalleryTextures(false);
    return;
  }

  UpdateTouchScroll();
  BeginSearchJump();
  const bool open = PageLayout() ? DrawPageWindow() : DrawDesktopWindow();
  EndSearchJump();
  ClearTouchHover();
  DrawGalleryWindow();

  if (!open) {
    sVisible = false;
  }
  UpdateMenuSounds(sVisible);

  if (sSettingsDirty && !ImGui::IsAnyItemActive()) {
    PollSettingsFile(true);
    SaveSettings();
  }
}

}
