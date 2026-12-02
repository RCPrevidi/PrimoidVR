// SPDX-License-Identifier: GPL-3.0-or-later

#include "tabs.h"

#include "tab_context.h"

#include <QDesktopServices>
#include <QDir>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QScrollArea>
#include <QShortcut>
#include <QStackedWidget>
#include <QTabWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace PrimedGunLauncher {
namespace {

class SlideView : public QWidget {
public:
  explicit SlideView(QWidget* parent = nullptr) : QWidget(parent) { setMinimumSize(320, 180); }

  void Show(const QString& file) {
    m_art.load(file);
    m_scaled = QPixmap();
    update();
  }

protected:
  void paintEvent(QPaintEvent*) override {
    if (m_art.isNull()) {
      return;
    }
    QPainter painter(this);
    const QSize fit = m_art.size().scaled(size(), Qt::KeepAspectRatio);
    if (m_scaled.size() != fit) {
      m_scaled = m_art.scaled(fit, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    painter.drawPixmap(QPoint((width() - fit.width()) / 2, (height() - fit.height()) / 2), m_scaled);
  }

private:
  QPixmap m_art;
  QPixmap m_scaled;
};

QString UnlockRow(const QString& pickup, const QString& skill) {
  return QStringLiteral("<tr><td style=\"padding: 5px 18px 5px 0; color: #ff8a1e; font-weight: bold; "
                        "white-space: nowrap;\">%1</td><td style=\"padding: 5px 0;\">%2</td></tr>")
      .arg(pickup.toHtmlEscaped(), skill.toHtmlEscaped());
}

QWidget* UnlockPage(const TabContext& ctx, const QString& slideFolder, bool haveSlides) {
  auto* scroll = new QScrollArea;
  scroll->setWidgetResizable(true);
  auto* content = new QWidget(scroll);
  auto* layout = new QVBoxLayout(content);
  layout->setContentsMargins(12, 10, 12, 10);
  layout->setSpacing(8);

  layout->addWidget(ctx.Section(QObject::tr("Skills are unlocked in the game")));
  auto* intro = new QLabel(QObject::tr(
      "Primoid VR's new skills are locked at the start. Each one unlocks when Samus collects the matching "
      "upgrade in the game:"));
  intro->setWordWrap(true);
  layout->addWidget(intro);

  QString table = QStringLiteral("<table cellspacing=\"0\" cellpadding=\"0\">");
  table += UnlockRow(QObject::tr("Morph Ball Boost"), QObject::tr("Dash"));
  table += UnlockRow(QObject::tr("Grapple Beam"),
                     QObject::tr("Left-hand grapple beam: catch an enemy and drag it to you"));
  table += UnlockRow(QObject::tr("Morph Ball Bomb"), QObject::tr("Bomb blast on a stomp"));
  table += UnlockRow(QObject::tr("Wave Beam"), QObject::tr("Charged Wave Beam blast on a kick"));
  table += UnlockRow(QObject::tr("Space Jump Boots"),
                     QObject::tr("Double jump chained to wall grabs and wall kicks: grab, kick, jump forward "
                                 "and grab again, to climb a wall without end"));
  table += UnlockRow(QObject::tr("Charge Beam"), QObject::tr("Melee mace"));
  table += QStringLiteral("</table>");
  auto* rows = new QLabel(table);
  rows->setTextFormat(Qt::RichText);
  rows->setWordWrap(true);
  layout->addWidget(rows);

  layout->addSpacing(8);
  layout->addWidget(ctx.Section(QObject::tr("From the start")));
  auto* dna = new QLabel(QObject::tr(
      "Metroid DNA: the Metroid drain and the Metroid transformation. Samus has both from the first minute."));
  dna->setWordWrap(true);
  layout->addWidget(dna);

  layout->addSpacing(8);
  auto* next = new QLabel(haveSlides
      ? QObject::tr("The next pages show how to do each move: Next, or the right arrow key.")
      : QObject::tr("No tutorial slides were found in %1.").arg(QDir::toNativeSeparators(slideFolder)));
  next->setObjectName(QStringLiteral("PrimedGunMuted"));
  next->setWordWrap(true);
  layout->addWidget(next);
  layout->addStretch();
  scroll->setWidget(content);
  return scroll;
}

} // namespace

void BuildTutorialsTab(TabContext& ctx, QTabWidget* tabs) {
  const QDir folder(QDir(ctx.paths.exeFolder).filePath(QStringLiteral("tutorials")));
  QStringList slides;
  for (const QString& name : folder.entryList(
           {QStringLiteral("*.png"), QStringLiteral("*.jpg"), QStringLiteral("*.jpeg")}, QDir::Files, QDir::Name)) {
    slides.append(folder.filePath(name));
  }

  auto* page = new QWidget(tabs);
  auto* layout = new QVBoxLayout(page);
  layout->setContentsMargins(10, 8, 10, 8);
  layout->setSpacing(8);

  auto* stack = new QStackedWidget(page);
  stack->addWidget(UnlockPage(ctx, folder.absolutePath(), !slides.isEmpty()));
  auto* view = new SlideView(stack);
  stack->addWidget(view);
  layout->addWidget(stack, 1);

  auto* bar = new QHBoxLayout;
  auto* previous = new QPushButton(QObject::tr("Previous"));
  auto* next = new QPushButton(QObject::tr("Next"));
  auto* where = new QLabel;
  where->setObjectName(QStringLiteral("PrimedGunMuted"));
  auto* open = new QPushButton(QObject::tr("Open Full Size"));
  bar->addWidget(previous);
  bar->addWidget(next);
  bar->addWidget(where, 1);
  bar->addWidget(open);
  layout->addLayout(bar);

  const int pages = static_cast<int>(slides.size()) + 1;
  auto show = [=](int index) {
    index = qBound(0, index, pages - 1);
    page->setProperty("tutorialPage", index);
    if (index == 0) {
      stack->setCurrentIndex(0);
      where->setText(QObject::tr("Skill unlocks"));
    } else {
      view->Show(slides.at(index - 1));
      stack->setCurrentIndex(1);
      where->setText(QObject::tr("Slide %1 of %2").arg(index).arg(pages - 1));
    }
    previous->setEnabled(index > 0);
    next->setEnabled(index < pages - 1);
    open->setEnabled(index > 0);
  };
  auto step = [=](int by) { show(page->property("tutorialPage").toInt() + by); };

  QObject::connect(previous, &QPushButton::clicked, page, [=] { step(-1); });
  QObject::connect(next, &QPushButton::clicked, page, [=] { step(1); });
  QObject::connect(open, &QPushButton::clicked, page, [=] {
    const int index = page->property("tutorialPage").toInt();
    if (index > 0) {
      QDesktopServices::openUrl(QUrl::fromLocalFile(slides.at(index - 1)));
    }
  });
  const auto key = [=](const QKeySequence& sequence, int by) {
    auto* shortcut = new QShortcut(sequence, page);
    shortcut->setContext(Qt::WidgetWithChildrenShortcut);
    QObject::connect(shortcut, &QShortcut::activated, page, [=] { step(by); });
  };
  key(QKeySequence(Qt::Key_Right), 1);
  key(QKeySequence(Qt::Key_PageDown), 1);
  key(QKeySequence(Qt::Key_Left), -1);
  key(QKeySequence(Qt::Key_PageUp), -1);

  show(0);
  tabs->addTab(page, QObject::tr("Tutorials"));
}

} // namespace PrimedGunLauncher
