#include <aurora/aurora.h>
#include <aurora/dvd.h>
#include <aurora/gfx.h>
#include <aurora/event.h>
#include <aurora/main.h>
#include <dolphin/gx.h>
#include <dolphin/vi.h>
#include <dolphin/dvd.h>

#include "port_env.h"
#include "port_strings.h"
#include "port_embedded.h"
#include "port_crash.h"
#include "port_disc.h"
#include "port_gci.h"
#include "port_debug.h"
#include "port_graphics_backend.h"
#include "port_paths.h"
#include "port_actor_collision_bounds.h"
#include "port_apclient.h"
#include "port_randomizer.h"
#include "port_textures.h"
#include "port_prompts.h"
#include "port_build_info.h"
#include "port_disc_replace.h"
#include "port_disc_verify.h"
#include "port_log.h"
#include "port_log_file.h"
#include "port_memory_log.h"
#include "port_mods.h"
#include "port_pal_languages.h"
#include "port_flaahgra_music.h"
#include "port_room_geo.h"
#include "port_importers.h"
#include "port_remastered_import.h"
#include "port_gci.h"
#include "port_storage_report.h"
#include "port_gpu_driver.h"

#include <SDL3/SDL_dialog.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_platform_defines.h>
#if defined(SDL_PLATFORM_IOS)
#include "port_ios.h"
#endif
#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_messagebox.h>
#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_timer.h>

#if defined(__ANDROID__)
#include <SDL3/SDL_system.h>
#include <android/log.h>
#include <sys/system_properties.h>
#endif
#if (defined(__linux__) && !defined(__ANDROID__)) || defined(__APPLE__)
#include <sys/utsname.h>
#endif

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <clocale>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

extern "C" int metroid_main(int argc, char** argv);
extern "C" void AIPortShutdown(void);

#include "vr/openxr_integration.h"
#include "vr/vr_settings.h"

namespace {
#if defined(__ANDROID__)
void AndroidLogCallback(AuroraLogLevel level, const char* module, const char* message,
                        unsigned int len) {
    int priority = ANDROID_LOG_INFO;
    switch (level) {
    case LOG_DEBUG:
        priority = ANDROID_LOG_DEBUG;
        break;
    case LOG_WARNING:
        priority = ANDROID_LOG_WARN;
        break;
    case LOG_ERROR:
        priority = ANDROID_LOG_ERROR;
        break;
    case LOG_FATAL:
        priority = ANDROID_LOG_FATAL;
        break;
    case LOG_INFO:
    default:
        break;
    }
    char line[2048];
    std::snprintf(line, sizeof(line), "[%s] %.*s", module != nullptr ? module : "", static_cast< int >(len),
                  message);
    __android_log_write(priority, "aurora", line);
    PortLogFile::Write("aurora", line);
}
#else
void StderrLogCallback(AuroraLogLevel level, const char* module, const char* message, unsigned int len) {
    if (!PortLog::Enabled()) {
        return;
    }
    const char* name = "unknown";
    switch (level) {
    case LOG_DEBUG:
        name = "debug";
        break;
    case LOG_INFO:
        name = "info";
        break;
    case LOG_WARNING:
        name = "warning";
        break;
    case LOG_ERROR:
        name = "error";
        break;
    case LOG_FATAL:
        name = "fatal";
        break;
    default:
        break;
    }
    std::fprintf(stderr, "[%s] [%s] %.*s\n", name, module != nullptr ? module : "", static_cast< int >(len), message);
}
#endif

std::string LowerExtension(const std::filesystem::path& path) {
    std::string ext = path.extension().string();
    for (char& c : ext) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return ext;
}

bool IsDiscImage(const std::filesystem::path& path) {
    static const char* const kExtensions[] = {".iso", ".gcm", ".rvz", ".wbfs", ".ciso", ".nkit"};
    const std::string ext = LowerExtension(path);
    for (const char* candidate : kExtensions) {
        if (ext == candidate) {
            return true;
        }
    }
    return false;
}

bool IsSupportedId(const char* id6, unsigned diskNumber, unsigned version) {
    return PortDiscReplace::IsSupportedId(id6, diskNumber, version);
}

enum class DiscMatch { No, Maybe, Yes };

DiscMatch MatchDiscImage(const std::filesystem::path& path) {
    if (!IsDiscImage(path)) {
        return DiscMatch::No;
    }
    const std::string ext = LowerExtension(path);
    if (ext != ".iso" && ext != ".gcm") {
        return DiscMatch::Maybe;
    }
    SDL_IOStream* file = SDL_IOFromFile(PortPaths::detail::ToUtf8(path).c_str(), "rb");
    if (file == nullptr) {
        return DiscMatch::No;
    }
    Uint8 header[8] = {};
    const size_t got = SDL_ReadIO(file, header, sizeof(header));
    SDL_CloseIO(file);
    return got == sizeof(header) && IsSupportedId(reinterpret_cast<const char*>(header), header[6], header[7])
               ? DiscMatch::Yes
               : DiscMatch::No;
}

std::string FindDiscNextToExecutable() {
#if defined(__ANDROID__)
    const char* rawBase = SDL_GetBasePath();
    const std::string base = rawBase != nullptr ? rawBase : "";
#elif defined(SDL_PLATFORM_IOS)
    const std::string base = PortIos::DocumentsFolder();
#else
    const std::string base = PortPaths::detail::ExecutableFolder();
#endif
    if (base.empty()) {
        return {};
    }
    namespace fs = std::filesystem;
    try {
        std::error_code ec;
        const fs::path baseDir = PortPaths::detail::FromUtf8(base);
        std::vector<fs::path> dirs{baseDir};
        for (fs::directory_iterator it(baseDir, ec), end; !ec && it != end; it.increment(ec)) {
            std::error_code entryEc;
            if (it->is_directory(entryEc)) {
                dirs.push_back(it->path());
            }
        }
        std::sort(dirs.begin() + 1, dirs.end());
        std::string maybe;
        for (const fs::path& dir : dirs) {
            std::vector<fs::path> files;
            for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
                std::error_code entryEc;
                if (it->is_regular_file(entryEc) && IsDiscImage(it->path())) {
                    files.push_back(it->path());
                }
            }
            std::sort(files.begin(), files.end());
            for (const fs::path& file : files) {
                const DiscMatch match = MatchDiscImage(file);
                if (match == DiscMatch::Yes) {
                    return PortPaths::detail::ToUtf8(file);
                }
                if (match == DiscMatch::Maybe && maybe.empty()) {
                    maybe = PortPaths::detail::ToUtf8(file);
                }
            }
        }
        if (!maybe.empty()) {
            return maybe;
        }
    } catch (const std::exception& e) {
        PortLog::Write("metroid_prime_port: searching for a disc image failed: %s\n", e.what());
    }
    return {};
}

const char* DiscFromEnvironment() {
    const char* env = port::EnvString("MP_DISC");
    return env != nullptr && env[0] != '\0' ? env : nullptr;
}

const char* ResolveDiscPath(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        if (argv[i][0] != '-' && argv[i][0] != '\0') {
            return argv[i];
        }
    }
    if (const char* env = DiscFromEnvironment()) {
        return env;
    }
    if (const char* saved = PortDebug::DiscPath(); saved != nullptr) {
#if defined(__ANDROID__)
        if (std::strncmp(saved, "content://", 10) == 0) {
            const std::string local = PortPaths::UserFolder() + "disc.iso";
            std::error_code ec;
            static const std::string sLocal =
                !PortPaths::UserFolder().empty() && std::filesystem::exists(local, ec) ? local : std::string();
            if (!sLocal.empty()) {
                return sLocal.c_str();
            }
            return saved;
        }
        if (const char* name = std::strrchr(saved, '/'); name != nullptr && std::strcmp(name, "/disc.iso") == 0) {
            const std::string moved = PortPaths::UserFolder() + "disc.iso";
            std::error_code ec;
            static const std::string sMoved =
                !PortPaths::UserFolder().empty() && moved != saved && std::filesystem::exists(moved, ec) ? moved
                                                                                                         : std::string();
            if (!sMoved.empty()) {
                return sMoved.c_str();
            }
        }
#endif
        std::error_code ec;
        if (std::filesystem::exists(saved, ec)) {
            return saved;
        }
    }
    static const std::string sFound = FindDiscNextToExecutable();
    if (sFound.empty()) {
        return nullptr;
    }
    PortLog::Write("metroid_prime_port: using the disc image next to the executable: %s\n", sFound.c_str());
    return sFound.c_str();
}

void ReportDiscOpenFailure(const char* path) {
    PortLog::Write( "metroid_prime_port: failed to open disc image: %s\n", path);
    SDL_ClearError();
    SDL_IOStream* probe = SDL_IOFromFile(path, "rb");
    if (probe == nullptr) {
        PortLog::Write( "  the file itself could not be opened: %s\n", SDL_GetError());
        return;
    }
    const Sint64 size = SDL_GetIOSize(probe);
    Uint8 header[8] = {};
    const size_t got = SDL_ReadIO(probe, header, sizeof(header));
    SDL_CloseIO(probe);
    if (got != sizeof(header)) {
        PortLog::Write( "  the file opened but is only %lld bytes: too short to be a disc\n",
                        static_cast<long long>(size));
        return;
    }
    PortLog::Write( "  the file opened and is %lld bytes, so the disc parser rejected it\n",
                    static_cast<long long>(size));
    PortLog::Write( "  first bytes: %02x %02x %02x %02x %02x %02x %02x %02x\n", header[0], header[1],
                    header[2], header[3], header[4], header[5], header[6], header[7]);
}

bool ResolveDiscFromArgs(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        if (argv[i][0] != '-' && argv[i][0] != '\0') {
            return true;
        }
    }
    return DiscFromEnvironment() != nullptr;
}

std::array<char, 6> DiscId6(const DVDDiskID& id) {
    std::array<char, 6> id6{};
    std::memcpy(id6.data(), id.gameName, 4);
    std::memcpy(id6.data() + 4, id.company, 2);
    return id6;
}

bool IsSupportedDisc(const DVDDiskID* id) {
    return id != nullptr && IsSupportedId(DiscId6(*id).data(), id->diskNumber, id->gameVersion);
}

bool OpenDiscImage(const char* path) {
    if (!aurora_dvd_open(path)) {
        return false;
    }
    if (PortDisc::IsTrilogy(PortDisc::Current()) && !aurora_dvd_set_root("MP1", "rs5mp1_p.dol")) {
        PortLog::Write("metroid_prime_port: the Trilogy disc has no MP1 directory or rs5mp1_p.dol\n");
        aurora_dvd_close();
        return false;
    }
    return true;
}

std::string FindUnreadableDiscFile() {
    constexpr size_t kFilesToCheck = 8;
    const Uint64 start = SDL_GetTicks();
    const s32 count = aurora_dvd_base_entry_count();
    std::vector<std::pair<int64_t, s32>> ends;
    for (s32 entry = 1; entry < count; ++entry) {
        const int64_t offset = aurora_dvd_base_offset(entry);
        if (offset < 0) {
            continue;
        }
        void* file = aurora_dvd_base_open(entry);
        const int64_t size = file != nullptr ? aurora_dvd_base_seek(file, 0, SEEK_END) : -1;
        aurora_dvd_base_close(file);
        ends.emplace_back(offset + std::max<int64_t>(size, 0), entry);
    }
    std::sort(ends.begin(), ends.end(), std::greater<>());
    ends.resize(std::min(ends.size(), kFilesToCheck));
    for (const auto& [end, entry] : ends) {
        void* file = aurora_dvd_base_open(entry);
        const int64_t size = file != nullptr ? aurora_dvd_base_seek(file, 0, SEEK_END) : -1;
        uint8_t last = 0;
        const bool ok = size == 0 || (size > 0 && aurora_dvd_base_seek(file, size - 1, SEEK_SET) == size - 1 &&
                                      aurora_dvd_base_read(file, &last, 1) == 1);
        aurora_dvd_base_close(file);
        if (!ok) {
            char path[256] = {};
            return DVDConvertEntrynumToPath(entry, path, sizeof(path)) ? std::string(path) : "entry " + std::to_string(entry);
        }
    }
    PortLog::Write("metroid_prime_port: disc image is complete (its last %zu files read in %llu ms)\n", ends.size(),
                   static_cast<unsigned long long>(SDL_GetTicks() - start));
    return {};
}

constexpr const char* kSupportedDisc =
    "Metroid Prime for the GameCube is supported: USA 1.00, 1.01\nand 1.02 (GM8E01), and PAL (GM8P01, experimental).";

const char* SupportedDiscText() {
    return kSupportedDisc;
}

std::string DescribeDisc(const char* id6, unsigned version) {
    return PortDiscReplace::DescribeDisc(id6, version);
}

std::string DescribeUnsupportedDisc(const DVDDiskID* id) {
    if (id == nullptr) {
        return "This disc image has no readable game id.";
    }
    return DescribeDisc(DiscId6(*id).data(), id->gameVersion);
}

bool AskPickDisc(const char* title, const std::string& message, const char* pickLabel, bool offerPick) {
    if (port::EnvFlag("MP_NO_DISC_DIALOG")) {
        return offerPick;
    }
    int windowCount = 0;
    SDL_Window** windows = SDL_GetWindows(&windowCount);
    SDL_Window* window = windows != nullptr && windowCount > 0 ? windows[0] : nullptr;
    SDL_free(windows);
    if (window == nullptr) {
        return offerPick;
    }
    enum { kClose, kPick };
    const SDL_MessageBoxButtonData buttons[] = {
        {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, kPick, pickLabel},
        {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT | (offerPick ? 0u : SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT), kClose,
         "Close"},
    };
    SDL_MessageBoxData data{};
    data.flags = SDL_MESSAGEBOX_ERROR;
    data.window = window;
    data.title = title;
    data.message = message.c_str();
    data.numbuttons = offerPick ? 2 : 1;
    data.buttons = offerPick ? buttons : buttons + 1;
    int answer = -1;
    if (!SDL_ShowMessageBox(&data, &answer)) {
        PortLog::Write("metroid_prime_port: could not show the disc message: %s\n", SDL_GetError());
        return offerPick;
    }
    return offerPick && answer == kPick;
}

bool ShowDiscError(const std::string& problem, const std::string& path, bool askNext) {
    const std::string message = problem + "\n\n" + path + "\n\n" + SupportedDiscText();
    return AskPickDisc("Metroid Prime: wrong disc image", message, "Pick another disc", askNext);
}

void ForgetDisc(const std::string& path) {
    bool forget = false;
    if (const char* remembered = PortDebug::DiscPath(); remembered != nullptr && path == remembered) {
        forget = true;
    }
#if defined(__ANDROID__)
    if (!PortPaths::UserFolder().empty() && path == PortPaths::UserFolder() + "disc.iso") {
        std::error_code ec;
        if (std::filesystem::remove(path, ec)) {
            PortLog::Write("metroid_prime_port: deleted the copy of the refused disc\n");
        }
        forget = true;
    }
#endif
    if (forget) {
        PortDebug::SetDiscPath("");
        PortDebug::SaveSettingsNow();
        PortLog::Write("metroid_prime_port: forgot the remembered disc image\n");
    }
}

std::string DiscReadFailedMarker() {
    return PortPaths::UserFolder().empty() ? std::string() : PortPaths::UserFolder() + "disc-read-failed";
}

std::string s_mountedDisc;

void NoteDiscReadFailure() {
    PortLog::Write("metroid_prime_port: a read of the disc image failed\n");
    const std::string marker = DiscReadFailedMarker();
    if (marker.empty()) {
        return;
    }
    if (FILE* file = std::fopen(marker.c_str(), "wb"); file != nullptr) {
        std::fputs(s_mountedDisc.c_str(), file);
        std::fclose(file);
    }
}

bool DiscReadFailedLastTime(const std::string& path) {
    const std::string marker = DiscReadFailedMarker();
    if (marker.empty()) {
        return false;
    }
    std::ifstream in(marker, std::ios::binary);
    if (!in) {
        return false;
    }
    const std::string failed = port::ReadAllText(in);
    in.close();
    std::error_code ec;
    std::filesystem::remove(marker, ec);
    PortDebug::NoteDiscReadFailedLastSession();
    return failed == path;
}

#if defined(__ANDROID__)
std::string CopyDiscFromContentUri(const std::string& uri) {
    std::string target;
    return PortDiscReplace::CopyToUserFolder(uri, &target, nullptr, nullptr, nullptr).empty() ? target : std::string();
}

void TakeDiscPickedLastLaunch() {
    const char* dir = SDL_GetAndroidInternalStoragePath();
    if (dir == nullptr) {
        return;
    }
    const std::filesystem::path file = std::filesystem::path(dir) / "pending_disc_uri";
    std::string chosen;
    {
        std::ifstream in(file);
        std::getline(in, chosen);
    }
    std::error_code ec;
    std::filesystem::remove(file, ec);
    if (chosen.empty()) {
        return;
    }
    PortLog::Write("metroid_prime_port: using the disc image picked before the app was restarted\n");
    if (std::strncmp(chosen.c_str(), "content://", 10) == 0) {
        const std::string local = CopyDiscFromContentUri(chosen);
        if (!local.empty()) {
            chosen = local;
        }
    }
    PortDebug::SetDiscPath(chosen.c_str());
    PortDebug::SaveSettingsNow();
    PortLog::Write("metroid_prime_port: disc image set to %s\n", chosen.c_str());
}
#endif

std::string AskForDiscImage(bool* cancelled = nullptr) {
    static std::atomic< bool > answered{false};
    static std::atomic< bool > dismissed{false};
    static std::string chosen;
    if (cancelled != nullptr) {
        *cancelled = false;
    }
    answered.store(false);
    dismissed.store(false);
    chosen.clear();
    static const SDL_DialogFileFilter filters[] = {
        {"Metroid Prime disc image (iso, gcm, rvz, wbfs, ciso, nkit)", "iso;gcm;rvz;wbfs;ciso;nkit"},
        {"All files", "*"},
    };
    if (port::EnvFlag("MP_NO_DISC_DIALOG")) {
        PortLog::Write( "metroid_prime_port: not asking for a disc image (MP_NO_DISC_DIALOG)\n");
        return {};
    }
    int windowCount = 0;
    SDL_Window** windows = SDL_GetWindows(&windowCount);
    SDL_Window* window = windows != nullptr && windowCount > 0 ? windows[0] : nullptr;
    SDL_free(windows);
    if (window == nullptr) {
        PortLog::Write( "metroid_prime_port: no window to ask for a disc image on\n");
        return {};
    }
    PortLog::Write( "metroid_prime_port: no disc image found; asking for one\n");
    const SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_FILE_DIALOG_FILTERS_POINTER, const_cast<SDL_DialogFileFilter*>(filters));
    SDL_SetNumberProperty(props, SDL_PROP_FILE_DIALOG_NFILTERS_NUMBER, 2);
    SDL_SetPointerProperty(props, SDL_PROP_FILE_DIALOG_WINDOW_POINTER, window);
    SDL_SetStringProperty(props, SDL_PROP_FILE_DIALOG_TITLE_STRING,
                          "Select your Metroid Prime disc image (GameCube, USA v1.00, or PAL: experimental)");
    const SDL_DialogFileCallback onAnswer = [](void*, const char* const* files, int) {
        if (files != nullptr && files[0] != nullptr) {
            chosen = files[0];
        }
        dismissed.store(files != nullptr && files[0] == nullptr);
        answered.store(true);
    };
#if defined(SDL_PLATFORM_IOS)
    PortIos::ShowDiscPicker(window, onAnswer, nullptr);
#else
    SDL_ShowFileDialogWithProperties(SDL_FILEDIALOG_OPENFILE, onAnswer, nullptr, props);
#endif
    SDL_DestroyProperties(props);
    const Uint64 deadline = SDL_GetTicks() + 5 * 60 * 1000;
    while (!answered.load()) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT) {
                PortLog::Write( "metroid_prime_port: disc selection cancelled\n");
                return {};
            }
        }
        if (SDL_GetTicks() > deadline) {
            PortLog::Write( "metroid_prime_port: disc selection timed out\n");
            return {};
        }
        aurora_release_lost_surface();
        SDL_Delay(10);
    }
    if (!chosen.empty()) {
#if defined(__ANDROID__)
        if (std::strncmp(chosen.c_str(), "content://", 10) == 0) {
            const std::string local = CopyDiscFromContentUri(chosen);
            if (!local.empty()) {
                chosen = local;
            }
        }
#endif
        PortDebug::SetDiscPath(chosen.c_str());
        PortDebug::SaveSettingsNow();
        PortLog::Write( "metroid_prime_port: disc image set to %s\n", chosen.c_str());
    } else if (dismissed.load()) {
        PortLog::Write("metroid_prime_port: no disc image picked\n");
        if (cancelled != nullptr) {
            *cancelled = true;
        }
    }
    return chosen;
}

std::string PickDisc() {
    for (;;) {
        bool cancelled = false;
        std::string disc = AskForDiscImage(&cancelled);
        if (!disc.empty() || !cancelled) {
            return disc;
        }
        std::string message = std::string("No disc image was picked.\n\n") + SupportedDiscText();
#if defined(SDL_PLATFORM_IOS)
        message += "\n\nOr copy the image into On My iPhone (or iPad) > Metroid Prime in the Files app "
                   "and start the game again.";
#endif
        if (!AskPickDisc("Metroid Prime: no disc image", message,
                         "Pick a disc", true)) {
            return {};
        }
    }
}

const char* DefaultTexturesPath() {
    static const std::string sPath = [] {
#if defined(__ANDROID__)
        char* pref = SDL_GetPrefPath(nullptr, "Metroid Prime");
        if (pref == nullptr) {
            return std::string();
        }
        const std::string dir = std::string(pref) + "textures";
        SDL_free(pref);
#else
        const char* base = SDL_GetBasePath();
        if (base == nullptr) {
            return std::string();
        }
        const std::string dir = std::string(base) + "textures";
#endif
        std::error_code ec;
        return std::filesystem::is_directory(dir, ec) ? dir : std::string();
    }();
    return sPath.empty() ? nullptr : sPath.c_str();
}

AuroraBackend DesiredGraphicsBackend() {
#if defined(_WIN32) || (defined(__linux__) && !defined(__ANDROID__))
#if !defined(_WIN32)
    if (port::EnvFlag("MP_OPENGLES", PortDebug::OpenGles())) {
        return BACKEND_OPENGLES;
    }
#endif
    const char* const env = PortGraphicsBackend::EnvRequest();
    const PortGraphicsBackend::Request request = PortGraphicsBackend::Resolve(PortDebug::GraphicsBackend(), env);
    if (request.rejected) {
        std::string names;
        for (const PortDebug::EGraphicsBackend choice : PortGraphicsBackend::Choices()) {
            names += (names.empty() ? "" : ", ");
            names += PortDebug::GraphicsBackendConfigName(choice);
        }
        PortLog::Write("port: MP_GRAPHICS_BACKEND=%s is not one of %s; using graphics_backend=%s\n",
                       env, names.c_str(), PortDebug::GraphicsBackendConfigName(request.backend));
    }
    return PortGraphicsBackend::ToAurora(request.backend);
#else
    return port::EnvFlag("MP_OPENGLES", PortDebug::OpenGles()) ? BACKEND_OPENGLES : BACKEND_AUTO;
#endif
}
}

int main(int argc, char** argv) {
    const bool optionsOnly = argc == 2 && std::strcmp(argv[1], "--options") == 0;
#if defined(_WIN32)
    if (argc == 6 && std::strcmp(argv[1], "--log-copy") == 0) {
        return PortLogFile::RunCopy(argv[2], argv[3], argv[4], argv[5]);
    }
    PortLogFile::AttachParentConsole();
#endif
    if (argc == 2 && std::strcmp(argv[1], "--settings-selftest") == 0) {
        return PortDebug::SettingsSelfTest();
    }
    if (argc == 2 && std::strcmp(argv[1], "--version") == 0) {
        std::printf("Primoid VR 1.0 (PrimedGun %s, native port %s), build %s\n", MP_PRIMEDGUN_VERSION,
                    MP_BUILD_VERSION, MP_BUILD_REVISION);
        return 0;
    }
#if defined(__ANDROID__)
    for (const char* prop : {"debug.mport.env", "debug.mport.env2"}) {
        char value[PROP_VALUE_MAX] = {};
        __system_property_get(prop, value);
        std::string_view rest = value;
        while (!rest.empty()) {
            const size_t space = rest.find(' ');
            const std::string pair(rest.substr(0, space));
            rest = space == std::string_view::npos ? std::string_view{} : rest.substr(space + 1);
            if (const size_t eq = pair.find('='); eq != std::string::npos && eq != 0) {
                setenv(pair.substr(0, eq).c_str(), pair.c_str() + eq + 1, 1);
                PortLog::Write("%s: %s\n", prop, pair.c_str());
            }
        }
    }
#else
    if (argc >= 2 && std::strcmp(argv[1], "--import") == 0) {
        return PortImporters::RunFromCommandLine(argc, argv);
    }
    const bool importMovies = argc >= 2 && std::strcmp(argv[1], "--import-remastered-movies") == 0;
    if (importMovies || (argc >= 2 && std::strcmp(argv[1], "--import-remastered") == 0)) {
        if (argc < 3) {
            std::fprintf(stderr, "usage: %s %s <image.nsp> [key file]\n", argv[0], argv[1]);
            return 2;
        }
        PortDebug::LoadDiscPath();
        const char* disc = ResolveDiscPath(1, argv);
        if (disc == nullptr || !OpenDiscImage(disc)) {
            std::fprintf(stderr, "cannot open the Metroid Prime disc image; set MP_DISC\n");
            return 1;
        }
        const DVDDiskID* id = DVDGetCurrentDiskID();
        int result = 1;
        if (!IsSupportedDisc(id)) {
            std::fprintf(stderr, "unsupported disc: %s\n", DescribeUnsupportedDisc(id).c_str());
        } else {
            result = PortRemastered::RunImportFromCommandLine(argv[2], argc >= 4 ? argv[3] : "", importMovies);
        }
        aurora_dvd_close();
        return result;
    }
    if (argc >= 2 && std::strcmp(argv[1], "--import-dread-samus") == 0) {
        if (argc < 3) {
            std::fprintf(stderr, "usage: %s %s <image.nsp|xci> [key file]\n", argv[0], argv[1]);
            return 2;
        }
        PortDebug::LoadDiscPath();
        const char* disc = ResolveDiscPath(1, argv);
        if (disc == nullptr || !OpenDiscImage(disc)) {
            std::fprintf(stderr, "cannot open the Metroid Prime disc image; set MP_DISC\n");
            return 1;
        }
        const DVDDiskID* id = DVDGetCurrentDiskID();
        int result = 1;
        if (!IsSupportedDisc(id)) {
            std::fprintf(stderr, "unsupported disc: %s\n", DescribeUnsupportedDisc(id).c_str());
        } else {
            result = PortRemastered::RunDreadSamusImportFromCommandLine(argv[2], argc >= 4 ? argv[3] : "");
        }
        aurora_dvd_close();
        return result;
    }
    if (argc >= 2 && std::strcmp(argv[1], "--import-echoes-suits") == 0) {
        if (argc != 3) {
            std::fprintf(stderr, "usage: %s %s <Echoes disc image>\n", argv[0], argv[1]);
            return 2;
        }
        PortDebug::LoadDiscPath();
        const char* disc = ResolveDiscPath(1, argv);
        if (disc == nullptr || !OpenDiscImage(disc)) {
            std::fprintf(stderr, "cannot open the Metroid Prime disc image; set MP_DISC\n");
            return 1;
        }
        const DVDDiskID* id = DVDGetCurrentDiskID();
        int result = 1;
        if (!IsSupportedDisc(id)) {
            std::fprintf(stderr, "unsupported disc: %s\n", DescribeUnsupportedDisc(id).c_str());
        } else {
            result = PortRemastered::RunEchoesSuitsImportFromCommandLine(argv[2]);
        }
        aurora_dvd_close();
        return result;
    }
    if (argc >= 2 && std::strcmp(argv[1], "--import-pal-languages") == 0) {
        if (argc != 3) {
            std::fprintf(stderr, "usage: %s %s <PAL disc image>\n", argv[0], argv[1]);
            return 2;
        }
        return PortPalLanguages::RunFromCommandLine(argv[2]);
    }
    if (argc >= 2 && std::strcmp(argv[1], "--import-flaahgra-music") == 0) {
        if (argc != 3) {
            std::fprintf(stderr, "usage: %s %s <PAL/JP GameCube or Trilogy image>\n", argv[0], argv[1]);
            return 2;
        }
        return PortFlaahgraMusic::RunFromCommandLine(argv[2]);
    }
#endif
    {
        const bool logFile = port::EnvFlag("MP_LOG_FILE", PortDebug::LogFile());
        if (logFile && !PortLogFile::Start()) {
            PortLog::Write("port: cannot write the log to %s\n", PortLogFile::Path().c_str());
        }
        PortLog::SetEnabled(logFile || port::EnvFlag("MP_LOG"));
    }
    PortCrash::Install();
    PortLog::Write("metroid_prime_port: PrimedGun %s (native port %s), build %s\n", MP_PRIMEDGUN_VERSION,
                   MP_BUILD_VERSION, MP_BUILD_REVISION);
    for (const std::string& line : PortPaths::MigrationLog()) {
        PortLog::Write("port: portable data: %s\n", line.c_str());
    }
    PortRandomizer::EnsureLoaded();
    PortAp::EnsureLoaded();
    const bool widescreen = PortDebug::AspectMode() != PortDebug::kAspect_4_3;
    const bool dumpTextures = port::EnvFlag("MP_DUMP_TEXTURES");
    std::string resourcesPath;
#if defined(__ANDROID__)
    if (char* pref = SDL_GetPrefPath(nullptr, "Metroid Prime")) {
        resourcesPath = pref;
        SDL_free(pref);
    }
#endif
    const unsigned long kRoomGeoMem1MB = 256;
#if defined(__ANDROID__) || defined(SDL_PLATFORM_IOS)
    const unsigned long kRoomGeoFrameBuffers = 6;
#else
    const unsigned long kRoomGeoFrameBuffers = 12;
#endif
    if (PortRemastered::ApplyPendingImport()) {
        PortLog::Write("metroid_prime_port: installed the imported Remastered models\n");
    }
    const bool roomGeometry = PortMods::HasRoomGeometry();
    const bool reserveRoomGeometry = true;
    uint32_t mem1Size = MEM1_DEFAULT_SIZE;
    {
        const int envMb = port::EnvInt("MP_MEM1_MB", -1);
        const unsigned long mb =
            envMb >= 0 ? static_cast<unsigned long>(envMb) : reserveRoomGeometry ? kRoomGeoMem1MB : 0;
        if (mb > MEM1_DEFAULT_SIZE / (1024 * 1024)) {
            mem1Size = static_cast<uint32_t>(std::min(mb, 1024UL) * 1024 * 1024);
            PortLog::Write("port: MEM1 arena raised to %u MB (%s)\n", mem1Size / (1024 * 1024),
                           envMb >= 0 ? "MP_MEM1_MB" : "room geometry reserve");
        }
    }
#if defined(__ANDROID__)
    const unsigned long kResidentMiB = 128;
#else
    const unsigned long kResidentMiB = 256;
#endif
    const unsigned long kResidentFrameBuffers = 2;
    const bool enabledRoomGeometry = roomGeometry && PortMods::HasEnabledRoomGeometry();
    bool resident = enabledRoomGeometry && PortDebug::RoomGeoResidentAtStartup();
    resident = enabledRoomGeometry && port::EnvFlag("MP_ROOM_GEO_RESIDENT", resident);
    uint32_t residentMiB = 0;
    if (resident) {
        const int envMiB = port::EnvInt("MP_ROOM_GEO_RESIDENT_MB", -1);
        residentMiB = static_cast<uint32_t>(
            envMiB >= 0 ? std::clamp(static_cast<unsigned long>(envMiB), 16UL, 2048UL) : kResidentMiB);
    }
    uint32_t frameBufferScale = !reserveRoomGeometry ? 1 : resident ? kResidentFrameBuffers : kRoomGeoFrameBuffers;
    const int envFrameBuffers = port::EnvInt("MP_FRAME_BUFFERS", -1);
    if (envFrameBuffers >= 0) {
        frameBufferScale = static_cast<uint32_t>(std::clamp(static_cast<unsigned long>(envFrameBuffers), 1UL, 16UL));
    }
    uint32_t frameStorageScale = 0;
    const int envStorageBuffers = port::EnvInt("MP_STORAGE_BUFFERS", -1);
    if (envStorageBuffers >= 0) {
        frameStorageScale = static_cast<uint32_t>(std::clamp(static_cast<unsigned long>(envStorageBuffers), 1UL, 16UL));
    }
    if (frameBufferScale > 1 || frameStorageScale > 1) {
        PortLog::Write("port: frame buffers at %ux, storage at %ux (%s)\n", frameBufferScale,
                       frameStorageScale != 0 ? frameStorageScale : frameBufferScale,
                       envFrameBuffers >= 0 || envStorageBuffers >= 0 ? "MP_FRAME_BUFFERS/MP_STORAGE_BUFFERS"
                                                                      : "room geometry reserve");
    }
    bool pipelineLazy = false;
    {
        char why[96] = "";
        pipelineLazy = PortMemoryLog::LowRamDevice(why, sizeof(why));
#if defined(__ANDROID__) && !defined(MP_ENABLE_OPENXR)
        if (!pipelineLazy) {
            pipelineLazy = true;
            std::strncat(why, ", Android", sizeof(why) - std::strlen(why) - 1);
        }
#endif
        const char* reason = why;
        if (const char* env = port::EnvString("MP_PIPELINE_LAZY"); env != nullptr && env[0] != '\0') {
            pipelineLazy = port::EnvFlag("MP_PIPELINE_LAZY", pipelineLazy);
            reason = "MP_PIPELINE_LAZY";
        }
        if (pipelineLazy || why[0] != '\0' || reason != why) {
            PortLog::Write("port: pipelines %s at startup (%s)\n", pipelineLazy ? "built on first use" : "precompiled",
                           reason);
        }
    }
    uint32_t pipelineEvictFrames = 0;
    if (pipelineLazy) {
        const int trimMib = port::EnvInt("MP_PIPELINE_TRIM_MIB", 1024);
        const int severeMib = port::EnvInt("MP_PIPELINE_TRIM_SEVERE_MIB", 512);
        PortMemoryLog::SetPipelinePressure(trimMib, severeMib);
        if (port::EnvString("MP_PIPELINE_TRIM_MIB") != nullptr ||
            port::EnvString("MP_PIPELINE_TRIM_SEVERE_MIB") != nullptr) {
            PortLog::Write("port: pipeline trim under %d MiB available, all idle under %d MiB "
                           "(MP_PIPELINE_TRIM_MIB/MP_PIPELINE_TRIM_SEVERE_MIB)\n",
                           trimMib, severeMib);
        }
    }
    {
        const int textureMib = port::EnvInt("MP_TEXTURE_PRESSURE_MIB", 1024);
        const int textureSevereMib = port::EnvInt("MP_TEXTURE_PRESSURE_SEVERE_MIB", 512);
        PortMemoryLog::SetTexturePressure(textureMib, textureSevereMib);
        if (port::EnvString("MP_TEXTURE_PRESSURE_MIB") != nullptr ||
            port::EnvString("MP_TEXTURE_PRESSURE_SEVERE_MIB") != nullptr) {
            PortLog::Write("port: texture pressure under %d MiB headroom, severe under %d MiB "
                           "(MP_TEXTURE_PRESSURE_MIB/MP_TEXTURE_PRESSURE_SEVERE_MIB)\n",
                           textureMib, textureSevereMib);
        }
    }
    if (const char* env = port::EnvString("MP_PIPELINE_EVICT"); env != nullptr && env[0] != '\0') {
        pipelineEvictFrames = static_cast<uint32_t>(std::strtoul(env, nullptr, 10));
        PortLog::Write("port: pipeline eviction %u frames (MP_PIPELINE_EVICT)\n", pipelineEvictFrames);
    }
    const bool pipelineSkipPbr = !port::EnvFlag("MP_PIPELINE_PBR", PortMods::AnyModEnabled());
    const std::string& userFolder = PortPaths::UserFolder();
    const char* cacheEnv = port::EnvString("MP_CACHE_PATH");
#if defined(__ANDROID__)
    const std::string defaultCache = PortPaths::detail::PrivateFolder();
#elif defined(SDL_PLATFORM_IOS)
    const std::string defaultCache = PortPaths::detail::WithSeparator(PortPaths::detail::PrefFolder());
#else
    const std::string& defaultCache = userFolder;
#endif
    const std::string cacheFolder = cacheEnv != nullptr && cacheEnv[0] != '\0' ? cacheEnv : defaultCache;
    PortLog::Write("port: user folder %s%s\n", userFolder.empty() ? "(none)" : userFolder.c_str(),
#if defined(__ANDROID__)
                   PortPaths::IsPortable() ? " (shared storage)" : "");
#else
                   PortPaths::IsPortable() ? " (portable)" : "");
#endif
#if defined(__ANDROID__)
    {
        std::string deviceInfo;
        for (const char* prop : {"ro.product.manufacturer", "ro.product.model", "ro.product.device",
                                 "ro.soc.manufacturer", "ro.soc.model", "ro.board.platform", "ro.hardware",
                                 "ro.build.version.release", "ro.build.version.sdk", "ro.build.fingerprint",
                                 "ro.hardware.vulkan", "ro.hardware.egl", "ro.gfx.driver.0"}) {
            char value[PROP_VALUE_MAX] = {};
            if (__system_property_get(prop, value) > 0 && value[0] != '\0') {
                deviceInfo += "\n  ";
                deviceInfo += prop;
                deviceInfo += ": ";
                deviceInfo += value;
            }
        }
        PortLog::Write("port: device:%s\n", deviceInfo.empty() ? " (no properties)" : deviceInfo.c_str());
    }
#elif defined(__linux__) || defined(__APPLE__)
    {
        struct utsname uts = {};
        if (uname(&uts) == 0) {
            PortLog::Write("port: host %s %s %s\n", uts.sysname, uts.release, uts.machine);
        }
    }
#endif
    PortMemoryLog::LogStartup();
    const std::span<const uint8_t> embeddedSeed = PortEmbedded::Find("initial_pipeline_cache.db");
    const std::span<const uint8_t> embeddedPrimedGunSeed = PortEmbedded::Find("primedgun_pipeline_cache.db");
#if !defined(__ANDROID__)
    static uint8_t windowIcon[] = {
#include "port_window_icon.inc"
    };
#endif
    AuroraConfig config = {
        .appName = "Metroid Prime",
        .userPath = userFolder.empty() ? nullptr : userFolder.c_str(),
        .cachePath = cacheFolder.empty() ? nullptr : cacheFolder.c_str(),
        .resourcesPath = resourcesPath.empty() ? nullptr : resourcesPath.c_str(),
        .desiredBackend = DesiredGraphicsBackend(),
        .msaa = static_cast<uint32_t>(PortDebug::Msaa()),
        .maxTextureAnisotropy = static_cast<uint16_t>(PortDebug::Anisotropy()),
        .vsync = false,
        .startFullscreen = !optionsOnly && PortDebug::Fullscreen(),
        .allowJoystickBackgroundEvents = false,
        .pauseOnFocusLost = false,
        .allowTextureDumps = dumpTextures,
        .allowCpuAdapter = false,
        .windowPosX = -1,
        .windowPosY = -1,
        .windowWidth = static_cast<uint32_t>(widescreen ? 1280 : 960),
        .windowHeight = 720,
#if !defined(__ANDROID__)
        .iconRGBA8 = windowIcon,
        .iconWidth = 64,
        .iconHeight = 64,
#else
        .iconRGBA8 = nullptr,
        .iconWidth = 0,
        .iconHeight = 0,
#endif
#if defined(__ANDROID__)
        .logCallback = nullptr,
        .logLevel = LOG_DEBUG,
#else
        .logCallback = StderrLogCallback,
        .logLevel = PortLog::Enabled() ? LOG_DEBUG : LOG_FATAL,
#endif
        .imGuiInitCallback = nullptr,
        .mem1Size = mem1Size,
        .mem2Size = ARAM_DEFAULT_SIZE,
        .frameBufferScale = frameBufferScale,
        .frameStorageScale = frameStorageScale,
        .residentGeometryMiB = residentMiB,
        .pipelineCacheSeedData = embeddedSeed.data(),
        .pipelineCacheSeedSize = embeddedSeed.size(),
        .pipelineCacheNoSeed = !port::EnvFlag("MP_PIPELINE_SEED", true),
        .pipelineCacheExtraSeedData = embeddedPrimedGunSeed.data(),
        .pipelineCacheExtraSeedSize = embeddedPrimedGunSeed.size(),
        .pipelineCacheExtraSeedName = "primedgun_pipeline_cache.db",
        .pipelineCacheExtraSeedStereo = false,
        .pipelineCacheLazy = pipelineLazy,
        .pipelineEvictFrames = pipelineEvictFrames,
        .pipelineCacheSkipPbr = pipelineSkipPbr,
        .pipelineCacheSkipPbrReason = "no mod enabled",
        .vulkanLibraryDir = nullptr,
        .dawnEnableToggles = nullptr,
        .dawnDisableToggles = nullptr,
        .frameBuffersPinned = envFrameBuffers >= 0 || envStorageBuffers >= 0,
        .frameBuffersDeferred = !enabledRoomGeometry,
        .noGraphicsMessage = port::EnvFlag("MP_NO_DISC_DIALOG")
                                 ? nullptr
                                 : "No graphics device could be started, so the game can't show a picture.\n\n"
                                   "Update your graphics driver. In a virtual machine, turn on 3D acceleration "
                                   "or run the game on the host instead.\n\n"
                                   "The log file in the user folder has the details.",
    };

#if defined(_WIN32)
    SDL_SetHint(SDL_HINT_JOYSTICK_THREAD, "0");
#endif

#if defined(__ANDROID__)
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "1");
    config.logCallback = AndroidLogCallback;
#endif
#if !defined(_WIN32) && !defined(__ANDROID__) && !defined(__APPLE__)
    {
        const char* requested = SDL_GetHint(SDL_HINT_VIDEO_DRIVER);
        const char* x11 = std::getenv("DISPLAY");
        const auto present = [](const char* v) { return v != nullptr && v[0] != '\0'; };
        const bool unnamed = !present(requested);
        const auto named = [](std::string_view name, std::string_view driver) {
            return name.size() == driver.size() && SDL_strncasecmp(name.data(), driver.data(), driver.size()) == 0;
        };
        const auto listsX11 = [&](const char* list) {
            std::string_view rest = list;
            while (!rest.empty()) {
                const size_t comma = rest.find(',');
                if (named(rest.substr(0, comma), "x11"))
                    return true;
                if (comma == std::string_view::npos)
                    break;
                rest.remove_prefix(comma + 1);
            }
            return false;
        };
        const bool windowless = !unnamed && (named(requested, "offscreen") || named(requested, "dummy"));
        const bool underSteam =
            !windowless && (present(std::getenv("SteamAppId")) || present(std::getenv("SteamGameId")));
        if (!unnamed && underSteam && present(x11) && !named(requested, "x11") && listsX11(requested)) {
            const std::string was = requested;
            SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "x11", SDL_HINT_OVERRIDE);
            PortLog::Write("port: launched by Steam, so using SDL's x11 video driver instead of "
                           "SDL_VIDEODRIVER=%s; Steam Input only applies the game's controller layout "
                           "to X11 windows. Set SDL_VIDEODRIVER=wayland to keep Wayland.\n",
                           was.c_str());
        } else if (!unnamed && underSteam && !listsX11(requested)) {
            PortLog::Write("port: SDL_VIDEODRIVER=%s under Steam; Steam Input will not see this window "
                           "focused and keeps its Desktop controller layout.\n",
                           requested);
        } else if (unnamed && present(x11)) {
            SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "x11");
            PortLog::Write(
                         "port: using SDL's x11 video driver on %s; its wayland backend hangs on "
                         "window creation under GNOME (libdecor). Set SDL_VIDEODRIVER to "
                         "override.\n",
                         x11);
        } else if (unnamed) {
            std::fputs("port: no DISPLAY set, so SDL will use its wayland backend, which hangs on "
                       "window creation under GNOME (libdecor). Run under an X display, or set "
                       "SDL_VIDEODRIVER yourself.\n",
                       stderr);
        }
    }
#endif
    PortVr::ApplyVrEnvironmentOverrides();
    PortVr::PushVrSettingsToAurora();
    const PortVr::OpenXRStartupResult vrStartup = optionsOnly
        ? PortVr::OpenXRStartupResult::Disabled : PortVr::OpenXRPrepareAurora(config);
    config.pipelineCacheExtraSeedStereo =
        vrStartup == PortVr::OpenXRStartupResult::Prepared || port::EnvFlag("MP_PIPELINE_SEED_EYES", false);
    if (vrStartup == PortVr::OpenXRStartupResult::Unavailable) {
        PortLog::Write("port: OpenXR unavailable: %s\n", PortVr::OpenXRLastError().c_str());
        if (PortVr::GetVrSettings().required || PortVr::OpenXRHeadsetIsOnlyDisplay()) {
            PortVr::OpenXRRequestAppQuit("The headset could not start: " + PortVr::OpenXRLastError());
            PortVr::OpenXRShutdownBeforeAurora();
            return 1;
        }
    }
    const std::filesystem::path markerDir = std::filesystem::path(userFolder.empty() ? "." : userFolder);
    const std::filesystem::path glesMarker = markerDir / "opengles_starting";
    const std::filesystem::path glMarker = markerDir / "opengl_starting";
    if (config.desiredBackend == BACKEND_OPENGLES || config.desiredBackend == BACKEND_OPENGL) {
        const bool gles = config.desiredBackend == BACKEND_OPENGLES;
        const std::filesystem::path& marker = gles ? glesMarker : glMarker;
        std::error_code ec;
        if (std::filesystem::exists(marker, ec)) {
            if (gles) {
                PortLog::Write("port: the last start on OpenGL ES did not finish; turning it off\n");
                PortDebug::SetOpenGles(false);
            } else {
                PortLog::Write("port: the last start on OpenGL did not finish; using Auto\n");
                PortDebug::SetGraphicsBackend(PortDebug::kGraphicsBackend_Auto);
            }
            config.desiredBackend = BACKEND_AUTO;
            std::filesystem::remove(marker, ec);
        } else {
            std::ofstream(marker) << "1\n";
        }
    }
    const std::filesystem::path driverMarker =
        std::filesystem::path(userFolder.empty() ? "." : userFolder) / "gpu_driver_starting";
    static std::string vulkanLibraryDir;
    const char* envDriver = port::EnvString("MP_GPU_DRIVER");
    {
        const std::string driver = envDriver != nullptr ? envDriver : PortDebug::GpuDriver();
        std::error_code ec;
        const bool headsetKeepsSystemDriver =
            vrStartup == PortVr::OpenXRStartupResult::Prepared && envDriver == nullptr;
        if (!driver.empty() && headsetKeepsSystemDriver && PortGpuDriver::Supported()) {
            PortLog::Write("port: GPU driver %s is not used with the headset; using the system driver\n",
                           driver.c_str());
            PortGpuDriver::SetLoadError("the headset runs on the system driver");
        }
        if (!driver.empty() && !headsetKeepsSystemDriver && config.desiredBackend != BACKEND_OPENGLES &&
            PortGpuDriver::Supported()) {
            if (std::filesystem::exists(driverMarker, ec)) {
                PortLog::Write("port: the last start with GPU driver %s crashed; using the system driver\n",
                               driver.c_str());
                PortDebug::SetGpuDriver("");
                PortGpuDriver::SetLoadError("it crashed last time; switched back to the system driver");
                std::filesystem::remove(driverMarker, ec);
            } else {
                std::ofstream(driverMarker) << driver << '\n';
                vulkanLibraryDir = PortGpuDriver::Prepare(driver);
                config.vulkanLibraryDir = vulkanLibraryDir.empty() ? nullptr : vulkanLibraryDir.c_str();
            }
        } else {
            std::filesystem::remove(driverMarker, ec);
        }
    }
    PortDebug::ApplyStorageClamp();
    static std::string dawnEnableToggles;
    static std::string dawnDisableToggles;
    PortDebug::BeginDriverWorkarounds(userFolder, dawnEnableToggles, dawnDisableToggles);
    config.dawnEnableToggles = dawnEnableToggles.c_str();
    config.dawnDisableToggles = dawnDisableToggles.c_str();
    aurora_set_per_pixel_lighting(PortDebug::PerPixelLighting());
    const AuroraInfo auroraInfo = aurora_initialize(argc, argv, &config);
    if (auroraInfo.window != nullptr) {
        SDL_SetWindowTitle(auroraInfo.window, "Primoid VR");
    }
    std::setlocale(LC_NUMERIC, "C");
    if (config.desiredBackend == BACKEND_OPENGLES || config.desiredBackend == BACKEND_OPENGL) {
        std::error_code ec;
        std::filesystem::remove(config.desiredBackend == BACKEND_OPENGLES ? glesMarker : glMarker, ec);
    }
    if (aurora_vulkan_library_failed() && !PortGpuDriver::Active().empty()) {
        PortLog::Write("port: Vulkan failed with GPU driver %s; using the system driver\n",
                       PortGpuDriver::Active().c_str());
        if (envDriver == nullptr) {
            PortDebug::SetGpuDriver("");
        }
        PortGpuDriver::SetLoadError("Vulkan failed to start with it; switched back to the system driver");
    }
    {
        std::error_code ec;
        std::filesystem::remove(driverMarker, ec);
    }
    if (aurora_get_frame_storage_scale() != (frameStorageScale != 0 ? frameStorageScale : frameBufferScale)) {
        PortLog::Write("port: frame storage at %ux, all this device allows\n", aurora_get_frame_storage_scale());
    }
    if (aurora_get_frame_buffer_scale() != frameBufferScale) {
        PortLog::Write("port: frame buffers at %ux, all this device allows\n", aurora_get_frame_buffer_scale());
    }
    PortRoomGeo::SetBuffersReady(aurora_get_frame_buffer_scale() > 1);
    if (resident) {
        const uint32_t got = aurora_get_resident_geometry_mib();
        PortRoomGeo::SetResident(got != 0);
        PortLog::Write("port: room geometry kept on the GPU in %u MiB\n", got);
        if (got != 0 && PortVr::GetVrSettings().deindex_vertices) {
            PortVr::PushVrSettingsToAurora();
            PortLog::Write("port: indexed vertices stay on the GPU while room geometry is kept there "
                           "(deindex_vertices is set but would send it every frame)\n");
        }
    }
    VISetFrameBufferScale(PortDebug::RenderScale());
    AuroraSetViewportPolicy(AURORA_VIEWPORT_FIT);

    const char* textures = port::EnvString("MP_TEXTURES");
    if (textures == nullptr || textures[0] == '\0') {
        textures = PortEmbedded::Under("textures/").empty() ? DefaultTexturesPath() : nullptr;
    }
    std::string userTextures;
    if (const char* env = port::EnvString("MP_USER_TEXTURES"); env != nullptr && env[0] != '\0') {
        userTextures = env;
    } else if (!PortPaths::UserFolder().empty()) {
        userTextures = PortPaths::UserFolder() + "user_textures";
    }
    PortTextures::Initialize(textures, userTextures.c_str());
    PortPrompts::Initialize(textures);

    if (optionsOnly) {
        SDL_SetWindowTitle(auroraInfo.window, "PrimedGun Port Options");
        SDL_ShowWindow(auroraInfo.window);
        if (!PortDebug::Visible()) PortDebug::Toggle();
        bool quit = false;
        while (!quit) {
            for (const AuroraEvent* event = aurora_update();
                 event != nullptr && event->type != AURORA_NONE; ++event) {
                if (event->type == AURORA_EXIT ||
                    (event->type == AURORA_SDL_EVENT && event->sdl.type == SDL_EVENT_KEY_DOWN &&
                     (event->sdl.key.scancode == SDL_SCANCODE_AC_BACK ||
                      event->sdl.key.scancode == SDL_SCANCODE_ESCAPE))) quit = true;
            }
            if (quit) break;
            if (aurora_begin_frame()) {
                PortDebug::DrawUI();
                aurora_end_frame();
                if (!PortDebug::Visible()) break;
            }
            SDL_Delay(16);
        }
        PortDebug::SaveSettingsNow();
        PortVr::OpenXRShutdownBeforeAurora();
        aurora_shutdown();
        return 0;
    }

    PortDebug::LoadDiscPath();
#if defined(__ANDROID__)
    TakeDiscPickedLastLaunch();
#endif
    std::string discImage;
    if (const char* resolved = ResolveDiscPath(argc, argv); resolved != nullptr) {
        discImage = resolved;
    } else {
        discImage = PickDisc();
    }
    if (discImage.empty()) {
        PortLog::Write(
                     "metroid_prime_port: no disc image given.\n"
                     "  usage: %s <path to Metroid Prime (USA v1.00, or PAL: experimental).iso>\n"
                     "  or set MP_DISC, or place the image next to the executable.\n", argv[0]);
        PortVr::OpenXRShutdownBeforeAurora();
        aurora_shutdown();
        return 1;
    }
    const char* discPath = discImage.c_str();

    const bool discFromArgs = ResolveDiscFromArgs(argc, argv);
    for (;;) {
        std::string problem;
        if (!OpenDiscImage(discPath)) {
            ReportDiscOpenFailure(discPath);
            problem = "This file could not be read as a GameCube disc image.";
        } else if (!IsSupportedDisc(DVDGetCurrentDiskID())) {
            problem = DescribeUnsupportedDisc(DVDGetCurrentDiskID());
            PortLog::Write("metroid_prime_port: unsupported disc: %s\n", problem.c_str());
            aurora_dvd_close();
        } else if (DiscReadFailedLastTime(discImage)) {
            PortLog::Write("metroid_prime_port: refused the disc image: a read of it failed last session\n");
            problem = "Part of this disc image couldn't be read last time, so it's damaged.\n"
                      "Copy the file again, or check it in Dolphin (Properties > Verify).";
            aurora_dvd_close();
        } else if (const std::string unreadable = FindUnreadableDiscFile(); !unreadable.empty()) {
            PortLog::Write("metroid_prime_port: disc image is incomplete: %s can't be read\n", unreadable.c_str());
            problem = "This disc image is incomplete or damaged: part of it (" + unreadable +
                      ") can't be read.\nIt's probably an interrupted download or copy. Copy the file again.";
            aurora_dvd_close();
        }
        if (problem.empty()) {
            break;
        }
        ForgetDisc(discImage);
        if (!ShowDiscError(problem, discImage, !discFromArgs)) {
            if (!discFromArgs) {
                PortLog::Write("metroid_prime_port: closed at the disc message\n");
            }
            PortVr::OpenXRShutdownBeforeAurora();
            aurora_shutdown();
            return 1;
        }
        PortLog::Write("metroid_prime_port: asking for the disc image again\n");
        discImage = PickDisc();
        if (discImage.empty()) {
            PortLog::Write("metroid_prime_port: no disc image given.\n");
            PortVr::OpenXRShutdownBeforeAurora();
            aurora_shutdown();
            return 1;
        }
        discPath = discImage.c_str();
    }
    PortLog::Write("metroid_prime_port: disc mounted: %s\n", discPath);
    PortDiscVerify::SetImagePath(discImage);
    const PortDisc::Version discVersion = PortDisc::Current();
    PortLog::Write("metroid_prime_port: disc is %s%s\n", PortDisc::Name(discVersion),
                   PortDisc::HasPalData(discVersion) ? " (experimental support)" : "");
    PortGci::SetGameCode(discVersion == PortDisc::Version::Trilogy      ? "R3ME"
                         : discVersion == PortDisc::Version::TrilogyPal ? "R3MP"
                         : discVersion == PortDisc::Version::Pal        ? "GM8P"
                                                                        : "GM8E");
    s_mountedDisc = discImage;
    aurora_dvd_set_read_error_callback(NoteDiscReadFailure);
    {
#if defined(__ANDROID__)
        const std::string cardBase = PortPaths::UserFolder();
#else
        const std::string cardBase = PortPaths::CardFolder();
#endif
        const std::filesystem::path user = PortGci::PathFromString(PortPaths::UserFolder());
        const std::filesystem::path card =
            PortGci::PathFromString(cardBase) / PortGci::CardRegion() / "Card A";
        if (!cardBase.empty() && PortGci::ImportPending(user, card)) {
            PortLog::Write("metroid_prime_port: imported the memory card the launcher left in %s\n",
                           PortGci::PathString(user / "primedgun" / "pending_import").c_str());
        }
    }
    PortRemastered::RemoveLegacyImport();
    PortStorageReport::StartLogging();
    PortMods::Initialize();
    {
        bool remastered = false;
        const PortMods::Status& status = PortMods::CurrentStatus();
        if (status.active) {
            for (const PortMods::ModInfo& mod : status.mods) {
                if (mod.enabled && mod.import) {
                    remastered = true;
                    break;
                }
            }
        }
        char dynamicRes[64];
        if (PortDebug::DynamicRes()) {
            std::snprintf(dynamicRes, sizeof(dynamicRes), "on (target %d, min %.2f)", PortDebug::DynamicResTarget(),
                          static_cast<double>(PortDebug::DynamicResMin()));
        } else {
            std::snprintf(dynamicRes, sizeof(dynamicRes), "off");
        }
        char scale[16] = "auto";
        if (PortDebug::RenderScale() > 0.f) {
            std::snprintf(scale, sizeof(scale), "%.2fx", static_cast<double>(PortDebug::RenderScale()));
        }
        const char* vsync = !PortDebug::VsyncEnabled() ? "off"
                            : PortDebug::Turbo()       ? "on (off under MP_TURBO)"
                            : vrStartup == PortVr::OpenXRStartupResult::Prepared ? "on (off while the headset runs)"
                                                                                 : "on";
        PortLog::Write("port: settings: backend %s (in use: %s), msaa %d, anisotropy %d, scale %s, dynamic-res %s, "
                       "smoothing %s (interp %s), vsync %s, frame-cap %d, remastered-models %s\n",
                       PortGraphicsBackend::DisplayName(config.desiredBackend),
                       PortGraphicsBackend::DisplayName(aurora_get_backend()), PortDebug::Msaa(),
                       PortDebug::Anisotropy(), scale, dynamicRes,
                       PortDebug::SmoothFrames() ? "on" : "off", PortDebug::FrameInterpolation() ? "on" : "off",
                       vsync, PortDebug::FrameRateCap(),
                       remastered ? "on" : "off");
        PortDebug::LogSettings();
    }
    PortActorCollisionBounds::Reset();

    aurora_update();

    if (vrStartup == PortVr::OpenXRStartupResult::Prepared) {
        if (PortVr::OpenXRStartAfterAurora(auroraInfo.backend)) {
            PortLog::Write("port: OpenXR session started\n");
        } else {
            PortLog::Write("port: OpenXR did not start: %s\n", PortVr::OpenXRLastError().c_str());
            if (PortVr::GetVrSettings().required || PortVr::OpenXRHeadsetIsOnlyDisplay()) {
                PortVr::OpenXRRequestAppQuit("The headset session could not start: " + PortVr::OpenXRLastError());
                PortVr::OpenXRShutdownBeforeAurora();
                aurora_dvd_close();
                aurora_shutdown();
                return 1;
            }
        }
    }

    int result = 1;
    try {
        result = metroid_main(argc, argv);
    } catch (const std::exception& error) {
        PortLog::Write( "metroid_prime_port: %s\n", error.what());
    }
    PortDebug::SaveSettingsNow();

    PortVr::OpenXRShutdownBeforeAurora();
    AIPortShutdown();
    PortRemastered::StopImport();
    PortDiscVerify::Shutdown();
    PortDiscReplace::Shutdown();
    PortActorCollisionBounds::Reset();
    aurora_dvd_close();
    aurora_shutdown();
    return result;
}
