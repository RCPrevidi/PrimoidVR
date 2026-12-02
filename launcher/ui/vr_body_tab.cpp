// SPDX-License-Identifier: GPL-3.0-or-later
//
// Primoid VR: the "Nish's VR settings" tab. Every key of <user>/vr_hand_tune.txt the game parses (the
// table nish_vr_keys.inc, generated from the game source by agents/pcvr/scripts/primedgun/launcher/gen_nish_vr_keys.py),
// in sections with a jump list and a search box, plus any key the file holds that the table does not know yet ("New /
// other"), so options added after this build still show.
//
// The file is the game's live tune file and other tools write it too (the game's sessions append new keys while it
// runs, people edit it by hand). So nothing here keeps a copy to write back: each change re-reads the file, replaces
// only the changed key's line (or appends it) and saves, every comment and every other line kept as found. The file is
// watched, and an outside change refreshes the controls. A label in the muted colour = the key is not in the file and
// the game uses its default; changing it adds the line.
//
// (The file keeps the name of the VR Body tab it replaced so the launcher's CMake source list did not change: a change
// there re-runs the configure step, which rebuilds the whole game.)

#include "tabs.h"

#include "style.h"
#include "tab_context.h"
#include "widgets.h"

#include <QAbstractButton>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSlider>
#include <QStandardItemModel>
#include <QStyle>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <vector>

namespace PrimedGunLauncher {
namespace {

struct TuneKeyInfo {
  int section;
  const char* key;
  const char* label;
  char kind;  // 'b' bool, 'f' number, 'i' whole number, 'p' 0..1 shown as percent, 'c' choice, 't' text
  double min;
  double max;
  double step;
  bool hasDefault;
  double def;
  const char* defText;   // the default of a choice key, as written to the file
  const char* choices;   // "value=text|value=text"
  const char* sourceTip; // the comment beside the setting in the game source
};

#include "nish_vr_keys.inc"

constexpr int kSectionCount = int(std::size(kTuneSections));
constexpr int kOtherSection = kSectionCount - 1;
// Edits are written this long after the last one, so a dragged slider writes a few times a second, not every pixel.
constexpr int kWriteDelayMs = 120;

QString U8(const char* text) { return QString::fromUtf8(text); }

// vr_hand_tune.txt as lines: `key=value`, `#` comments. The game reads it top to bottom, so the last line of a key is
// the one it uses, and the one rewritten here.
class TuneFile {
public:
  explicit TuneFile(QString path) : m_path(std::move(path)) { Load(); }

  const QString& Path() const { return m_path; }
  const QString& Text() const { return m_text; }
  bool Exists() const { return m_exists; }

  void Load() {
    m_lines.clear();
    m_text.clear();
    m_trailingNewline = true;
    QFile file(m_path);
    m_exists = file.open(QIODevice::ReadOnly);
    if (!m_exists) {
      return;
    }
    m_text = QString::fromUtf8(file.readAll());
    m_crlf = m_text.contains(QStringLiteral("\r\n"));
    QString body = m_text;
    body.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    m_trailingNewline = body.endsWith(QLatin1Char('\n'));
    if (m_trailingNewline) {
      body.chop(1);
    }
    if (!body.isEmpty()) {
      m_lines = body.split(QLatin1Char('\n'));
    }
  }

  bool Has(const QString& key) const { return LineOf(key) >= 0; }
  QString Value(const QString& key) const {
    const int at = LineOf(key);
    return at >= 0 ? ValueText(m_lines[at]) : QString();
  }

  // Every key in the file, in file order, once each.
  QStringList Keys() const {
    QStringList keys;
    std::set<QString> seen;
    for (const QString& line : m_lines) {
      const QString key = KeyText(line);
      if (!key.isEmpty() && seen.insert(key).second) {
        keys.append(key);
      }
    }
    return keys;
  }

  // The file's own explanation of a key: the comment block above the run of key lines it belongs to, cut down to the
  // lines that name the key (and the indented lines continuing them) when the block covers several keys.
  QString Comment(const QString& key) const {
    int at = LineOf(key);
    if (at < 0) {
      return {};
    }
    int i = at - 1;
    while (i >= 0 && !KeyText(m_lines[i]).isEmpty()) {
      --i;
    }
    QStringList block;
    while (i >= 0 && m_lines[i].trimmed().startsWith(QLatin1Char('#'))) {
      block.prepend(m_lines[i].trimmed());
      --i;
    }
    if (block.isEmpty()) {
      return {};
    }
    const QRegularExpression word(QStringLiteral("(?<![A-Za-z0-9_])%1(?![A-Za-z0-9_])")
                                      .arg(QRegularExpression::escape(key)));
    QStringList picked;
    if (block.size() <= 12) {
      picked = block;  // short: whole, so no sentence starts in the middle
    }
    bool continuing = false;
    for (const QString& line : picked.isEmpty() ? block : QStringList{}) {
      const bool continuation = line.startsWith(QStringLiteral("#  "));
      if (line.contains(word)) {
        picked.append(line);
        continuing = true;
      } else if (continuing && continuation) {
        picked.append(line);
      } else {
        continuing = false;
      }
    }
    if (picked.isEmpty()) {
      picked = block.size() <= 14 ? block : block.mid(0, 8) + QStringList{QStringLiteral("# ...")};
    }
    for (QString& line : picked) {
      line.remove(QRegularExpression(QStringLiteral("^#\\s?")));
    }
    return picked.join(QLatin1Char('\n'));
  }

  // Re-reads the file, then sets each key's line (appending keys it lacks) and saves. Lines anybody added since the
  // last read stay, because nothing is written from an older copy.
  bool Apply(const std::map<QString, QString>& changes, QString* error) {
    Load();
    for (const auto& [key, value] : changes) {
      const QString text = key + QLatin1Char('=') + value;
      const int at = LineOf(key);
      if (at >= 0) {
        m_lines[at] = text;
      } else {
        m_lines.append(text);
      }
    }
    QString text = m_lines.join(QLatin1Char('\n'));
    if (m_trailingNewline || m_lines.isEmpty()) {
      text += QLatin1Char('\n');
    }
    if (m_crlf) {
      text.replace(QStringLiteral("\n"), QStringLiteral("\r\n"));
    }
    QSaveFile file(m_path);
    if (!file.open(QIODevice::WriteOnly)) {
      *error = file.errorString();
      return false;
    }
    file.write(text.toUtf8());
    if (!file.commit()) {
      *error = file.errorString();
      return false;
    }
    m_text = text;
    m_exists = true;
    return true;
  }

private:
  static QString KeyText(const QString& line) {
    const QString t = line.trimmed();
    if (t.isEmpty() || t.startsWith(QLatin1Char('#'))) {
      return {};
    }
    const int eq = t.indexOf(QLatin1Char('='));
    return eq > 0 ? t.left(eq).trimmed() : QString();
  }
  static QString ValueText(const QString& line) {
    const int eq = line.indexOf(QLatin1Char('='));
    return eq >= 0 ? line.mid(eq + 1).trimmed() : QString();
  }
  int LineOf(const QString& key) const {
    for (int i = int(m_lines.size()) - 1; i >= 0; --i) {
      if (KeyText(m_lines[i]) == key) {
        return i;
      }
    }
    return -1;
  }

  QString m_path;
  QString m_text;
  QStringList m_lines;
  bool m_exists = false;
  bool m_crlf = false;
  bool m_trailingNewline = true;
};

int DecimalsOf(const QString& text) {
  const int dot = text.indexOf(QLatin1Char('.'));
  if (dot < 0) {
    return 0;
  }
  int end = int(text.size());
  while (end > dot + 1 && !text[end - 1].isDigit()) {
    --end;
  }
  return std::min(4, end - dot - 1);
}

int DecimalsOfStep(double step) {
  if (step >= 1.0) {
    return 0;
  }
  return std::clamp(int(std::ceil(-std::log10(step) - 1e-9)), 0, 4);
}

QString NumberText(double value, int decimals, bool whole) {
  if (whole) {
    return QString::number(qRound64(value));
  }
  QString text = QString::number(value, 'f', decimals);
  if (text.contains(QLatin1Char('.'))) {
    while (text.endsWith(QLatin1Char('0'))) {
      text.chop(1);
    }
    if (text.endsWith(QLatin1Char('.'))) {
      text.chop(1);
    }
  }
  if (text == QStringLiteral("-0")) {
    text = QStringLiteral("0");
  }
  return text;
}

// A slider, the exact number and a reset button. The slider covers the table's range and widens itself to take in a
// value outside it; the number box takes any value (the game ignores the ones it refuses).
class NumberControl : public QWidget {
public:
  // `scale`: the file's value x scale is shown (100 = a 0..1 fraction shown as percent); min / max / step are in the
  // shown units.
  NumberControl(double min, double max, double step, bool whole, std::function<void(const QString&)> onChange,
                double scale = 1.0)
      : m_min(min), m_max(max), m_step(step > 0.0 ? step : 0.01), m_whole(whole), m_onChange(std::move(onChange)),
        m_scale(scale > 0.0 ? scale : 1.0), m_scaleDigits(int(std::lround(std::log10(m_scale)))) {
    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(6);
    m_slider = new QSlider(Qt::Horizontal, this);
    m_spin = new QDoubleSpinBox(this);
    m_spin->setButtonSymbols(QAbstractSpinBox::NoButtons);
    m_spin->setFixedWidth(84);
    m_spin->setRange(-1.0e7, 1.0e7);
    m_spin->setKeyboardTracking(false);
    m_slider->installEventFilter(WheelBlocker::Instance());
    m_spin->installEventFilter(WheelBlocker::Instance());
    row->addWidget(m_slider, 1);
    row->addWidget(m_spin, 0);
    SetDecimals(whole ? 0 : DecimalsOfStep(m_step));
    UpdateSliderRange();

    connect(m_slider, &QSlider::valueChanged, this, [this](int ticks) {
      const double value = ticks * m_step;
      {
        const QSignalBlocker block(m_spin);
        m_spin->setValue(value);
      }
      m_onChange(NumberText(value / m_scale, m_spin->decimals() + m_scaleDigits, m_whole));
    });
    connect(m_spin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double value) {
      EnsureRange(value);
      {
        const QSignalBlocker block(m_slider);
        m_slider->setValue(int(std::lround(value / m_step)));
      }
      m_onChange(NumberText(value / m_scale, m_spin->decimals() + m_scaleDigits, m_whole));
    });
  }

  // Shows the file's text as it is (as many decimals as it has), without reporting an edit.
  void Show(const QString& text, double fallback) {
    bool ok = false;
    double value = text.toDouble(&ok);
    if (!ok) {
      value = fallback;
    }
    value *= m_scale;
    SetDecimals(m_whole ? 0 : std::max(DecimalsOfStep(m_step), ok ? DecimalsOf(text) - m_scaleDigits : 0));
    EnsureRange(value);
    const QSignalBlocker blockSpin(m_spin);
    const QSignalBlocker blockSlider(m_slider);
    m_spin->setValue(value);
    m_slider->setValue(int(std::lround(value / m_step)));
  }

private:
  void SetDecimals(int decimals) {
    if (m_spin->decimals() != decimals) {
      const QSignalBlocker block(m_spin);
      m_spin->setDecimals(decimals);
    }
  }
  void EnsureRange(double value) {
    if (value >= m_min && value <= m_max) {
      return;
    }
    m_min = std::min(m_min, value);
    m_max = std::max(m_max, value);
    UpdateSliderRange();
  }
  void UpdateSliderRange() {
    const QSignalBlocker block(m_slider);
    m_slider->setRange(int(std::lround(m_min / m_step)), int(std::lround(m_max / m_step)));
  }

  double m_min;
  double m_max;
  double m_step;
  bool m_whole;
  std::function<void(const QString&)> m_onChange;
  double m_scale;
  int m_scaleDigits;
  QSlider* m_slider = nullptr;
  QDoubleSpinBox* m_spin = nullptr;
};

struct Row {
  QWidget* widget = nullptr;
  QLabel* label = nullptr;          // muted while the key is not in the file (null for a check box row)
  QCheckBox* check = nullptr;
  int section = 0;
  QString key;                      // empty for a row that is not a tune key (the suit drop-down)
  QString title;
  QString search;                   // lower case: label, key, section, source tip
  const TuneKeyInfo* info = nullptr;
  QPushButton* reset = nullptr;     // back to Nishirasu's default (my_defaults file), else the game's
  std::function<void()> refresh;
};

// Two values the same, as numbers when both are ("0.40" = "0.4"), else as text.
bool SameValue(const QString& a, const QString& b) {
  bool okA = false;
  bool okB = false;
  const double x = a.toDouble(&okA);
  const double y = b.toDouble(&okB);
  if (okA && okB) {
    return std::abs(x - y) <= 1e-9 * std::max(1.0, std::abs(x));
  }
  return a.trimmed() == b.trimmed();
}

class NishVrTab : public QObject {
public:
  NishVrTab(TabContext& ctx, QTabWidget* tabs)
      : QObject(tabs), m_ctx(ctx), m_tune(ctx.paths.userFolder + QStringLiteral("/vr_hand_tune.txt")),
        m_mine(ctx.paths.userFolder + QStringLiteral("/vr_hand_tune.my_defaults.txt")) {
    for (const TuneKeyInfo& info : kTuneKeys) {
      m_known.insert(U8(info.key));
    }
    Build(tabs);
    m_writeTimer = new QTimer(this);
    m_writeTimer->setSingleShot(true);
    m_writeTimer->setInterval(kWriteDelayMs);
    connect(m_writeTimer, &QTimer::timeout, this, [this] { Flush(); });
    m_reloadTimer = new QTimer(this);
    m_reloadTimer->setSingleShot(true);
    m_reloadTimer->setInterval(250);
    connect(m_reloadTimer, &QTimer::timeout, this, [this] { ReloadFromDisk(false); });
    m_watcher = new QFileSystemWatcher(this);
    connect(m_watcher, &QFileSystemWatcher::fileChanged, this, [this] { m_reloadTimer->start(); });
    connect(m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_reloadTimer->start(); });
    Watch();
    m_lastText = m_tune.Text();
    RefreshAll();
  }

  // An edit still waiting for its write (the window closed within kWriteDelayMs) is written now, file only: the
  // widgets may already be gone.
  ~NishVrTab() override {
    if (!m_pending.empty()) {
      QString error;
      m_tune.Apply(m_pending, &error);
    }
  }

private:
  void Build(QTabWidget* tabs) {
    auto* page = new QWidget(tabs);
    auto* pageLayout = new QVBoxLayout(page);
    pageLayout->setContentsMargins(10, 8, 10, 8);
    pageLayout->setSpacing(6);

    auto* top = new QHBoxLayout;
    m_search = new QLineEdit(page);
    m_search->setPlaceholderText(QObject::tr("Search settings (name, key or what it does)..."));
    m_search->setClearButtonEnabled(true);
    auto* reload = new QPushButton(QObject::tr("Reload"), page);
    auto* open = new QPushButton(QObject::tr("Open the file"), page);
    reload->setToolTip(QObject::tr("Read vr_hand_tune.txt again (it is also watched, so this is rarely needed)."));
    open->setToolTip(QDir::toNativeSeparators(m_tune.Path()));
    top->addWidget(m_search, 1);
    top->addWidget(reload);
    top->addWidget(open);
    pageLayout->addLayout(top);

    m_status = new QLabel(page);
    m_status->setObjectName(QStringLiteral("PrimedGunMuted"));
    m_status->setWordWrap(true);
    pageLayout->addWidget(m_status);

    auto* body = new QHBoxLayout;
    body->setSpacing(8);
    m_jump = new QListWidget(page);
    m_jump->setFixedWidth(236);
    m_jump->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_jump->setObjectName(QStringLiteral("NishJump"));
    body->addWidget(m_jump);

    m_scroll = new QScrollArea(page);
    m_scroll->setWidgetResizable(true);
    auto* content = new QWidget(m_scroll);
    m_content = new QVBoxLayout(content);
    m_content->setContentsMargins(12, 8, 12, 12);
    m_content->setSpacing(6);
    m_scroll->setWidget(content);
    body->addWidget(m_scroll, 1);
    pageLayout->addLayout(body, 1);

    auto* note = new QLabel(QObject::tr("Saved to vr_hand_tune.txt as you change them; the game picks changes up "
                                        "within half a second. Hover a setting for what it does (from the file's own "
                                        "notes) and its key. Dimmed names are not in your file yet: the game uses "
                                        "its default until you change them. A lit ↺ = changed since your "
                                        "defaults (vr_hand_tune.my_defaults.txt); it puts your value back."),
                            content);
    note->setWordWrap(true);
    note->setObjectName(QStringLiteral("PrimedGunMuted"));
    m_content->addWidget(note);

    for (int s = 0; s < kSectionCount; ++s) {
      auto* header = new QLabel(U8(kTuneSections[s]), content);
      header->setObjectName(QStringLiteral("PrimedGunSection"));
      header->setProperty("nishHeader", true);
      auto* box = new QWidget(content);
      auto* boxLayout = new QVBoxLayout(box);
      boxLayout->setContentsMargins(0, 0, 0, 6);
      boxLayout->setSpacing(4);
      m_content->addWidget(header);
      m_content->addWidget(box);
      m_headers.push_back(header);
      m_boxes.push_back(boxLayout);
      m_jump->addItem(U8(kTuneSections[s]));
      if (U8(kTuneSections[s]) == QStringLiteral("VR body")) {
        AddSuitRow(s, boxLayout);
      } else if (U8(kTuneSections[s]) == QStringLiteral("Helmet")) {
        AddHelmetRow(s, boxLayout);
      }
    }
    m_content->addStretch(1);

    for (const TuneKeyInfo& info : kTuneKeys) {
      // helm and helm_model are the helmet selector's (AddHelmetRow), not rows of their own.
      if (std::strcmp(info.key, "helm") == 0 || std::strcmp(info.key, "helm_model") == 0) {
        continue;
      }
      AddRow(info.section, U8(info.key), U8(info.label), &info);
    }
    AddUnknownKeys();

    connect(m_jump, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
      const int s = m_jump->row(item);
      if (s >= 0 && s < int(m_headers.size())) {
        m_scrolling = true;
        m_scroll->verticalScrollBar()->setValue(m_headers[s]->y() - 4);
        m_scrolling = false;
      }
    });
    connect(m_scroll->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int y) {
      if (m_scrolling) {
        return;
      }
      int current = -1;
      for (int s = 0; s < int(m_headers.size()); ++s) {
        if (m_headers[s]->isVisible() && m_headers[s]->y() <= y + 24) {
          current = s;
        }
      }
      if (current >= 0) {
        const QSignalBlocker block(m_jump);
        m_jump->setCurrentRow(current);
      }
    });
    connect(m_search, &QLineEdit::textChanged, this, [this](const QString& text) { Filter(text); });
    connect(reload, &QPushButton::clicked, this, [this] { ReloadFromDisk(true); });
    connect(open, &QPushButton::clicked, this, [this] { OpenFile(m_tune.Path()); });

    tabs->addTab(page, QObject::tr("Nish's VR settings"));
  }

  // port_settings.ini's dread_suit_override (saved with the footer's Save Settings, like the other tabs).
  void AddSuitRow(int section, QVBoxLayout* layout) {
    auto* holder = new QWidget;
    auto* holderLayout = new QVBoxLayout(holder);
    holderLayout->setContentsMargins(0, 0, 0, 4);
    QComboBox* suit = m_ctx.Combo(holderLayout, QObject::tr("Samus suit override"), "dread_suit_override",
                                  {{QObject::tr("Off (Power and Varia swapped)"), QStringLiteral("auto")},
                                   {QObject::tr("Off (as imported)"), QStringLiteral("imported")},
                                   {QObject::tr("Dread Power Suit"), QStringLiteral("power")},
                                   {QObject::tr("Dread Varia Suit"), QStringLiteral("varia")},
                                   {QObject::tr("Dread Gravity Suit"), QStringLiteral("gravity")},
                                   {QObject::tr("Dread Metroid Suit"), QStringLiteral("metroid")},
                                   {QObject::tr("Prime Remastered (not rigged yet)"), QStringLiteral("prime_remastered")},
                                   {QObject::tr("Fusion (not rigged yet)"), QStringLiteral("fusion")}});
    suit->setToolTip(QObject::tr("The Dread suit model Samus wears in every suit: body, VR body, first-person "
                                 "cannon, Morph Ball and pause screen. Off swaps Power and Varia (Dread's Power body "
                                 "fits the VR body best; Varia is the suit worn longest). Needs the Dread import. Kept "
                                 "in port_settings.ini (key dread_suit_override): use Save Settings, or Play."));
    if (auto* items = qobject_cast<QStandardItemModel*>(suit->model())) {
      for (int i = 0; i < suit->count(); ++i) {
        const QString value = suit->itemData(i).toString();
        if (value == QStringLiteral("prime_remastered") || value == QStringLiteral("fusion")) {
          items->item(i)->setEnabled(false);  // placeholders until those models are rigged
        }
      }
    }
    layout->addWidget(holder);
    Row row;
    row.widget = holder;
    row.section = section;
    row.title = QObject::tr("Samus suit override");
    row.search = QStringLiteral("samus suit override dread_suit_override dread power varia gravity metroid vr body");
    row.refresh = [] {};
    m_rows.push_back(row);
  }

  // The helmet selector (Nishirasu 2026-11-27): one choice of OFF / helmet 1 / 2 / 3 as check boxes. OFF = helm=0: no
  // helmet is drawn, so the game's own visor HUD, frame and radar come back (port_vr_helmet.cpp Draw returns before
  // anything, HudShown() stays false). A helmet = helm=1 + helm_model=N; OFF leaves helm_model as it was, so turning
  // the helmet back on brings the same one. A helmet whose folder is missing next to the game cannot be picked.
  void AddHelmetRow(int section, QVBoxLayout* layout) {
    // The name on its own line above the boxes: beside them the row would be wider than the page.
    auto* holder = new QWidget;
    auto* rows = new QVBoxLayout(holder);
    rows->setContentsMargins(0, 0, 0, 4);
    rows->setSpacing(4);
    auto* label = new QLabel(QObject::tr("Helmet (one of these)"), holder);
    rows->addWidget(label);
    auto* line = new QHBoxLayout;
    line->setContentsMargins(0, 0, 0, 0);
    line->setSpacing(18);
    rows->addLayout(line);
    auto* group = new QButtonGroup(holder);
    group->setExclusive(true);
    const QString helmet = QDir(m_ctx.paths.exeFolder).filePath(QStringLiteral("helmet"));
    struct Option {
      int id;
      QString text;
      QString what;
      QString folder;
    };
    const Option options[] = {
        {0, QObject::tr("OFF"), QObject::tr("No helmet: the game's own visor HUD, helmet frame and radar come back, "
                                            "projected as in the original VR port (helm=0)."),
         QString()},
        {1, QObject::tr("Helmet 1"), QObject::tr("The first helmet"), helmet},
        {2, QObject::tr("Helmet 2"), QObject::tr("v2, detailed interior"), helmet + QStringLiteral("/v2")},
        {3, QObject::tr("Helmet 3"), QObject::tr("v3, the Dread shape"), helmet + QStringLiteral("/v3")},
    };
    for (const Option& option : options) {
      auto* box = new QCheckBox(option.text, holder);
      if (option.id == 0) {
        box->setToolTip(option.what);
      } else if (!QFileInfo(option.folder).isDir()) {
        box->setEnabled(false);
        box->setToolTip(QObject::tr("%1. Not installed: %2")
                            .arg(option.what, QDir::toNativeSeparators(option.folder)));
      } else {
        box->setToolTip(QObject::tr("%1 (helm=1, helm_model=%2; %3)")
                            .arg(option.what)
                            .arg(option.id)
                            .arg(QDir::toNativeSeparators(option.folder)));
      }
      group->addButton(box, option.id);
      line->addWidget(box);
    }
    line->addStretch(1);
    // idToggled, not idClicked: the keyboard and screen readers toggle without a click. Only the box turning on
    // writes; refresh blocks the group's signals.
    connect(group, &QButtonGroup::idToggled, this, [this](int id, bool checked) {
      if (!checked) {
        return;
      }
      if (id == 0) {
        Queue(QStringLiteral("helm"), QStringLiteral("0"));
      } else {
        Queue(QStringLiteral("helm"), QStringLiteral("1"));
        Queue(QStringLiteral("helm_model"), QString::number(id));
      }
    });
    layout->addWidget(holder);

    Row row;
    row.widget = holder;
    row.label = label;
    row.section = section;
    row.key = QStringLiteral("helm_model");  // its tooltip and dimming follow the model line
    row.title = QObject::tr("Helmet");
    row.search = QStringLiteral("helmet helm helm_model off hud visor projection model v2 v3 dread");
    row.refresh = [this, group] {
      const bool on = !m_tune.Has(QStringLiteral("helm")) || m_tune.Value(QStringLiteral("helm")).toDouble() != 0.0;
      const int model = m_tune.Has(QStringLiteral("helm_model"))
                            ? int(std::lround(m_tune.Value(QStringLiteral("helm_model")).toDouble()))
                            : 1;
      const QSignalBlocker block(group);
      if (QAbstractButton* button = group->button(on ? model : 0)) {
        button->setChecked(true);
      } else if (QAbstractButton* checked = group->checkedButton()) {
        // A model this build has no box for: none ticked.
        group->setExclusive(false);
        checked->setChecked(false);
        group->setExclusive(true);
      }
    };
    m_rows.push_back(row);
  }

  void AddUnknownKeys() {
    for (const QString& key : m_tune.Keys()) {
      if (m_known.insert(key).second) {
        AddRow(kOtherSection, key, key, nullptr);
      }
    }
    UpdateJumpCounts();
  }

  void AddRow(int section, const QString& key, const QString& title, const TuneKeyInfo* info) {
    Row row;
    row.section = section;
    row.key = key;
    row.title = title;
    row.info = info;
    row.search = (title + QLatin1Char(' ') + key + QLatin1Char(' ') + U8(kTuneSections[section]) + QLatin1Char(' ') +
                  (info ? U8(info->sourceTip) : QString()))
                     .toLower();
    // An unknown key: a number row when the file holds a number, a text row otherwise.
    char kind = info ? info->kind : 'f';
    if (info == nullptr) {
      bool numeric = false;
      m_tune.Value(key).toDouble(&numeric);
      kind = numeric ? 'f' : 't';
    }
    const QString k = key;
    auto write = [this, k](const QString& value) { Queue(k, value); };

    auto* widget = new QWidget;
    auto* line = new QHBoxLayout(widget);
    line->setContentsMargins(0, 0, 0, 0);
    line->setSpacing(8);
    auto* reset = new QPushButton(QStringLiteral("↺"), widget);
    reset->setFixedWidth(28);
    reset->setObjectName(QStringLiteral("NishReset"));
    row.reset = reset;
    // The value is looked up at the click: the defaults file can be replaced while the launcher is open.
    connect(reset, &QPushButton::clicked, this, [this, k, info] {
      const QString value = DefaultFor(k, info);
      if (value.isEmpty()) {
        return;
      }
      Queue(k, value);
      Flush();
      RefreshAll();
    });

    if (kind == 'b') {
      auto* box = new QCheckBox(title, widget);
      row.check = box;
      line->addWidget(box, 1);
      connect(box, &QCheckBox::toggled, this, [write](bool on) { write(on ? QStringLiteral("1") : QStringLiteral("0")); });
      const double fallback = info && info->hasDefault ? info->def : 0.0;
      row.refresh = [this, box, k, fallback] {
        const QString value = m_tune.Value(k);
        bool ok = false;
        const double number = value.toDouble(&ok);
        const QSignalBlocker block(box);
        box->setChecked(m_tune.Has(k) ? (ok ? number != 0.0 : value != QStringLiteral("0")) : fallback != 0.0);
      };
    } else {
      auto* label = new QLabel(title, widget);
      label->setFixedWidth(250);
      label->setWordWrap(true);
      row.label = label;
      line->addWidget(label, 0);
      if (kind == 'c') {
        auto* combo = new QComboBox(widget);
        combo->installEventFilter(WheelBlocker::Instance());
        // Not as wide as its longest item (that would widen the whole page): it shrinks, eliding the text.
        combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        combo->setMinimumContentsLength(14);
        for (const QString& pair : U8(info->choices).split(QLatin1Char('|'))) {
          const int eq = pair.indexOf(QLatin1Char('='));
          combo->addItem(pair.mid(eq + 1), pair.left(eq));
        }
        line->addWidget(combo, 1);
        connect(combo, qOverload<int>(&QComboBox::currentIndexChanged), this,
                [write, combo](int) { write(combo->currentData().toString()); });
        const QString fallback = info->defText ? U8(info->defText) : QString();
        row.refresh = [this, combo, k, fallback] {
          QString value = m_tune.Has(k) ? m_tune.Value(k) : fallback;
          int at = combo->findData(value);
          if (at < 0) {
            // A number written as 1.0, or a value this build has no name for.
            bool ok = false;
            const double number = value.toDouble(&ok);
            if (ok) {
              at = combo->findData(NumberText(number, 4, false));
            }
          }
          const QSignalBlocker block(combo);
          if (at < 0 && !value.isEmpty()) {
            combo->addItem(QObject::tr("%1 (from the file)").arg(value), value);
            at = combo->count() - 1;
          }
          combo->setCurrentIndex(at);
        };
      } else if (kind == 't') {
        auto* edit = new QLineEdit(widget);
        line->addWidget(edit, 1);
        connect(edit, &QLineEdit::editingFinished, this, [write, edit] { write(edit->text().trimmed()); });
        row.refresh = [this, edit, k] {
          if (!edit->hasFocus()) {
            const QSignalBlocker block(edit);
            edit->setText(m_tune.Value(k));
          }
        };
      } else {
        double min = info ? info->min : 0.0;
        double max = info ? info->max : 1.0;
        double step = info ? info->step : 0.01;
        if (info == nullptr) {
          const double v = m_tune.Value(key).toDouble();
          max = std::max(1.0, std::abs(v) * 4.0);
          min = v < 0.0 ? -max : 0.0;
          step = std::abs(v) >= 10.0 ? 1.0 : 0.01;
        }
        // 'p': the file's 0..1 fraction shown as percent (wall_ricochet 0.2 = 20).
        const double scale = kind == 'p' ? 100.0 : 1.0;
        auto* control = new NumberControl(min * scale, max * scale, step * scale, kind == 'i', write, scale);
        line->addWidget(control, 1);
        const double fallback = info && info->hasDefault ? info->def : 0.0;
        row.refresh = [this, control, k, fallback] { control->Show(m_tune.Value(k), fallback); };
      }
    }
    line->addWidget(reset, 0);
    row.widget = widget;
    m_boxes[section]->addWidget(widget);
    m_rows.push_back(row);
  }

  void Queue(const QString& key, const QString& value) {
    m_pending[key] = value;
    m_writeTimer->start();
  }

  void Flush() {
    m_writeTimer->stop();
    if (m_pending.empty()) {
      return;
    }
    QString error;
    const auto changes = std::move(m_pending);
    m_pending.clear();
    if (m_tune.Apply(changes, &error)) {
      m_lastText = m_tune.Text();
      QStringList names;
      for (const auto& [key, value] : changes) {
        names.append(key + QLatin1Char('=') + value);
      }
      SetStatus(QObject::tr("Saved %1  (%2)")
                    .arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss")), names.join(QStringLiteral(", "))),
                false);
      for (const Row& row : m_rows) {
        if (changes.count(row.key) != 0) {
          UpdateDimmed(row);
          UpdateTooltip(row);  // also lights its ↺ when the value now differs from the default
        }
      }
    } else {
      SetStatus(QObject::tr("Could not write %1: %2").arg(QDir::toNativeSeparators(m_tune.Path()), error), true);
    }
    Watch();
  }

  // An outside change (the game's sessions, a text editor), or the Reload button.
  void ReloadFromDisk(bool always) {
    Watch();
    Flush();
    m_tune.Load();
    const QString mineBefore = m_mine.Text();
    m_mine.Load();
    if (!always && m_tune.Text() == m_lastText && m_mine.Text() == mineBefore) {
      return;
    }
    m_lastText = m_tune.Text();
    const size_t before = m_rows.size();
    AddUnknownKeys();
    RefreshAll();
    Filter(m_search->text());
    SetStatus(m_rows.size() > before
                  ? QObject::tr("vr_hand_tune.txt changed on disk: reloaded, %1 new key(s) under New / other.")
                        .arg(m_rows.size() - before)
                  : QObject::tr("vr_hand_tune.txt changed on disk: reloaded."),
              false);
  }

  void Watch() {
    if (!m_watcher->files().isEmpty()) {
      m_watcher->removePaths(m_watcher->files());
    }
    if (QFileInfo::exists(m_tune.Path())) {
      m_watcher->addPath(m_tune.Path());
    }
    const QString folder = QFileInfo(m_tune.Path()).absolutePath();
    if (m_watcher->directories().isEmpty() && QFileInfo::exists(folder)) {
      m_watcher->addPath(folder);
    }
  }

  void RefreshAll() {
    if (!m_tune.Exists()) {
      SetStatus(QObject::tr("No vr_hand_tune.txt in %1 yet: every setting shows the game's default, and the first "
                            "change creates the file.")
                    .arg(QDir::toNativeSeparators(m_ctx.paths.userFolder)),
                false);
    }
    for (const Row& row : m_rows) {
      row.refresh();
      UpdateDimmed(row);
      UpdateTooltip(row);
    }
  }

  void UpdateDimmed(const Row& row) {
    if (row.key.isEmpty()) {
      return;
    }
    const bool inFile = m_tune.Has(row.key);
    QWidget* target = row.label ? static_cast<QWidget*>(row.label) : static_cast<QWidget*>(row.check);
    if (target != nullptr && target->property("nishDim").toBool() == inFile) {
      target->setProperty("nishDim", !inFile);
      target->style()->unpolish(target);
      target->style()->polish(target);
    }
  }

  void UpdateTooltip(const Row& row) {
    if (row.key.isEmpty()) {
      return;
    }
    QString tip = QStringLiteral("<b>%1</b><br><span style='color:%2'>%3</span>")
                      .arg(row.title.toHtmlEscaped(), Style::kCyan, row.key.toHtmlEscaped());
    if (m_tune.Has(row.key)) {
      tip += QObject::tr(" = %1").arg(m_tune.Value(row.key).toHtmlEscaped());
    } else {
      tip += QObject::tr(" (not in your file: the game uses its default)");
    }
    bool mine = false;
    const QString def = DefaultFor(row.key, row.info, &mine);
    if (!def.isEmpty()) {
      tip += mine ? QObject::tr("<br>Your default: %1").arg(def.toHtmlEscaped())
                  : QObject::tr("<br>Game's default: %1 (not in your defaults file)").arg(def.toHtmlEscaped());
    }
    if (row.reset != nullptr) {
      // Greyed when the value already is the default: a lit button = changed since your defaults.
      const QString current = m_tune.Has(row.key) ? m_tune.Value(row.key) : CodeDefault(row.info);
      row.reset->setVisible(!def.isEmpty());
      row.reset->setEnabled(!def.isEmpty() && !SameValue(current, def));
      row.reset->setToolTip(mine ? QObject::tr("Back to your default: %1").arg(def)
                                 : QObject::tr("Back to the game's default: %1 (not in your defaults file)").arg(def));
    }
    QString notes = m_tune.Comment(row.key);
    if (notes.isEmpty() && row.info != nullptr) {
      notes = U8(row.info->sourceTip);
    }
    if (!notes.isEmpty()) {
      tip += QStringLiteral("<br><br><span style='white-space:pre-wrap'>%1</span>").arg(notes.toHtmlEscaped());
    }
    row.widget->setToolTip(tip);
  }

  // The game's own default of a key, as written to the file; empty when the table has none.
  static QString CodeDefault(const TuneKeyInfo* info) {
    if (info == nullptr) {
      return {};
    }
    if (info->defText != nullptr) {
      return U8(info->defText);
    }
    return info->hasDefault ? NumberText(info->def, 4, info->kind == 'i' || info->kind == 'b') : QString();
  }

  // What ↺ restores: Nishirasu's value in vr_hand_tune.my_defaults.txt (a snapshot of his tuned file, renewed only when
  // he says so, 2026-11-27), else the game's default for a key his snapshot does not have yet. Empty: no reset.
  QString DefaultFor(const QString& key, const TuneKeyInfo* info, bool* mine = nullptr) const {
    if (m_mine.Has(key)) {
      if (mine != nullptr) {
        *mine = true;
      }
      return m_mine.Value(key);
    }
    if (mine != nullptr) {
      *mine = false;
    }
    return CodeDefault(info);
  }

  void Filter(const QString& text) {
    const QStringList words = text.toLower().split(QLatin1Char(' '), Qt::SkipEmptyParts);
    std::vector<int> shown(kSectionCount, 0);
    for (const Row& row : m_rows) {
      bool match = true;
      for (const QString& w : words) {
        if (!row.search.contains(w)) {
          match = false;
          break;
        }
      }
      row.widget->setVisible(match);
      shown[row.section] += match ? 1 : 0;
    }
    for (int s = 0; s < kSectionCount; ++s) {
      m_headers[s]->setVisible(shown[s] > 0);
      m_boxes[s]->parentWidget()->setVisible(shown[s] > 0);  // an empty box still takes its margins
      m_jump->item(s)->setHidden(shown[s] == 0);
    }
    UpdateJumpCounts(words.isEmpty() ? nullptr : &shown);
  }

  void UpdateJumpCounts(const std::vector<int>* shown = nullptr) {
    std::vector<int> total(kSectionCount, 0);
    for (const Row& row : m_rows) {
      ++total[row.section];
    }
    for (int s = 0; s < kSectionCount; ++s) {
      const int n = shown ? (*shown)[s] : total[s];
      m_jump->item(s)->setText(QStringLiteral("%1  (%2)").arg(U8(kTuneSections[s])).arg(n));
      if (shown == nullptr) {
        m_jump->item(s)->setHidden(n == 0);
        m_headers[s]->setVisible(n > 0);
        m_boxes[s]->parentWidget()->setVisible(n > 0);
      }
    }
  }

  void SetStatus(const QString& text, bool bad) {
    m_status->setObjectName(bad ? QStringLiteral("PrimedGunBad") : QStringLiteral("PrimedGunMuted"));
    m_status->style()->unpolish(m_status);
    m_status->style()->polish(m_status);
    m_status->setText(text);
  }

  TabContext& m_ctx;
  TuneFile m_tune;
  TuneFile m_mine;  // vr_hand_tune.my_defaults.txt, read only here
  QString m_lastText;
  std::set<QString> m_known;
  std::map<QString, QString> m_pending;
  std::vector<Row> m_rows;
  std::vector<QLabel*> m_headers;
  std::vector<QVBoxLayout*> m_boxes;
  QLineEdit* m_search = nullptr;
  QLabel* m_status = nullptr;
  QListWidget* m_jump = nullptr;
  QScrollArea* m_scroll = nullptr;
  QVBoxLayout* m_content = nullptr;
  QTimer* m_writeTimer = nullptr;
  QTimer* m_reloadTimer = nullptr;
  QFileSystemWatcher* m_watcher = nullptr;
  bool m_scrolling = false;
};

} // namespace

void BuildNishVrTab(TabContext& ctx, QTabWidget* tabs) { new NishVrTab(ctx, tabs); }

} // namespace PrimedGunLauncher
