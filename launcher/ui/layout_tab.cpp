// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Layout tab. Primoid VR (Nishirasu 2026-11-27: "update the layout tab to match our controllers"):
// with the custom controller layout on (vr_custom_layout_enabled, the game's bindings for our build), a live map of
// both controllers drawn from the vr_custom_* keys: every input with what it does on foot, in the Morph Ball and in
// menus, the sticks, the VR menu / height button, the Metroid form toggle (vr_hand_tune.txt metroid_bind), and the
// moves that have no button (lasso, climb, mace...) when vr_hand_tune.txt has them on. It is rebuilt whenever a
// binding changes. Input numbers and names are the Customize controller layout dialog's (controller_layout_dialog.cpp),
// actions are vr/vr_controller_bindings.inc. With the custom layout off the game uses PrimedGun's standard bindings,
// so PrimedGun's picture shows.

#include "tabs.h"

#include "settings_model.h"
#include "tab_context.h"
#include "widgets.h"

#include <QFile>
#include <QFrame>
#include <QGridLayout>
#include <QLabel>
#include <QPixmap>
#include <QScrollArea>
#include <QTabWidget>
#include <QVBoxLayout>

#include <map>
#include <string>
#include <vector>

namespace PrimedGunLauncher {
namespace {

struct Binding {
  const char* key;
  const char* group;
  const char* label;
};

constexpr Binding kBindings[] = {
#define VR_BIND(name, initial, group, label) {"vr_custom_" #name, group, label},
#include "vr/vr_controller_bindings.inc"
#undef VR_BIND
};

// The dialog's input numbering: 1 + 16 * hand + part (hand 0 left, 1 right), then 33-36 for extra buttons.
QString InputName(int input, int profile) {
  if (input == 33) return QObject::tr("X (Steam Frame)");
  if (input == 34) return QObject::tr("Y (Steam Frame)");
  if (input == 35) return QObject::tr("extra face button 3");
  if (input == 36) return QObject::tr("extra face button 4");
  if (input < 1 || input > 32) return {};
  const int hand = (input - 1) / 16;
  const int part = (input - 1) % 16;
  QString primary = hand == 0 ? QStringLiteral("X") : QStringLiteral("A");
  QString secondary = hand == 0 ? QStringLiteral("Y") : QStringLiteral("B");
  if (profile == 1) { primary = QObject::tr("A (lower)"); secondary = QObject::tr("B (upper)"); }
  if (profile == 3) { primary = hand == 0 ? QStringLiteral("Square") : QStringLiteral("Cross");
                      secondary = hand == 0 ? QStringLiteral("Triangle") : QStringLiteral("Circle"); }
  const QString names[16] = {primary, secondary, QObject::tr("Trigger"), QObject::tr("Grip"),
                             QObject::tr("Stick click"), QObject::tr("Menu button"), QObject::tr("Touchpad press"),
                             QObject::tr("Stick up"), QObject::tr("Stick down"), QObject::tr("Stick left"),
                             QObject::tr("Stick right"), QObject::tr("D-pad up"), QObject::tr("D-pad down"),
                             QObject::tr("D-pad left"), QObject::tr("D-pad right"), QObject::tr("Shoulder")};
  return names[part];
}

// Whether that controller family has the input (the dialog's availability rule).
bool Available(int input, int profile) {
  const int part = input <= 32 ? (input - 1) % 16 + 1 : 0;
  const int hand = input <= 16 ? 0 : 1;
  switch (profile) {
  case 0: case 3: return input <= 32 && part != 7 && part < 12;
  case 1: return input <= 32 && part != 6 && part < 12;
  case 2: return input <= 32 && part >= 3 && part != 7 && part < 12;
  case 6: return input <= 32 && part >= 3 && part < 12;
  case 4: return (input == 33 || input == 34) || (input <= 32 && part != 7 && !(hand == 1 && part >= 12 && part <= 15));
  default: return true;
  }
}

// The action's name without its parenthesised how-to.
QString Short(const char* label) {
  QString text = QString::fromUtf8(label);
  const int paren = text.indexOf(QStringLiteral(" ("));
  return paren > 0 ? text.left(paren) : text;
}

// vr_hand_tune.txt: the last line of a key, or `fallback`.
QString TuneValue(const QString& text, const QString& key, const QString& fallback) {
  QString value = fallback;
  for (const QString& raw : text.split(QLatin1Char('\n'))) {
    const QString line = raw.trimmed();
    if (line.startsWith(key + QLatin1Char('='))) {
      value = line.mid(key.size() + 1).trimmed();
    }
  }
  return value;
}

QLabel* Text(const QString& html, const char* objectName = nullptr) {
  auto* label = new QLabel(html);
  label->setTextFormat(Qt::RichText);
  label->setWordWrap(true);
  if (objectName != nullptr) label->setObjectName(QString::fromLatin1(objectName));
  return label;
}

QWidget* BuildMap(TabContext& ctx) {
  const SettingsModel& m = ctx.model;
  const int profile = m.Int("vr_custom_label_profile");
  QString tune;
  {
    QFile file(ctx.paths.userFolder + QStringLiteral("/vr_hand_tune.txt"));
    if (file.open(QIODevice::ReadOnly | QIODevice::Text)) tune = QString::fromUtf8(file.readAll());
  }
  const auto on = [&](const char* key, bool fallback = true) {
    return TuneValue(tune, QString::fromLatin1(key), fallback ? QStringLiteral("1") : QStringLiteral("0")) !=
           QStringLiteral("0");
  };

  // input -> the lines it shows: (group tag, action)
  std::map<int, QStringList> actions;
  const int menuInput = m.Int("vr_custom_menu");
  const int heightInput = m.Int("vr_custom_height");
  const bool longPress = m.Bool("vr_custom_menu_long_press");
  const QString hold = QString::number(m.Float("vr_custom_menu_hold_seconds"), 'g', 3);
  // The Metroid toggle's input (vr_hand_tune.txt metroid_bind), 0 when the form is off: vr_pad.cpp splits its button
  // with the height (tap = the form, hold = the height) or the long-press menu (tap = the form, hold = the menu).
  const int metroidInput =
      on("metroid") ? TuneValue(tune, QStringLiteral("metroid_bind"), QStringLiteral("5")).toInt() : 0;
  for (const Binding& b : kBindings) {
    const int input = m.Int(b.key);
    if (input <= 0) continue;
    const QString group = QString::fromUtf8(b.group);
    QString action = Short(b.label);
    if (std::string(b.key) == "vr_custom_menu" && longPress) {
      action = QObject::tr("hold %1 s: %2").arg(hold, action);
    } else if (std::string(b.key) == "vr_custom_height" && longPress && heightInput == menuInput) {
      action = QObject::tr("tap: %1").arg(action);
    } else if (std::string(b.key) == "vr_custom_height" && metroidInput > 0 && heightInput == metroidInput) {
      action = QObject::tr("hold %1 s: %2").arg(hold, action);
    }
    QString tag;
    if (group == QStringLiteral("Morph Ball")) tag = QObject::tr("Ball");
    else if (group == QStringLiteral("Menus")) tag = QObject::tr("Menus");
    actions[input].append(tag.isEmpty() ? action.toHtmlEscaped()
                                        : QStringLiteral("<span style='color:#2fae5c'>%1:</span> %2")
                                              .arg(tag, action.toHtmlEscaped()));
  }
  if (metroidInput > 0) {
    // Sharing the long-press menu's or the height's button, the toggle is a tap (vr_pad.cpp sends it on the release).
    const bool shared = (longPress && metroidInput == menuInput) || metroidInput == heightInput;
    const QString when = shared ? QObject::tr("tap: ") : QString();
    actions[metroidInput].append(when + (on("metroid_free", false)
                                             ? QObject::tr("Metroid form on / off")
                                             : QObject::tr("Metroid form on / off when the DNA bar is full")));
  }

  auto* root = new QWidget;
  auto* layout = new QVBoxLayout(root);
  layout->setContentsMargins(12, 10, 12, 12);
  layout->setSpacing(10);
  layout->addWidget(Text(QObject::tr("Your controllers as the game reads them now (the custom layout). Change a "
                                     "binding in Controller &gt; Customize controller layout; this page follows."),
                         "PrimedGunMuted"));

  auto* hands = new QHBoxLayout;
  hands->setSpacing(10);
  for (int hand = 0; hand < 2; ++hand) {
    auto* panel = new QFrame;
    panel->setObjectName(QStringLiteral("PrimedGunPanel"));
    panel->setStyleSheet(QStringLiteral("QFrame#PrimedGunPanel QLabel { background: transparent; }"));
    auto* grid = new QGridLayout(panel);
    grid->setContentsMargins(10, 8, 10, 10);
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(5);
    grid->setColumnStretch(1, 1);
    auto* title = new QLabel(hand == 0 ? QObject::tr("LEFT CONTROLLER") : QObject::tr("RIGHT CONTROLLER"));
    title->setObjectName(QStringLiteral("PrimedGunSection"));
    grid->addWidget(title, 0, 0, 1, 2);
    int row = 1;
    const auto add = [&](const QString& input, const QString& what) {
      auto* name = Text(QStringLiteral("<span style='color:#ffffff'>%1</span>").arg(input.toHtmlEscaped()));
      name->setWordWrap(false);
      grid->addWidget(name, row, 0, Qt::AlignTop);
      grid->addWidget(Text(what), row, 1);
      ++row;
    };
    // The sticks' movement, turn and visor roles come first.
    QStringList stick;
    if (m.Int("vr_custom_move_hand") == hand) stick.append(QObject::tr("Move"));
    if (m.Int("vr_custom_look_hand") == hand) stick.append(QObject::tr("Turn / look"));
    if (m.Int("vr_custom_visor_hand") == hand) {
      const int mode = m.Int("vr_custom_visor_mode");
      if (mode == 0) stick.append(QObject::tr("Visor select (controller near your head + stick)"));
      else if (mode == 1) stick.append(QObject::tr("Visor select (hold the visor selector + stick)"));
    }
    if (!stick.isEmpty()) add(QObject::tr("Stick"), stick.join(QStringLiteral("<br>")));
    for (int part = 0; part < 16; ++part) {
      const int input = 1 + 16 * hand + part;
      if (!Available(input, profile)) continue;
      const auto it = actions.find(input);
      add(InputName(input, profile), it != actions.end() ? it->second.join(QStringLiteral("<br>"))
                                                         : QStringLiteral("<span style='color:#22804a'>-</span>"));
    }
    hands->addWidget(panel, 1);
  }
  layout->addLayout(hands);

  // Bindings to inputs these controllers do not have (e.g. a D-pad on Quest controllers): listed, so none is lost.
  QStringList elsewhere;
  for (const auto& [input, lines] : actions) {
    if (Available(input, profile)) continue;
    const QString side = input <= 16 ? QObject::tr("Left") : (input <= 32 ? QObject::tr("Right") : QString());
    elsewhere.append(QStringLiteral("<span style='color:#ffffff'>%1 %2</span>: %3")
                         .arg(side, InputName(input, profile).toHtmlEscaped(), lines.join(QStringLiteral(", "))));
  }
  if (!elsewhere.isEmpty()) {
    layout->addWidget(Text(QObject::tr("Bound to buttons these controllers do not have (no effect here):<br>%1")
                               .arg(elsewhere.join(QStringLiteral("<br>"))),
                           "PrimedGunMuted"));
  }

  // The moves without a button of their own (vr_hand_tune.txt), only the ones switched on.
  QStringList moves;
  const auto move = [&](bool enabled, const QString& name, const QString& how) {
    if (enabled) moves.append(QStringLiteral("<b style='color:#ff8a1e'>%1</b> &mdash; %2").arg(name, how));
  };
  move(true, QObject::tr("Beam select"), QObject::tr("hold Beam select and swing the weapon controller"));
  move(true, QObject::tr("Two-handed cannon"), QObject::tr("left grip held near the cannon grabs it"));
  move(on("tap_autofire"), QObject::tr("Tap autofire"), QObject::tr("triple tap Shoot and hold the last press: "
                                                                    "autofire (Power Beam, one hand)"));
  move(on("lasso"), QObject::tr("Lasso"), QObject::tr("hold the left trigger and squeeze the left grip for half a "
                                                      "second: a beam from the palm"));
  move(on("lasso_to_grab"), QObject::tr("Lasso into the hand"), QObject::tr("keep squeezing: the catch goes into "
                                                                            "the grab"));
  move(on("climb"), QObject::tr("Climb"), QObject::tr("left grip away from the cannon clamps onto walls, platforms "
                                                      "and enemies; let go while moving to fling"));
  move(on("shield_bubble"), QObject::tr("Bubble shield"), QObject::tr("on the ground, grab the floor with the left "
                                                                      "hand"));
  move(on("drain"), QObject::tr("Drain"), QObject::tr("an enemy the left hand holds is drained for energy"));
  move(on("punch"), QObject::tr("Punch"), QObject::tr("swing the left hand or the cannon into an enemy"));
  move(on("mace"), QObject::tr("Mace"), QObject::tr("with a full charge, swing the charge ball through an enemy"));
  move(on("smash"), QObject::tr("Smash"), QObject::tr("land with a full charge and the cannon pointing down"));
  move(on("kick_dash"), QObject::tr("Homing kick"), QObject::tr("kick with an enemy locked: Samus dashes to it"));
  move(on("helm_radar_zone"), QObject::tr("Radar and minimap pin"), QObject::tr("left grip with the hand at the "
                                                                                "visor (near your head)"));
  auto* movesPanel = new QFrame;
  movesPanel->setObjectName(QStringLiteral("PrimedGunPanel"));
  movesPanel->setStyleSheet(QStringLiteral("QFrame#PrimedGunPanel QLabel { background: transparent; }"));
  auto* movesLayout = new QVBoxLayout(movesPanel);
  movesLayout->setContentsMargins(10, 8, 10, 10);
  auto* movesTitle = new QLabel(QObject::tr("MOVES WITHOUT A BUTTON"));
  movesTitle->setObjectName(QStringLiteral("PrimedGunSection"));
  movesLayout->addWidget(movesTitle);
  movesLayout->addWidget(Text(moves.join(QStringLiteral("<br>"))));
  layout->addWidget(movesPanel);
  layout->addStretch(1);
  return root;
}

} // namespace

void BuildLayoutTab(TabContext& ctx, QTabWidget* tabs) {
  auto* page = new QWidget(tabs);
  auto* layout = new QVBoxLayout(page);
  layout->setContentsMargins(14, 10, 14, 10);
  layout->addWidget(ctx.Section(QObject::tr("Controller Layout")));
  auto* standardNotice = new QLabel(QObject::tr("The custom layout is off, so the game uses PrimedGun's standard "
                                                "bindings shown below. Turn it on in Controller > Customize controller "
                                                "layout for this build's bindings."));
  standardNotice->setWordWrap(true);
  standardNotice->setObjectName("PrimedGunNotice");
  layout->addWidget(standardNotice);
  auto* picture = new ScaledImageLabel(page);
  picture->SetSourcePixmap(QPixmap(QStringLiteral(":/controller_layout.png")));
  layout->addWidget(picture, 1);
  auto* scroll = new QScrollArea(page);
  scroll->setWidgetResizable(true);
  layout->addWidget(scroll, 1);

  const auto refresh = [&ctx, standardNotice, picture, scroll] {
    const bool custom = ctx.model.Bool("vr_custom_layout_enabled");
    standardNotice->setVisible(!custom);
    picture->setVisible(!custom);
    scroll->setVisible(custom);
    if (custom) {
      scroll->setWidget(BuildMap(ctx));  // replaces (and deletes) the previous map
    }
  };
  ctx.AddRefresher(refresh);
  refresh();
  tabs->addTab(page, QObject::tr("Layout"));
}

} // namespace PrimedGunLauncher
