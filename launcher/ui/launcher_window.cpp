// SPDX-License-Identifier: GPL-3.0-or-later
//
// Derived from PrimedGun's DolphinQt/MainWindow.cpp (GPL-2.0-or-later).

#include "launcher_window.h"

#include "cannon_textures.h"
#include "disc_probe.h"
#include "launcher_music.h"
#include "widgets.h"
#include "port_settings_file.h"
#include "primedgun_import.h"
#include "style.h"
#include "tabs.h"

// Qt's `slots` keyword is an empty macro, which would erase port_save_convert.h's
// `std::array<Slot, 3> slots;` member (reached through port_gci.h).
#pragma push_macro("slots")
#undef slots
#include "port_gci.h"
#pragma pop_macro("slots")

#include <QCloseEvent>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QLinearGradient>
#include <QPainter>
#include <QPixmap>
#include <QProcessEnvironment>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSaveFile>
#include <QStyle>
#include <QTabWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cstdlib>

namespace PrimedGunLauncher {
namespace {

constexpr int kForceStopDelayMs = 10000;
// While the game runs, edits are written at most this often, so a dragged
// slider reaches the game as it moves.
constexpr int kLiveSaveMs = 150;

QString LauncherVersion() { return QStringLiteral(PRIMEDGUN_LAUNCHER_VERSION); }

void StyleGameButton(QPushButton* button, bool primary = false) {
  button->setFlat(true);
  button->setStyleSheet(primary ? Style::kPrimaryGameButton : Style::kGameButton);
}

QString DiscWarning(const QString& path, const DiscInfo& info) {
  if (path.isEmpty()) {
    return {};
  }
  switch (info.check) {
  case DiscCheck::WrongGame:
    return QObject::tr("Wrong game");
  case DiscCheck::WrongRevision:
    return QObject::tr("Wrong revision");
  case DiscCheck::UnsupportedFormat:
    return QObject::tr("Format not supported");
  case DiscCheck::Unreadable:
    return QFileInfo::exists(path) ? QObject::tr("Cannot read file") : QObject::tr("File not found");
  case DiscCheck::Ok:
  case DiscCheck::Unverified:
    break;
  }
  return {};
}

// Whether a disc image is PAL: its game keeps its saves on the EUR card and
// reads only GM8P saves (PortGci::CardRegion, IsGameFile). False for anything
// else, also when no disc is selected or its header is not read (WBFS).
bool IsPalDisc(const QString& path) { return !path.isEmpty() && ProbeDisc(ToPath(path)).Pal(); }

// Primoid VR (Nishirasu 2026-11-28): the window's page painted with the art in <launcher folder>/theme/
// (the first .jpg/.png; his Tallon Overworld landing site), covering the window and anchored to its bottom so the
// gunship stays in view, under a navy wash that keeps the text readable. Plain navy without art.
class BackgroundPage : public QWidget {
public:
  BackgroundPage(const QString& exeFolder, QWidget* parent) : QWidget(parent) {
    const QDir theme(QDir(exeFolder).filePath(QStringLiteral("theme")));
    const QStringList images = theme.entryList({QStringLiteral("*.jpg"), QStringLiteral("*.jpeg"), QStringLiteral("*.png")},
                                               QDir::Files, QDir::Name);
    if (!images.isEmpty()) {
      m_art.load(theme.filePath(images.first()));
    }
  }

protected:
  void paintEvent(QPaintEvent*) override {
    QPainter painter(this);
    painter.fillRect(rect(), QColor(0x06, 0x0b, 0x1a));
    if (m_art.isNull()) {
      return;
    }
    const QSize cover = m_art.size().scaled(size(), Qt::KeepAspectRatioByExpanding);
    if (m_scaled.size() != cover) {
      m_scaled = m_art.scaled(cover, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    painter.drawPixmap(QPoint((width() - cover.width()) / 2, height() - cover.height()), m_scaled);
    QLinearGradient wash(0, 0, 0, height());
    wash.setColorAt(0.0, QColor(0x06, 0x0b, 0x1a, 100));
    wash.setColorAt(1.0, QColor(0x06, 0x0b, 0x1a, 140));
    painter.fillRect(rect(), wash);
  }

private:
  QPixmap m_art;
  QPixmap m_scaled;  // the art at the window's size, made again only when that changes
};

// The card the game mounts for that disc: <card base>/<region>/Card A.
QString CardFolderFor(const LauncherPaths& paths, bool pal) {
  return QDir::cleanPath(paths.cardBase +
                         (pal ? QStringLiteral("/EUR/Card A") : QStringLiteral("/USA/Card A")));
}

// One of the Setup tab's game-file boxes (a red-outlined panel): a title row, with room for its buttons in `head`,
// then what the file is for, then `body` for its state.
QFrame* FileBox(const QString& title, const QString& what, QHBoxLayout*& head, QVBoxLayout*& body) {
  auto* frame = new QFrame;
  frame->setObjectName(QStringLiteral("PrimedGunPanel"));
  frame->setStyleSheet(QStringLiteral("QFrame#PrimedGunPanel QLabel { background: transparent; }"
                                      "QLabel#NishFileTitle { color: #ffffff; font-weight: bold; }"));
  body = new QVBoxLayout(frame);
  body->setContentsMargins(10, 8, 10, 8);
  body->setSpacing(4);
  head = new QHBoxLayout;
  auto* name = new QLabel(title);
  name->setObjectName(QStringLiteral("NishFileTitle"));
  head->addWidget(name);
  head->addStretch();
  body->addLayout(head);
  auto* note = new QLabel(what);
  note->setObjectName(QStringLiteral("PrimedGunMuted"));
  note->setWordWrap(true);
  body->addWidget(note);
  return frame;
}

// A label's colour by its object name (PrimedGunGood / PrimedGunBad / PrimedGunMuted / NishFileName): a new object
// name only restyles once the widget is polished again.
void SetTone(QLabel* label, const QString& objectName) {
  if (label->objectName() == objectName) {
    return;
  }
  label->setObjectName(objectName);
  label->style()->unpolish(label);
  label->style()->polish(label);
}

} // namespace

LauncherWindow::LauncherWindow()
    : m_paths(ResolvePaths()), m_ctx(m_model, m_paths, this),
      m_ini(m_paths.launcherIni, QSettings::IniFormat) {
  setWindowTitle(QStringLiteral("Primoid VR v%1 (built on PrimedGun v%2)")
                     .arg(QLatin1String(kPrimoidVrVersion), LauncherVersion()));
  setWindowIcon(QIcon(QStringLiteral(":/PrimedGun.png")));
  // Wider than PrimedGun's 700: the Nish's VR settings tab has a section list beside its rows.
  setMinimumSize(900, 720);
  resize(1000, 800);

  auto* page = new BackgroundPage(m_paths.exeFolder, this);
  page->setStyleSheet(Style::kPage);
  auto* layout = new QVBoxLayout(page);
  layout->setContentsMargins(14, 12, 14, 10);
  layout->setSpacing(8);

  m_ctx.onEdited = [this] { OnEdited(); };
  m_ctx.openPortOptions = [this] { OpenPortOptions(); };
  // No updater in Primoid VR (Nishirasu 2026-11-21: "remove that updater"): it would offer the official
  // PrimedGun release over this build.
  m_ctx.saveKeyNow = [this](std::string_view key) { SaveKeyNow(key); };

  // Nishirasu's own defaults: what a reset gives the keys this file names (his calibration, 2026-11-27). Read once at
  // start, before the tabs are built (the Nish preset shows them); key=value lines as in port_settings.ini.
  {
    QFile mine(QDir(m_paths.userFolder).filePath(QStringLiteral("port_settings.my_defaults.ini")));
    if (mine.open(QIODevice::ReadOnly | QIODevice::Text)) {
      std::map<std::string, std::string, std::less<>> values;
      for (const QString& raw : QString::fromUtf8(mine.readAll()).split(QLatin1Char('\n'))) {
        const QString line = raw.trimmed();
        const int eq = line.indexOf(QLatin1Char('='));
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')) || eq <= 0) {
          continue;
        }
        values[line.left(eq).trimmed().toStdString()] = line.mid(eq + 1).trimmed().toStdString();
      }
      m_model.SetUserDefaults(values);
    }
  }

  BuildMusicBar(layout);

  m_tabs = new QTabWidget(page);
  m_tabs->setDocumentMode(true);
  BuildSetupTab(m_tabs);
  BuildControllerTab(m_ctx, m_tabs);
  BuildCalibrationTab(m_ctx, m_tabs);
  // No Cannon Textures tab in Primoid VR (Nishirasu 2026-11-27: "remove the cannon texture tab"); the
  // VR body's own Dread cannon replaced the retail textures it edited. cannon_tab.cpp stays compiled, unused.
  BuildNishVrTab(m_ctx, m_tabs);
  BuildLayoutTab(m_ctx, m_tabs);
  BuildTutorialsTab(m_ctx, m_tabs);
  BuildPortConfigTab(m_ctx, m_tabs);
  BuildAboutTab(m_ctx, m_tabs);
  layout->addWidget(m_tabs, 1);
  BuildFooter(layout);
  setCentralWidget(page);

  restoreGeometry(m_ini.value(QStringLiteral("geometry")).toByteArray());
  // Once: a window size saved by the 700-wide launcher grows to fit the new tab (later sizes are kept as chosen).
  if (m_ini.value(QStringLiteral("nish_layout"), 0).toInt() < 1) {
    resize(std::max(width(), 1000), std::max(height(), 800));
    m_ini.setValue(QStringLiteral("nish_layout"), 1);
  }

  m_forceStopTimer = new QTimer(this);
  m_forceStopTimer->setSingleShot(true);
  connect(m_forceStopTimer, &QTimer::timeout, this, [this] {
    if (m_game != nullptr) {
      m_forceStopOffered = true;
      m_stopButton->setText(tr("Force Stop"));
      m_runStatus->setText(tr("The game has not closed yet. Force Stop ends it at once."));
    }
  });

  m_liveSaveTimer = new QTimer(this);
  m_liveSaveTimer->setSingleShot(true);
  m_liveSaveTimer->setInterval(kLiveSaveMs);
  connect(m_liveSaveTimer, &QTimer::timeout, this, [this] {
    if (m_game != nullptr) {
      SaveSettings();
    }
  });

  m_watcher = new QFileSystemWatcher(this);
  connect(m_watcher, &QFileSystemWatcher::fileChanged, this, [this] { OnSettingsFileChanged(); });
  connect(m_watcher, &QFileSystemWatcher::directoryChanged, this,
          [this] { OnSettingsFileChanged(); });

  LoadSettings();
  if (SelectedDisc().isEmpty()) {
    // First start: the disc the game itself last used, if any.
    PortSettingsFile file;
    if (file.Load(ToPath(m_paths.settingsFile))) {
      if (const auto disc = file.Get("disc_path"); disc && !disc->empty()) {
        SetSelectedDisc(QString::fromStdString(*disc));
      }
    }
  }
  WatchSettingsFile();
  // The disc kept from the last session gets its name, PAL tag and warning too
  // (SetSelectedDisc does this only for a new pick); it also sets the buttons.
  UpdateSelectedGame();
  StartMusic();
}

LauncherWindow::~LauncherWindow() = default;

// --- the music bar (Primoid VR) -----------------------------

void LauncherWindow::BuildMusicBar(QVBoxLayout* layout) {
  const QDir folder(QDir(m_paths.exeFolder).filePath(QStringLiteral("music")));
  const QStringList files = folder.entryList({QStringLiteral("*.mp3"), QStringLiteral("*.wav"), QStringLiteral("*.flac")},
                                             QDir::Files, QDir::Name);
  m_musicFile = files.isEmpty() ? QString() : folder.filePath(files.first());

  auto* bar = new QHBoxLayout;
  bar->setSpacing(8);
  m_musicTitle = new QLabel;
  m_musicTitle->setObjectName(QStringLiteral("PrimedGunSection"));
  m_muteButton = new QToolButton;
  m_muteButton->setCheckable(true);
  m_muteButton->setIconSize(QSize(18, 18));
  auto* deviceLabel = new QLabel(tr("Sound device"));
  deviceLabel->setObjectName(QStringLiteral("PrimedGunMuted"));
  m_musicDevice = new QComboBox;
  m_musicDevice->installEventFilter(WheelBlocker::Instance());
  m_musicDevice->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
  m_musicDevice->setMinimumContentsLength(26);
  bar->addWidget(m_musicTitle);
  bar->addStretch(1);
  bar->addWidget(m_muteButton);
  bar->addSpacing(6);
  bar->addWidget(deviceLabel);
  bar->addWidget(m_musicDevice);
  layout->addLayout(bar);

  if (m_musicFile.isEmpty()) {
    m_musicTitle->setText(tr("No music (put a track in the launcher's music folder)"));
    m_musicTitle->setObjectName(QStringLiteral("PrimedGunMuted"));
    m_muteButton->setEnabled(false);
    m_musicDevice->setEnabled(false);
    UpdateMuteButton();
    return;
  }
  m_musicTitle->setText(QStringLiteral("♪  %1").arg(QFileInfo(m_musicFile).completeBaseName()));
  m_music = std::make_unique<LauncherMusic>();
  m_musicDevice->addItem(tr("System default"), QString());
  for (const QString& name : m_music->DeviceNames()) {
    m_musicDevice->addItem(name, name);
  }
  const int saved = m_musicDevice->findData(m_ini.value(QStringLiteral("music_device")).toString());
  m_musicDevice->setCurrentIndex(saved >= 0 ? saved : 0);
  m_muteButton->setChecked(m_ini.value(QStringLiteral("music_muted"), false).toBool());
  UpdateMuteButton();

  connect(m_muteButton, &QToolButton::toggled, this, [this](bool muted) {
    m_ini.setValue(QStringLiteral("music_muted"), muted);
    m_ini.sync();
    if (m_music) m_music->SetMuted(muted);
    UpdateMuteButton();
  });
  connect(m_musicDevice, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) {
    m_ini.setValue(QStringLiteral("music_device"), m_musicDevice->currentData().toString());
    m_ini.sync();
    StartMusic();
  });
  // A game started any other way (the "(game only)" shortcut, a dev script, another launcher) stops the music too.
  m_gameWatch = new QTimer(this);
  m_gameWatch->setInterval(1000);
  connect(m_gameWatch, &QTimer::timeout, this, [this] { UpdateMusicPause(); });
  m_gameWatch->start();
}

bool LauncherWindow::GameRunningNow() const {
  const unsigned long importPid = m_import != nullptr ? static_cast<unsigned long>(m_import->processId()) : 0;
  return m_game != nullptr || GameProcessRunning(importPid);
}

void LauncherWindow::UpdateMusicPause() {
  if (!m_music) {
    return;
  }
  const bool running = GameRunningNow();
  if (running != m_musicPausedForGame) {
    m_musicPausedForGame = running;
    m_music->SetPaused(running);
  }
}

void LauncherWindow::StartMusic() {
  if (!m_music || m_musicFile.isEmpty()) {
    return;
  }
  m_music->SetMuted(m_muteButton->isChecked());
  m_musicPausedForGame = GameRunningNow();
  m_music->SetPaused(m_musicPausedForGame);  // never over the game
  QString error;
  if (m_music->Play(m_musicFile, m_musicDevice->currentData().toString(), &error)) {
    m_musicTitle->setToolTip(tr("Playing on %1\n%2").arg(m_music->DeviceInUse(),
                                                         QDir::toNativeSeparators(m_musicFile)));
  } else {
    m_musicTitle->setToolTip(tr("The music could not play: %1").arg(error));
  }
  UpdateMuteButton();
}

void LauncherWindow::UpdateMuteButton() {
  const bool muted = m_muteButton->isChecked() || m_musicFile.isEmpty();
  m_muteButton->setIcon(style()->standardIcon(muted ? QStyle::SP_MediaVolumeMuted : QStyle::SP_MediaVolume));
  m_muteButton->setToolTip(m_musicFile.isEmpty() ? tr("No music in the music folder")
                           : muted               ? tr("Music muted: click to play it")
                                                 : tr("Mute the music"));
}

void LauncherWindow::BuildSetupTab(QTabWidget* tabs) {
  QVBoxLayout* layout = m_ctx.MakeScrollTab(tabs, tr("Setup"));
  layout->setContentsMargins(12, 10, 12, 0);
  auto* titleRow = new QHBoxLayout;
  titleRow->addWidget(m_ctx.Section(tr("Your game files")));
  titleRow->addStretch();
  auto* notesButton = new QPushButton(tr("Setup Notes"));
  StyleGameButton(notesButton);
  titleRow->addWidget(notesButton);
  layout->addLayout(titleRow);
  auto* filesNote = new QLabel(tr("Our mods are made on this PC from your own copies of these three games; nothing "
                                  "of them ships with this build. The two Switch games also need your console's "
                                  "keys."));
  filesNote->setObjectName(QStringLiteral("PrimedGunMuted"));
  filesNote->setWordWrap(true);
  layout->addWidget(filesNote);

  // 1. The GameCube disc: the game itself.
  QHBoxLayout* head = nullptr;
  QVBoxLayout* body = nullptr;
  layout->addWidget(FileBox(tr("1  Metroid Prime (GameCube)"),
                            tr("The game you play: USA 1.00 / 1.01 / 1.02, or PAL (experimental). ISO, NKit ISO, RVZ "
                               "or CISO."),
                            head, body));
  m_selectButton = new QPushButton(tr("Select Game..."));
  StyleGameButton(m_selectButton);
  head->addWidget(m_selectButton);
  auto* selectRow = new QHBoxLayout;
  m_selectedGame = new QLabel;
  m_selectedGame->setObjectName(QStringLiteral("NishFileName"));
  m_discWarning = new QLabel;
  m_discWarning->setObjectName(QStringLiteral("PrimedGunBad"));
  m_discWarning->setVisible(false);
  selectRow->addWidget(m_selectedGame);
  selectRow->addStretch();
  selectRow->addWidget(m_discWarning);
  body->addLayout(selectRow);

  // 2 and 3. The Switch games our mods are imported from.
  const auto switchBox = [&](const QString& title, const QString& what, QPushButton*& pick, QPushButton*& import,
                             QLabel*& file, QLabel*& state) {
    layout->addWidget(FileBox(title, what, head, body));
    pick = new QPushButton(tr("Select..."));
    import = new QPushButton(tr("Import"));
    StyleGameButton(pick);
    StyleGameButton(import);
    head->addWidget(pick);
    head->addWidget(import);
    auto* row = new QHBoxLayout;
    file = new QLabel;
    file->setObjectName(QStringLiteral("NishFileName"));
    state = new QLabel;
    row->addWidget(file);
    row->addStretch();
    row->addWidget(state);
    body->addLayout(row);
  };
  switchBox(tr("2  Metroid Prime Remastered (Switch)"),
            tr(".nsp or .xci. Import builds the Remastered models, rooms, effects, HUD and text (mod "
               "remastered-models). A long import: many minutes on every CPU core."),
            m_remasteredPick, m_remasteredImport, m_remasteredFile, m_remasteredState);
  switchBox(tr("3  Metroid Dread (Switch)"),
            tr(".nsp or .xci. Import builds Samus's Dread suits: the body, the VR body, the arm cannon and the Morph "
               "Ball (mod dread-samus). A few minutes."),
            m_dreadPick, m_dreadImport, m_dreadFile, m_dreadState);

  // The console's keys, only when they are not where the game looks by itself.
  layout->addWidget(FileBox(tr("Switch keys (prod.keys), if needed"),
                            tr("Both Switch imports decrypt with your own console's prod.keys. Nothing to do here when "
                               "it is already in %1.")
                                .arg(QDir::toNativeSeparators(QFileInfo(DefaultKeysFile()).absolutePath())),
                            head, body));
  m_keysPick = new QPushButton(tr("Select..."));
  StyleGameButton(m_keysPick);
  head->addWidget(m_keysPick);
  m_keysFile = new QLabel;
  m_keysFile->setWordWrap(true);
  body->addWidget(m_keysFile);

  m_importStatus = new QLabel;
  m_importStatus->setObjectName(QStringLiteral("PrimedGunMuted"));
  m_importStatus->setWordWrap(true);
  m_importStatus->setVisible(false);
  layout->addWidget(m_importStatus);

  layout->addSpacing(8);
  layout->addWidget(m_ctx.Section(tr("Play")));
  // All logging (port_settings.ini logging=): off for the smoothest play, on to troubleshoot. While the game runs the
  // change is written within kLiveSaveMs and the game applies it at once.
  m_ctx.Check(layout, tr("Logging (turn on to troubleshoot; off = no background log writing)"), "logging",
              tr("Every log line the game writes: the [vr] / [helm] lines, the renderer's, and the log file "
                 "metroid_prime_port.log in the user folder. Off: none of it is formatted or written, for the "
                 "smoothest play. Changing it while the game runs applies at once (game builds from 2026-11-27 "
                 "22:06 on; older ones at the next start)."));
  m_playButton = new QPushButton(tr("Play"));
  m_stopButton = new QPushButton(tr("Stop"));
  m_optionsButton = new QPushButton(tr("Game Options..."));
  StyleGameButton(m_playButton, true);
  StyleGameButton(m_stopButton);
  StyleGameButton(m_optionsButton);
  layout->addWidget(m_playButton);
  layout->addWidget(m_stopButton);
  m_runStatus = new QLabel;
  m_runStatus->setObjectName(QStringLiteral("PrimedGunMuted"));
  m_runStatus->setWordWrap(true);
  layout->addWidget(m_runStatus);
  layout->addWidget(m_optionsButton);

  layout->addSpacing(10);
  layout->addWidget(m_ctx.Section(tr("Memory Card")));
  m_transferButton = new QPushButton(tr("Transfer PrimedGun Memory Card / Settings"));
  StyleGameButton(m_transferButton);
  layout->addWidget(m_transferButton);
  layout->addSpacing(12);
  layout->addStretch();

  auto* art = new QLabel;
  art->setAlignment(Qt::AlignLeft | Qt::AlignBottom);
  art->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  const QPixmap samus(QStringLiteral(":/samus.png"));
  if (!samus.isNull()) {
    const QPixmap scaled = samus.scaled(208, 126, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    art->setPixmap(scaled);
    art->setFixedHeight(scaled.height());
  }
  layout->addWidget(art, 0, Qt::AlignLeft | Qt::AlignBottom);

  connect(notesButton, &QPushButton::clicked, this, [this] { ShowSetupNotes(); });
  connect(m_selectButton, &QPushButton::clicked, this, [this] { SelectGame(); });
  connect(m_playButton, &QPushButton::clicked, this, [this] { Play(); });
  connect(m_stopButton, &QPushButton::clicked, this, [this] { Stop(); });
  connect(m_optionsButton, &QPushButton::clicked, this, [this] { ShowGameOptions(); });
  connect(m_transferButton, &QPushButton::clicked, this, [this] { TransferOldSave(); });
  connect(m_remasteredPick, &QPushButton::clicked, this, [this] { PickSwitchFile(SwitchFile::Remastered); });
  connect(m_dreadPick, &QPushButton::clicked, this, [this] { PickSwitchFile(SwitchFile::Dread); });
  connect(m_keysPick, &QPushButton::clicked, this, [this] { PickSwitchFile(SwitchFile::Keys); });
  connect(m_remasteredImport, &QPushButton::clicked, this, [this] { StartImport(SwitchFile::Remastered); });
  connect(m_dreadImport, &QPushButton::clicked, this, [this] { StartImport(SwitchFile::Dread); });
}

void LauncherWindow::BuildFooter(QVBoxLayout* layout) {
  auto* line = new QFrame;
  line->setFrameShape(QFrame::HLine);
  layout->addWidget(line);
  auto* footer = new QHBoxLayout;
  m_resetAllButton = new QPushButton(tr("Reset All"));
  m_saveButton = new QPushButton(tr("Save Settings"));
  m_footerStatus = new QLabel;
  m_footerStatus->setObjectName(QStringLiteral("PrimedGunMuted"));
  // Never wider than the room the credit leaves it.
  m_footerStatus->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
  auto* credit = new QLabel(tr("By Nobbie, iChris4 and Nishirasu   Primoid VR v%1 | PrimedGun v%2")
                                .arg(QLatin1String(kPrimoidVrVersion), LauncherVersion()));
  credit->setObjectName(QStringLiteral("PrimedGunMuted"));
  footer->addWidget(m_resetAllButton);
  footer->addWidget(m_saveButton);
  footer->addWidget(m_footerStatus, 1);
  footer->addWidget(credit);
  layout->addLayout(footer);

  connect(m_resetAllButton, &QPushButton::clicked, this, [this] {
    if (QMessageBox::question(this, tr("Reset All"),
                              tr("Reset every PrimedGun setting to its default? Use Save Settings "
                                 "afterwards to keep the reset.")) != QMessageBox::Yes) {
      return;
    }
    m_model.ResetAll();
    m_ctx.RefreshAll();
    OnEdited();
  });
  connect(m_saveButton, &QPushButton::clicked, this, [this] { SaveSettings(); });
}

// --- settings file -------------------------------------------------------

void LauncherWindow::LoadSettings() {
  PortSettingsFile file;
  if (!file.Load(ToPath(m_paths.settingsFile))) {
    QMessageBox::warning(this, tr("PrimedGun"),
                         tr("Could not read the settings file:\n%1")
                             .arg(QDir::toNativeSeparators(m_paths.settingsFile)));
  }
  m_model.Load(file);
  m_lastSettingsText = file.Text();
  m_changedOnDisk = false;
  m_ctx.RefreshAll();
  UpdateFooter();
}

bool LauncherWindow::SaveSettings() {
  if (!m_model.Dirty()) {
    return true;
  }
  // Read again: only the launcher's changed keys are written, over whatever the
  // game left in the file.
  PortSettingsFile file;
  std::string error;
  if (!file.Load(ToPath(m_paths.settingsFile))) {
    error = "cannot read the settings file";
  } else {
    m_model.ApplyChanges(file);
    if (file.Save(ToPath(m_paths.settingsFile), error)) {
      m_lastSettingsText = file.Text();
      m_model.MarkSaved();
      m_changedOnDisk = false;
      WatchSettingsFile();
      UpdateFooter();
      return true;
    }
  }
  QMessageBox::critical(this, tr("Save Settings"),
                        tr("Could not write %1:\n%2")
                            .arg(QDir::toNativeSeparators(m_paths.settingsFile),
                                 QString::fromStdString(error)));
  return false;
}

void LauncherWindow::SaveKeyNow(std::string_view key) {
  PortSettingsFile file;
  std::string error;
  if (!file.Load(ToPath(m_paths.settingsFile))) {
    error = "cannot read the settings file";
  } else {
    file.Set(std::string(key), m_model.Value(key));
    if (key == "vr_cannon_texture_slot" && m_game != nullptr) {
      // The running game reloads the user pack when this line changes
      // (platform/debug_ui.cpp ApplyChangedSetting), also for the same slot.
      file.Set("cannon_textures_applied", std::to_string(QDateTime::currentMSecsSinceEpoch()));
    }
    if (file.Save(ToPath(m_paths.settingsFile), error)) {
      m_lastSettingsText = file.Text();
      m_model.MarkSaved(key);
      WatchSettingsFile();
      UpdateFooter();
      return;
    }
  }
  QMessageBox::critical(this, tr("Save Settings"),
                        tr("Could not write %1:\n%2")
                            .arg(QDir::toNativeSeparators(m_paths.settingsFile),
                                 QString::fromStdString(error)));
}

void LauncherWindow::WatchSettingsFile() {
  // A save replaces the file (temporary file + rename), which ends a watch on
  // it, so the watch is renewed after every change. Keep watching the folder
  // too, so subsequent replacements cannot fall between file watches.
  if (!m_watcher->files().isEmpty()) {
    m_watcher->removePaths(m_watcher->files());
  }
  if (QFileInfo::exists(m_paths.settingsFile)) {
    m_watcher->addPath(m_paths.settingsFile);
  }
  if (m_watcher->directories().isEmpty() && QFileInfo::exists(m_paths.userFolder)) {
    m_watcher->addPath(m_paths.userFolder);
  }
}

void LauncherWindow::OnSettingsFileChanged() {
  WatchSettingsFile();
  PortSettingsFile file;
  if (!file.Load(ToPath(m_paths.settingsFile)) || file.Text() == m_lastSettingsText) {
    return;
  }
  if (m_game != nullptr) {
    // The game saved what was changed in play (F1, the headset's menu).
    RefreshFromFile();
    return;
  }
  if (m_model.Dirty()) {
    m_changedOnDisk = true;
    UpdateFooter();
    return;
  }
  LoadSettings();
}

void LauncherWindow::RefreshFromFile() {
  PortSettingsFile file;
  if (!file.Load(ToPath(m_paths.settingsFile))) {
    return;
  }
  m_model.Refresh(file);
  m_lastSettingsText = file.Text();
  m_changedOnDisk = false;
  m_ctx.RefreshAll();
  UpdateFooter();
}

void LauncherWindow::OnEdited() {
  UpdateFooter();
  if (m_game != nullptr && !m_liveSaveTimer->isActive()) {
    m_liveSaveTimer->start();
  }
}

void LauncherWindow::UpdateFooter() {
  // While the game runs, edits are written within kLiveSaveMs, so there is
  // nothing to report.
  QString status;
  QString tooltip;
  if (m_game == nullptr && m_model.Dirty()) {
    status = m_changedOnDisk ? tr("Unsaved; changed on disk") : tr("Unsaved changes");
    if (m_changedOnDisk) {
      tooltip = tr("port_settings.ini changed on disk since it was read. Save Settings writes only "
                   "the settings you changed and keeps the rest.");
    }
  }
  m_footerStatus->setText(status);
  m_footerStatus->setToolTip(tooltip);
}

// --- Setup tab -------------------------------------------------------------

QString LauncherWindow::SelectedDisc() const {
  return m_ini.value(QStringLiteral("selected_disc")).toString();
}

void LauncherWindow::SetSelectedDisc(const QString& path) {
  if (path.isEmpty()) {
    m_ini.remove(QStringLiteral("selected_disc"));
  } else {
    m_ini.setValue(QStringLiteral("selected_disc"), path);
  }
  m_ini.sync();
  UpdateSelectedGame();
}

void LauncherWindow::UpdateSelectedGame() {
  const QString path = SelectedDisc();
  const DiscInfo info = path.isEmpty() ? DiscInfo{} : ProbeDisc(ToPath(path));
  const QString name = QFileInfo(path).fileName();
  QString selected;
  if (!path.isEmpty()) {
    // The game's PAL support is experimental, and its log says so too.
    selected = info.check == DiscCheck::Ok && info.Pal()
                   ? tr("Selected: %1 (PAL, experimental)").arg(name)
                   : tr("Selected: %1").arg(name);
  }
  SetTone(m_selectedGame, path.isEmpty() ? QStringLiteral("PrimedGunMuted") : QStringLiteral("NishFileName"));
  m_selectedGame->setText(path.isEmpty() ? tr("No disc chosen yet.") : selected);
  m_selectedGame->setToolTip(QDir::toNativeSeparators(path));
  const QString warning = DiscWarning(path, info);
  m_discWarning->setText(warning);
  m_discWarning->setVisible(!warning.isEmpty());
  SetRunning(m_game != nullptr);
}

void LauncherWindow::SelectGame() {
  const QString start = m_ini.value(QStringLiteral("last_dir"), QFileInfo(SelectedDisc()).absolutePath()).toString();
  const QString path = QFileDialog::getOpenFileName(
      this, tr("Select a File"), start,
      tr("Metroid Prime disc images (*.iso *.gcm *.nkit *.rvz *.ciso *.wbfs);;All Files (*)"));
  if (path.isEmpty()) {
    return;
  }
  m_ini.setValue(QStringLiteral("last_dir"), QFileInfo(path).absolutePath());
  SetSelectedDisc(path);
}

void LauncherWindow::ShowGameOptions() {
  const QString path = SelectedDisc();
  QMenu menu(this);
  menu.addAction(tr("Open Containing Folder"), this,
                 [path] { OpenFolder(QFileInfo(path).absolutePath()); });
  menu.addAction(tr("Open User Folder"), this, [this] { OpenFolder(m_paths.userFolder); });
  menu.addAction(tr("Open Memory Card Folder"), this,
                 [this] { OpenFolder(CardFolderFor(m_paths, IsPalDisc(SelectedDisc()))); });
  menu.addSeparator();
  menu.addAction(tr("Forget Selected Game"), this, [this] { SetSelectedDisc({}); });
  menu.exec(m_optionsButton->mapToGlobal(QPoint(0, m_optionsButton->height())));
}

void LauncherWindow::ShowSetupNotes() {
  QDialog dialog(this);
  dialog.setWindowTitle(tr("Setup Notes"));
  dialog.setModal(true);
  dialog.resize(680, 500);
  dialog.setMinimumSize(520, 360);
  dialog.setStyleSheet(Style::kPage);

  auto* layout = new QVBoxLayout(&dialog);
  layout->setContentsMargins(16, 14, 16, 14);
  layout->setSpacing(12);
  auto* title = new QLabel(tr("Setup Notes"), &dialog);
  title->setObjectName(QStringLiteral("PrimedGunSection"));
  layout->addWidget(title);

  auto* scroll = new QScrollArea(&dialog);
  scroll->setWidgetResizable(true);
  auto* content = new QWidget(scroll);
  auto* contentLayout = new QVBoxLayout(content);
  contentLayout->setContentsMargins(14, 12, 14, 12);
  auto* notes = new QLabel(
      tr(R"(<ul style="margin: 0; padding-left: 22px;">
<li>Select your Metroid Prime USA 1.00/1.01/1.02 or PAL (experimental) disc image (ISO, NKit ISO, RVZ or CISO), then press Play.</li>
<li>Our mods are made from your own copies: select your Metroid Prime Remastered and Metroid Dread .nsp or .xci and press Import beside each (the disc must be selected first). Both read your console's prod.keys: select it under Switch keys unless it is already in your user folder's .switch folder. Each import's log is primedgun_import.log in the user folder.</li>
<li>Nish's VR settings holds every VR mod option. Each change is saved to vr_hand_tune.txt at once, and a running game picks it up within half a second.</li>
<li>Check the Layout tab for controller bindings.</li>
<li>To bring over your PrimedGun saves and settings, use Transfer PrimedGun Memory Card / Settings on this tab. Select your game first: a PAL disc uses the EUR card.</li>
<li>Save states do not carry over from PrimedGun on Dolphin. Make sure to save normally before you transfer.</li>
<li>Once in game, tap the left controller's menu button to set your height (hold it for a second for the VR menu).</li>
<li>Settings changed here while the game runs apply in game at once (Enable VR waits for the next start). Changes made in game with F1 or the headset's menu show here too.</li>
<li>Use Save Settings after changing PrimedGun options; Play saves them too.</li>
</ul>)"),
      content);
  notes->setTextFormat(Qt::RichText);
  notes->setTextInteractionFlags(Qt::TextSelectableByMouse);
  notes->setWordWrap(true);
  notes->setAlignment(Qt::AlignLeft | Qt::AlignTop);
  contentLayout->addWidget(notes);
  contentLayout->addStretch();
  scroll->setWidget(content);
  layout->addWidget(scroll, 1);

  auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
  connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
  layout->addWidget(buttons);
  dialog.exec();
}

void LauncherWindow::TransferOldSave() {
  const QString title = tr("Transfer Old Memory Card");
  if (m_game != nullptr) {
    QMessageBox::warning(this, title, tr("Stop the game before transferring a memory card save."));
    return;
  }

  // The card of the selected disc's region, the one the game mounts for it. A
  // PAL disc's game reads only GM8P saves on the EUR card, so they come from
  // Dolphin's EUR card (GC/EUR/Card A, MemoryCardA.EUR.raw). PortGci copies
  // only the game code set here, and FindDolphinCard looks in that region's
  // folders. USA when no disc is selected.
  const bool pal = IsPalDisc(SelectedDisc());
  const char* const region = pal ? "EUR" : "USA";
  const QString discRegion = pal ? QStringLiteral("PAL") : QStringLiteral("USA");
  PortGci::SetGameCode(pal ? "GM8P" : "GM8E");

  QMessageBox prompt(this);
  prompt.setWindowTitle(title);
  prompt.setText(tr("Transfer old save game."));
  prompt.setInformativeText(
      tr("PrimedGun will search nearby old PrimedGun folders and transfer your save and PrimedGun "
         "settings to this install. Choose Folder picks the old PrimedGun folder yourself. Save "
         "states are not transferred."));
  QPushButton* transfer = prompt.addButton(tr("Transfer"), QMessageBox::AcceptRole);
  QPushButton* choose = prompt.addButton(tr("Choose Folder..."), QMessageBox::ActionRole);
  prompt.addButton(QMessageBox::Cancel);
  prompt.exec();

  OldCard card;
  if (prompt.clickedButton() == choose) {
    const QString folder = QFileDialog::getExistingDirectory(
        this, tr("Select your old PrimedGun folder"), m_paths.exeFolder);
    if (folder.isEmpty()) {
      return;
    }
    card = FindOldCardUnder(ToPath(folder), region);
    if (!card.Found()) {
      QMessageBox::critical(
          this, title, tr("No memory card for a %1 disc was found in that folder.").arg(discRegion));
      return;
    }
  } else if (prompt.clickedButton() == transfer) {
    card = FindNearbyOldCard(ToPath(m_paths.exeFolder), region);
    if (!card.Found()) {
      const PortGci::DolphinCard dolphin = PortGci::FindDolphinCard();
      if (dolphin.Found()) {
        const std::filesystem::path found =
            !dolphin.rawImage.empty() ? dolphin.rawImage : dolphin.gciFolder;
        const auto answer = QMessageBox::question(
            this, title,
            tr("No old PrimedGun folder was found near this install. Dolphin's own memory card "
               "was found at:\n%1\n\nTransfer that one?")
                .arg(QDir::toNativeSeparators(FromPath(found))));
        if (answer != QMessageBox::Yes) {
          return;
        }
        card.path = found;
        card.isFolder = dolphin.rawImage.empty();
      } else {
        QMessageBox::critical(
            this, title,
            tr("Could not find an old memory card for a %1 disc near this PrimedGun install.\n\n"
               "Place the new version near your old PrimedGun folder, or use Choose Folder to "
               "pick it.")
                .arg(discRegion));
        return;
      }
    }
  } else {
    return;
  }

  const QString cardFolder = CardFolderFor(m_paths, pal);
  const std::filesystem::path destination = ToPath(cardFolder);
  PortGci::Report report;
  if (card.isFolder) {
    report = PortGci::ImportFolder(card.path, destination);
  } else {
    const QString scratch = QDir::tempPath() + QStringLiteral("/primedgun_card_import");
    QDir().mkpath(scratch);
    report = PortGci::ImportFile(card.path, destination, ToPath(scratch));
  }
  const QString summary = QString::fromStdString(report.Summary("Transferred"));
  if (report.copied == 0) {
    QMessageBox::critical(this, title,
                          tr("No Metroid Prime save was transferred from:\n%1\n\n%2")
                              .arg(QDir::toNativeSeparators(FromPath(card.path)), summary));
    return;
  }

  const OldSettings old = ReadOldSettings(card.UserFolder());
  for (const auto& [key, value] : old.values) {
    if (key != "vr_cannon_texture_slot") {
      m_model.Set(key, value);
    }
  }
  for (const auto& [key, value] : old.values) {
    if (key == "vr_cannon_texture_slot") {
      // The slot is applied as files, so it is recorded at once.
      const int slot = std::atoi(value.c_str());
      std::string error;
      if (Cannon::ApplySlot(m_paths.cannon, slot, error)) {
        m_model.Set(key, value);
        SaveKeyNow(key);
      }
    }
  }
  m_ctx.RefreshAll();
  UpdateFooter();
  const QString oldGame = QString::fromStdString(old.gamePath);
  // The old launcher's disc only when its region's card is the one just filled:
  // a PAL disc would mount the EUR card, without these saves.
  if (SelectedDisc().isEmpty() && !oldGame.isEmpty() && QFileInfo::exists(oldGame) &&
      IsPalDisc(oldGame) == pal) {
    SetSelectedDisc(oldGame);
  }

  QString message = tr("Old memory card transferred from:\n%1\nto:\n%2\n\n%3")
                        .arg(QDir::toNativeSeparators(FromPath(card.path)),
                             QDir::toNativeSeparators(cardFolder), summary);
  if (!old.source.empty()) {
    message += tr("\n\nPrimedGun settings transferred from:\n%1\nUse Save Settings to keep them.")
                   .arg(QDir::toNativeSeparators(FromPath(old.source)));
  } else {
    message += tr("\n\nNo old PrimedGun settings were found next to that memory card.");
  }
  QMessageBox::information(this, title, message);
}

// --- the Switch files and their imports (Primoid VR) ---------

QString LauncherWindow::StoredFile(SwitchFile which) const {
  switch (which) {
  case SwitchFile::Remastered:
    return m_ini.value(QStringLiteral("remastered_image")).toString();
  case SwitchFile::Dread:
    return m_ini.value(QStringLiteral("dread_image")).toString();
  case SwitchFile::Keys:
    return m_ini.value(QStringLiteral("switch_keys")).toString();
  }
  return {};
}

void LauncherWindow::PickSwitchFile(SwitchFile which) {
  const QString current = StoredFile(which);
  const QString start = !current.isEmpty() ? QFileInfo(current).absolutePath()
                                           : m_ini.value(QStringLiteral("last_switch_dir"),
                                                         m_ini.value(QStringLiteral("last_dir"))).toString();
  QString title;
  QString filter;
  const char* key = nullptr;
  switch (which) {
  case SwitchFile::Remastered:
    title = tr("Select Metroid Prime Remastered");
    filter = tr("Switch game images (*.nsp *.xci);;All Files (*)");
    key = "remastered_image";
    break;
  case SwitchFile::Dread:
    title = tr("Select Metroid Dread");
    filter = tr("Switch game images (*.nsp *.xci);;All Files (*)");
    key = "dread_image";
    break;
  case SwitchFile::Keys:
    title = tr("Select your console's prod.keys");
    filter = tr("Key files (*.keys);;All Files (*)");
    key = "switch_keys";
    break;
  }
  const QString path = QFileDialog::getOpenFileName(this, title, start, filter);
  if (path.isEmpty()) {
    return;
  }
  m_ini.setValue(QString::fromLatin1(key), path);
  m_ini.setValue(QStringLiteral("last_switch_dir"), QFileInfo(path).absolutePath());
  m_ini.sync();
  UpdateGameFiles();
}

// Where the game keeps its mods: MP_MODS (the release's .cmd sets it), else <user>/mods (platform/port_mods.cpp).
QString LauncherWindow::ModsFolder() const {
  const QString env = qEnvironmentVariable("MP_MODS");
  return env.isEmpty() ? QDir(m_paths.userFolder).filePath(QStringLiteral("mods")) : env;
}

// Where the game looks for the keys by itself: <home>/.switch/prod.keys, home = HOME, else USERPROFILE
// (PortRemastered::DefaultKeysPath, port_env.h HomeFolder).
QString LauncherWindow::DefaultKeysFile() const {
  QString home = qEnvironmentVariable("HOME");
  if (home.isEmpty()) {
    home = qEnvironmentVariable("USERPROFILE");
  }
  return QDir(home).filePath(QStringLiteral(".switch/prod.keys"));
}

QString LauncherWindow::KeysFile() const {
  const QString chosen = StoredFile(SwitchFile::Keys);
  if (!chosen.isEmpty() && QFileInfo::exists(chosen)) {
    return chosen;
  }
  const QString fallback = DefaultKeysFile();
  return QFileInfo::exists(fallback) ? fallback : QString();
}

void LauncherWindow::UpdateGameFiles() {
  if (m_remasteredFile == nullptr) {
    return;  // the Setup tab is not built yet
  }
  const bool idle = m_game == nullptr && m_import == nullptr;
  const bool haveGame = QFileInfo::exists(m_paths.gameExe);
  const bool haveDisc = !SelectedDisc().isEmpty();
  const bool haveKeys = !KeysFile().isEmpty();
  const auto show = [&](SwitchFile which, QLabel* file, QLabel* state, QPushButton* pick, QPushButton* import,
                        const QString& mod) {
    const QString path = StoredFile(which);
    const bool found = !path.isEmpty() && QFileInfo::exists(path);
    if (path.isEmpty()) {
      file->setText(tr("Not chosen yet."));
      SetTone(file, QStringLiteral("PrimedGunMuted"));
    } else {
      file->setText(found ? QFileInfo(path).fileName() : tr("File not found: %1").arg(QFileInfo(path).fileName()));
      SetTone(file, found ? QStringLiteral("NishFileName") : QStringLiteral("PrimedGunBad"));
    }
    file->setToolTip(QDir::toNativeSeparators(path));
    const QString folder = QDir(ModsFolder()).filePath(mod);
    const bool installed = QFileInfo(folder).isDir();
    state->setText(installed ? tr("Imported") : tr("Not imported yet"));
    SetTone(state, installed ? QStringLiteral("PrimedGunGood") : QStringLiteral("PrimedGunMuted"));
    state->setToolTip(QDir::toNativeSeparators(folder));
    pick->setEnabled(idle);
    import->setEnabled(idle && haveGame && haveDisc && found && haveKeys);
    import->setText(installed ? tr("Import again") : tr("Import"));
    QString why;
    if (!haveDisc) {
      why = tr("Select your Metroid Prime disc first: the import reads the original models from it.");
    } else if (!found) {
      why = tr("Select the game's .nsp or .xci first.");
    } else if (!haveKeys) {
      why = tr("Needs your console's prod.keys (Switch keys, below).");
    } else if (!idle) {
      why = tr("Waits while the game or another import runs.");
    }
    import->setToolTip(why);
  };
  show(SwitchFile::Remastered, m_remasteredFile, m_remasteredState, m_remasteredPick, m_remasteredImport,
       QStringLiteral("remastered-models"));
  show(SwitchFile::Dread, m_dreadFile, m_dreadState, m_dreadPick, m_dreadImport, QStringLiteral("dread-samus"));

  const QString chosen = StoredFile(SwitchFile::Keys);
  if (!chosen.isEmpty() && QFileInfo::exists(chosen)) {
    m_keysFile->setText(tr("Using %1").arg(QDir::toNativeSeparators(chosen)));
    SetTone(m_keysFile, QStringLiteral("NishFileName"));
  } else if (QFileInfo::exists(DefaultKeysFile())) {
    m_keysFile->setText(tr("Found at %1: nothing to do.").arg(QDir::toNativeSeparators(DefaultKeysFile())));
    SetTone(m_keysFile, QStringLiteral("PrimedGunGood"));
  } else {
    m_keysFile->setText(!chosen.isEmpty() ? tr("File not found: %1").arg(QDir::toNativeSeparators(chosen))
                                          : tr("Not found: select your prod.keys to import the Switch games."));
    SetTone(m_keysFile, QStringLiteral("PrimedGunBad"));
  }
  m_keysPick->setEnabled(idle);
}

void LauncherWindow::StartImport(SwitchFile which) {
  if (m_game != nullptr || m_import != nullptr) {
    return;
  }
  const bool dread = which == SwitchFile::Dread;
  const QString name = dread ? tr("Metroid Dread") : tr("Prime Remastered");
  const QString title = tr("Import %1").arg(name);
  const QString disc = SelectedDisc();
  const QString image = StoredFile(which);
  const QString keys = KeysFile();
  if (disc.isEmpty() || image.isEmpty() || !QFileInfo::exists(image) || keys.isEmpty()) {
    UpdateGameFiles();
    return;
  }
  const QString mod = dread ? QStringLiteral("dread-samus") : QStringLiteral("remastered-models");
  const QString folder = QDir(ModsFolder()).filePath(mod);
  QString question = dread ? tr("Make Samus's Dread suits from your copy of Metroid Dread?")
                           : tr("Make the Prime Remastered mod from your copy? This import takes many minutes and "
                                "uses every CPU core.");
  if (QFileInfo(folder).isDir()) {
    question += QStringLiteral("\n\n") +
                tr("It is already imported:\n%1\nImporting again replaces it at the end of the import.")
                    .arg(QDir::toNativeSeparators(folder));
    if (!dread) {
      question += QStringLiteral(" ") + tr("Parts that have not changed are reused, so a second import is quicker.");
    }
  }
  if (QMessageBox::question(this, title, question) != QMessageBox::Yes) {
    return;
  }

  m_importName = name;
  m_importLogPath = QDir(m_paths.userFolder).filePath(QStringLiteral("primedgun_import.log"));
  QFile log(m_importLogPath);
  if (log.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
    log.write(QStringLiteral("%1  %2 import\n  image: %3\n  disc:  %4\n  keys:  %5\n  mods:  %6\n\n")
                  .arg(QDateTime::currentDateTime().toString(Qt::ISODate), name, QDir::toNativeSeparators(image),
                       QDir::toNativeSeparators(disc), QDir::toNativeSeparators(keys),
                       QDir::toNativeSeparators(ModsFolder()))
                  .toUtf8());
  }

  m_import = new QProcess(this);
  m_import->setProgram(m_paths.gameExe);
  // platform/main.cpp: --import-remastered <image> [key file] / --import-dread-samus <image> [key file]; the disc
  // comes from MP_DISC. The import's lines go to stdout.
  m_import->setArguments({dread ? QStringLiteral("--import-dread-samus") : QStringLiteral("--import-remastered"),
                          QDir::toNativeSeparators(image), QDir::toNativeSeparators(keys)});
  m_import->setWorkingDirectory(m_paths.exeFolder);
  QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
  env.insert(QStringLiteral("MP_DISC"), QDir::toNativeSeparators(disc));
  m_import->setProcessEnvironment(env);
  m_import->setProcessChannelMode(QProcess::MergedChannels);
#if defined(Q_OS_WIN)
  m_import->setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* args) {
    constexpr unsigned long kCreateNoWindow = 0x08000000;
    args->flags |= kCreateNoWindow;
  });
#endif
  connect(m_import, &QProcess::readyReadStandardOutput, this, [this] {
    if (m_import == nullptr) {
      return;
    }
    const QByteArray data = m_import->readAllStandardOutput();
    QFile log(m_importLogPath);
    if (log.open(QIODevice::Append)) {
      log.write(data);
    }
    const QStringList lines = QString::fromUtf8(data).split(QRegularExpression(QStringLiteral("[\r\n]+")),
                                                           Qt::SkipEmptyParts);
    if (!lines.isEmpty()) {
      m_importStatus->setText(tr("%1 import: %2").arg(m_importName, lines.last().trimmed()));
    }
  });
  connect(m_import, &QProcess::finished, this,
          [this](int exitCode, QProcess::ExitStatus status) { OnImportFinished(exitCode, status); });
  connect(m_import, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
    if (error != QProcess::FailedToStart || m_import == nullptr) {
      return;
    }
    const QString reason = m_import->errorString();
    m_import->deleteLater();
    m_import = nullptr;
    m_importStatus->setText(tr("The %1 import could not be started: %2").arg(m_importName, reason));
    SetTone(m_importStatus, QStringLiteral("PrimedGunBad"));
    SetRunning(m_game != nullptr);
  });
  m_importStatus->setText(tr("%1 import: starting...").arg(name));
  SetTone(m_importStatus, QStringLiteral("PrimedGunMuted"));
  m_importStatus->setVisible(true);
  m_import->start();
  SetRunning(false);
}

void LauncherWindow::OnImportFinished(int exitCode, QProcess::ExitStatus status) {
  if (m_import == nullptr) {
    return;
  }
  const QByteArray rest = m_import->readAllStandardOutput();
  if (!rest.isEmpty()) {
    QFile log(m_importLogPath);
    if (log.open(QIODevice::Append)) {
      log.write(rest);
    }
  }
  m_import->deleteLater();
  m_import = nullptr;
  const bool ok = status == QProcess::NormalExit && exitCode == 0;
  m_importStatus->setText(ok ? tr("%1 import done and installed.").arg(m_importName)
                             : tr("The %1 import failed (exit code %2). Its log: %3")
                                   .arg(m_importName)
                                   .arg(exitCode)
                                   .arg(QDir::toNativeSeparators(m_importLogPath)));
  SetTone(m_importStatus, ok ? QStringLiteral("PrimedGunGood") : QStringLiteral("PrimedGunBad"));
  SetRunning(m_game != nullptr);
  if (!ok) {
    QMessageBox box(this);
    box.setIcon(QMessageBox::Warning);
    box.setWindowTitle(tr("Import %1").arg(m_importName));
    box.setText(tr("The %1 import did not finish.").arg(m_importName));
    box.setInformativeText(tr("Its log says why (a wrong file, keys that do not match, or a game version the "
                              "import does not know)."));
    QPushButton* openLog = box.addButton(tr("Open Log"), QMessageBox::ActionRole);
    box.addButton(QMessageBox::Close);
    box.exec();
    if (box.clickedButton() == openLog) {
      OpenFile(m_importLogPath);
    }
  }
}

// --- the game --------------------------------------------------------------

void LauncherWindow::OpenPortOptions() {
  if (m_game == nullptr) {
    Play(true);
    return;
  }
  if (!SaveSettings()) {
    return;
  }
  QSaveFile request(QDir(m_paths.userFolder).filePath(QStringLiteral("open_options.request")));
  if (!request.open(QIODevice::WriteOnly) || request.write("open\n") != 5 || !request.commit()) {
    QMessageBox::warning(this, tr("Port Options"), tr("Could not ask the running game to open its options."));
  }
}

void LauncherWindow::Play(bool optionsOnly) {
  const QString disc = SelectedDisc();
  if (m_game != nullptr || (!optionsOnly && disc.isEmpty())) {
    return;
  }
  if (!QFileInfo::exists(m_paths.gameExe)) {
    QMessageBox::critical(this, tr("Play"),
                          tr("The game was not found:\n%1")
                              .arg(QDir::toNativeSeparators(m_paths.gameExe)));
    return;
  }
  if (!SaveSettings()) {
    return;
  }

  m_game = new QProcess(this);
  m_game->setProgram(m_paths.gameExe);
  // The first argument that is not an option is the disc (platform/main.cpp
  // ResolveDiscPath); Qt quotes it, and SDL reads the wide command line.
  m_game->setArguments(optionsOnly ? QStringList{QStringLiteral("--options")}
                                   : QStringList{QDir::toNativeSeparators(disc)});
  m_game->setWorkingDirectory(m_paths.exeFolder);
  // The game logs to stderr all along; a file needs no reader.
  m_game->setProcessChannelMode(QProcess::MergedChannels);
  m_game->setStandardOutputFile(m_paths.lastRunLog, QIODevice::Truncate);
#if defined(Q_OS_WIN)
  // metroid_prime_port.exe is a console program: without this, a console
  // window would open beside the game.
  m_game->setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* args) {
    constexpr unsigned long kCreateNoWindow = 0x08000000;
    args->flags |= kCreateNoWindow;
  });
#endif
  connect(m_game, &QProcess::finished, this,
          [this](int exitCode, QProcess::ExitStatus status) { OnGameFinished(exitCode, status); });
  connect(m_game, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
    if (error != QProcess::FailedToStart || m_game == nullptr) {
      return;
    }
    const QString reason = m_game->errorString();
    m_game->deleteLater();
    m_game = nullptr;
    UpdateMusicPause();
    SetRunning(false);
    QMessageBox::critical(this, tr("Play"), tr("The game could not be started:\n%1").arg(reason));
  });
  m_stopRequested = false;
  m_forceStopOffered = false;
  m_game->start();
  UpdateMusicPause();  // no launcher music over the game (m_game is set)
  SetRunning(true);
  if (optionsOnly) {
    m_runStatus->setText(tr("Port options open. Close the options window before pressing Play."));
  }
}

void LauncherWindow::Stop() {
  if (m_game == nullptr) {
    return;
  }
  if (m_forceStopOffered) {
    m_game->kill();
    return;
  }
  // WM_CLOSE to the game's window: the game quits through its normal exit and
  // saves its settings on the way.
  m_stopRequested = true;
  m_game->terminate();
  m_runStatus->setText(tr("Stopping..."));
  m_forceStopTimer->start(kForceStopDelayMs);
}

void LauncherWindow::OnGameFinished(int exitCode, QProcess::ExitStatus status) {
  m_forceStopTimer->stop();
  if (m_game != nullptr) {
    m_game->deleteLater();
    m_game = nullptr;
  }
  const bool stopped = m_stopRequested;
  m_stopRequested = false;
  m_forceStopOffered = false;
  m_stopButton->setText(tr("Stop"));
  // An edit not written yet stays an unsaved change.
  m_liveSaveTimer->stop();
  UpdateMusicPause();  // the game is gone: the music comes back (unless muted or another game still runs)
  SetRunning(false);
  // The game rewrote port_settings.ini as it closed, with anything the F1
  // overlay changed.
  RefreshFromFile();

  if (m_closeAfterStop) {
    close();
    return;
  }
  if (!stopped && (status == QProcess::CrashExit || exitCode != 0)) {
    QMessageBox box(this);
    box.setIcon(QMessageBox::Warning);
    box.setWindowTitle(tr("PrimedGun"));
    box.setText(status == QProcess::CrashExit ? tr("The game stopped unexpectedly.")
                                              : tr("The game exited with code %1.").arg(exitCode));
    box.setInformativeText(tr("The log of this run explains why."));
    QPushButton* openLog = box.addButton(tr("Open Log"), QMessageBox::ActionRole);
    box.addButton(QMessageBox::Close);
    box.exec();
    if (box.clickedButton() == openLog) {
      OpenFile(NewestLog(m_paths));
    }
  }
}

void LauncherWindow::SetRunning(bool running) {
  const bool haveDisc = !SelectedDisc().isEmpty();
  const bool haveGame = QFileInfo::exists(m_paths.gameExe);
  // An import has the disc open and writes into the mods folder: no game, and no other disc, until it ends.
  const bool importing = m_import != nullptr;
  m_selectButton->setEnabled(!running && !importing);
  m_playButton->setEnabled(!running && !importing && haveDisc && haveGame);
  m_stopButton->setEnabled(running);
  m_optionsButton->setEnabled(haveDisc);
  // The game has the memory card open.
  m_transferButton->setEnabled(!running);
  if (running) {
    if (!m_stopRequested) {
      m_runStatus->setObjectName(QStringLiteral("PrimedGunGood"));
      m_runStatus->setText(tr("Running. Settings you change apply in game at once."));
    }
  } else if (!haveGame) {
    m_runStatus->setObjectName(QStringLiteral("PrimedGunBad"));
    m_runStatus->setText(tr("%1 was not found next to the launcher.").arg(QFileInfo(m_paths.gameExe).fileName()));
  } else {
    m_runStatus->setObjectName(QStringLiteral("PrimedGunMuted"));
    m_runStatus->setText(QString());
  }
  // A new object name only restyles once the widget is polished again.
  m_runStatus->style()->unpolish(m_runStatus);
  m_runStatus->style()->polish(m_runStatus);
  m_runStatus->setVisible(!m_runStatus->text().isEmpty());
  UpdateFooter();
  UpdateGameFiles();
}

void LauncherWindow::closeEvent(QCloseEvent* event) {
  if (m_import != nullptr) {
    QMessageBox box(this);
    box.setWindowTitle(tr("PrimedGun"));
    box.setText(tr("The %1 import is still running.").arg(m_importName));
    box.setInformativeText(tr("Stop it and close? An import replaces the installed mod only at its very end, so "
                              "stopping it before then keeps the mods you have; import again later."));
    QPushButton* stop = box.addButton(tr("Stop and Close"), QMessageBox::DestructiveRole);
    box.addButton(QMessageBox::Cancel);
    box.exec();
    if (box.clickedButton() != stop) {
      event->ignore();
      return;
    }
    m_import->disconnect(this);
    m_import->kill();
    m_import->waitForFinished(5000);
  }
  if (m_game != nullptr) {
    // QProcess would kill the game with the window; stop it properly instead.
    QMessageBox box(this);
    box.setWindowTitle(tr("PrimedGun"));
    box.setText(tr("The game is running. Stop it and close?"));
    QPushButton* stop = box.addButton(tr("Stop and Close"), QMessageBox::AcceptRole);
    box.addButton(QMessageBox::Cancel);
    box.exec();
    if (box.clickedButton() == stop) {
      m_closeAfterStop = true;
      Stop();
    }
    event->ignore();
    return;
  }
  if (m_model.Dirty()) {
    const auto answer = QMessageBox::question(
        this, tr("PrimedGun"), tr("Save your changed settings before closing?"),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    if (answer == QMessageBox::Cancel || (answer == QMessageBox::Save && !SaveSettings())) {
      event->ignore();
      return;
    }
  }
  m_ini.setValue(QStringLiteral("geometry"), saveGeometry());
  m_ini.sync();
  event->accept();
}

} // namespace PrimedGunLauncher

// The music player and miniaudio (launcher_music.h). Last in this file on purpose: miniaudio includes <windows.h>.
#include "launcher_music_impl.inc"
