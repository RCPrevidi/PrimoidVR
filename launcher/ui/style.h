// SPDX-License-Identifier: GPL-3.0-or-later
//
// The launcher's look. Primoid VR (2026-11-27, Nishirasu): Metroid Dread Samus instead of PrimedGun's
// Prime orange: dark blue background, red boxes and outlines, bright green text, orange / cyan / white buttons and
// indicators. Layout rules (sizes, radii) are PrimedGun's, from DolphinQt/MainWindow.cpp ConnectStack; added there:
// the "not active yet" tag and a disabled button colour, for the Setup buttons that wait while the game runs.

#pragma once

#include <QColor>
#include <QPalette>
#include <QString>

namespace PrimedGunLauncher::Style {

// The Dread palette.
// The page is the background art (<launcher folder>/theme/, LauncherWindow's BackgroundPage) under a navy wash, so the
// generic QWidget rule paints no background and the panels are see-through navy (Nishirasu: about 60 %: the outer boxes alpha 153 of 255; the red boxes inside them add 40, ~65 % overall).
inline const QString kNavy = QStringLiteral("#060b1a");       // page background (dialogs, and when there is no art)
inline const QString kPanel = QStringLiteral("#0a1430");      // boxes, tab pane, lists
inline const QString kField = QStringLiteral("#0c1838");      // inputs, buttons
inline const QString kRaised = QStringLiteral("#13224a");     // hover, selected tab / item
inline const QString kRed = QStringLiteral("#e0202e");        // outlines
inline const QString kRedDim = QStringLiteral("#7a1420");     // quiet outlines, separators
inline const QString kGreen = QStringLiteral("#3dff6e");      // text
inline const QString kGreenMuted = QStringLiteral("#2fae5c"); // notes
inline const QString kGreenDim = QStringLiteral("#22804a");   // a key not in the tune file; tags
inline const QString kOrange = QStringLiteral("#ff8a1e");
inline const QString kCyan = QStringLiteral("#2ee6ff");
inline const QString kWhite = QStringLiteral("#ffffff");
inline const QString kBad = QStringLiteral("#ff4b3e");

inline const QString kPage = QStringLiteral(R"(
    QWidget { color: #3dff6e; font-family: Consolas, monospace; font-size: 12px; }
    QDialog { background: #060b1a; }
    QFrame#PrimedGunPanel, QTabWidget::pane { background: rgba(10, 20, 48, 40); border: 1px solid #e0202e; border-radius: 5px; }
    QLabel#PrimedGunTitle, QLabel#PrimedGunSection { color: #ff8a1e; font-weight: bold; }
    QLabel[nishHeader="true"] { border-bottom: 1px solid #7a1420; padding-top: 10px; padding-bottom: 2px; }
    QLabel#PrimedGunNotice { color: #ff8a1e; font-size: 14px; font-weight: bold; }
    QLabel#PrimedGunMuted { color: #2fae5c; }
    QLabel#PrimedGunTag { color: #22804a; font-style: italic; }
    QLabel#PrimedGunBad { color: #ff4b3e; }
    QLabel#PrimedGunGood { color: #3dff6e; font-weight: bold; }
    QLabel#NishFileName { color: #ffffff; }
    QLabel[nishDim="true"], QCheckBox[nishDim="true"] { color: #22804a; }
    QPushButton { background: #0c1838; border: 1px solid #2ee6ff; border-radius: 4px; color: #2ee6ff; padding: 5px 10px; }
    QPushButton:hover { background: #13224a; border-color: #ffffff; color: #ffffff; }
    QPushButton:pressed { background: #13224a; border-color: #ff8a1e; color: #ff8a1e; }
    QPushButton:disabled { background: #0a1226; border-color: #24324f; color: #3e5272; }
    QToolButton { background: #0c1838; border: 1px solid #2ee6ff; border-radius: 4px; padding: 3px; }
    QToolButton:hover { border-color: #ffffff; }
    QToolButton:checked { border-color: #ff8a1e; background: #13224a; }
    QToolButton:disabled { border-color: #24324f; }
    QPushButton#NishReset { padding: 2px 0px; color: #ff8a1e; border-color: #7a1420; }
    QPushButton#NishReset:hover { color: #ffffff; border-color: #ffffff; }
    QPushButton#NishReset:disabled { color: #24324f; border-color: #141e38; background: #0a1226; }
    QTabBar::tab { background: #0a1430; color: #3dff6e; padding: 5px 12px; border: 1px solid #7a1420; border-bottom: none;
                   border-top-left-radius: 4px; border-top-right-radius: 4px; margin-right: 2px; }
    QTabBar::tab:selected { background: #13224a; color: #ffffff; border-color: #e0202e; border-top: 2px solid #e0202e; }
    QTabBar::tab:hover { color: #2ee6ff; }
    QCheckBox { spacing: 8px; }
    QCheckBox::indicator { width: 16px; height: 16px; border-radius: 4px; background: #0c1838; border: 1px solid #2ee6ff; }
    QCheckBox::indicator:checked { background: #2ee6ff; }
    QCheckBox::indicator:hover { border-color: #ffffff; }
    QCheckBox:disabled { color: #3e5272; }
    QCheckBox::indicator:disabled { background: #0a1226; border-color: #24324f; }
    QCheckBox::indicator:checked:disabled { background: #1d5a66; }
    QRadioButton::indicator { width: 16px; height: 16px; border-radius: 9px; background: #0c1838; border: 1px solid #ff8a1e; }
    QRadioButton::indicator:checked { background: #ff8a1e; }
    QSlider::groove:horizontal { height: 20px; border-radius: 4px; background: #0c1838; border: 1px solid #7a1420; }
    QSlider::sub-page:horizontal { background: #3a0e18; border: 1px solid #7a1420; border-radius: 4px; }
    QSlider::handle:horizontal { width: 12px; margin: 1px 0; border-radius: 4px; background: #ff8a1e; }
    QSlider::handle:horizontal:hover { background: #ffffff; }
    QDoubleSpinBox, QSpinBox, QLineEdit, QComboBox { background: #0c1838; border: 1px solid #7a1420; color: #3dff6e;
                                                     border-radius: 4px; padding: 4px; }
    QDoubleSpinBox:focus, QSpinBox:focus, QLineEdit:focus, QComboBox:focus { border-color: #2ee6ff; }
    QComboBox:hover { border-color: #e0202e; }
    QComboBox QAbstractItemView { background: #0a1430; border: 1px solid #e0202e; color: #3dff6e;
                                  selection-background-color: #13224a; selection-color: #ffffff; }
    QListWidget { background: rgba(10, 20, 48, 153); border: 1px solid #e0202e; border-radius: 5px; padding: 4px; }
    QListWidget::item { padding: 4px 6px; border-radius: 3px; }
    QListWidget::item:hover { color: #2ee6ff; }
    QListWidget::item:selected { background: #13224a; color: #ff8a1e; }
    QScrollArea { border: 1px solid #e0202e; border-radius: 5px; background: transparent; }
    QScrollArea > QWidget#qt_scrollarea_viewport { background: transparent; }
    QScrollArea > QWidget#qt_scrollarea_viewport > QWidget { background: rgba(10, 20, 48, 153); }
    QScrollBar:vertical { background: #060b1a; width: 12px; margin: 0; }
    QScrollBar::handle:vertical { background: #7a1420; min-height: 28px; border-radius: 5px; margin: 2px; }
    QScrollBar::handle:vertical:hover { background: #e0202e; }
    QScrollBar:horizontal { background: #060b1a; height: 12px; margin: 0; }
    QScrollBar::handle:horizontal { background: #7a1420; min-width: 28px; border-radius: 5px; margin: 2px; }
    QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
    QScrollBar::add-page, QScrollBar::sub-page { background: none; }
    QMenu { background: #0a1430; border: 1px solid #e0202e; color: #3dff6e; }
    QMenu::item:selected { background: #13224a; color: #2ee6ff; }
    QToolTip { background: #0a1430; color: #3dff6e; border: 1px solid #e0202e; padding: 4px; }
  )");

inline const QString kGameButton = QStringLiteral(R"(
    QPushButton {
      background-color: #0c1838;
      border: 1px solid #2ee6ff;
      border-radius: 4px;
      color: #2ee6ff;
      min-height: 24px;
      padding: 4px 12px;
    }
    QPushButton:hover {
      background-color: #13224a;
      border-color: #ffffff;
      color: #ffffff;
    }
    QPushButton:pressed {
      background-color: #13224a;
      border-color: #ff8a1e;
      color: #ff8a1e;
    }
    QPushButton:disabled {
      background-color: #0a1226;
      border-color: #24324f;
      color: #3e5272;
    }
  )");

// Play: the one orange button.
inline const QString kPrimaryGameButton = kGameButton + QStringLiteral(R"(
    QPushButton {
      background-color: #ff8a1e;
      border-color: #ff8a1e;
      color: #060b1a;
      font-weight: bold;
    }
    QPushButton:hover {
      background-color: #ffa64d;
      border-color: #ffffff;
      color: #060b1a;
    }
    QPushButton:pressed {
      background-color: #e06f00;
      border-color: #ffffff;
      color: #060b1a;
    }
    QPushButton:disabled {
      background-color: #3a2410;
      border-color: #3a2410;
      color: #7a5a3a;
    }
  )");

// Dialogs and message boxes (they do not inherit the page's style sheet) take the palette.
inline QPalette DarkPalette(QPalette palette) {
  palette.setColor(QPalette::Window, QColor(0x06, 0x0b, 0x1a));
  palette.setColor(QPalette::WindowText, QColor(0x3d, 0xff, 0x6e));
  palette.setColor(QPalette::Base, QColor(0x0c, 0x18, 0x38));
  palette.setColor(QPalette::AlternateBase, QColor(0x0a, 0x14, 0x30));
  palette.setColor(QPalette::PlaceholderText, QColor(0x2f, 0xae, 0x5c));
  palette.setColor(QPalette::Text, QColor(0x3d, 0xff, 0x6e));
  palette.setColor(QPalette::Button, QColor(0x0c, 0x18, 0x38));
  palette.setColor(QPalette::ButtonText, QColor(0x2e, 0xe6, 0xff));
  palette.setColor(QPalette::BrightText, QColor(0xff, 0x8a, 0x1e));
  palette.setColor(QPalette::Highlight, QColor(0x2e, 0xe6, 0xff));
  palette.setColor(QPalette::HighlightedText, QColor(0x06, 0x0b, 0x1a));
  palette.setColor(QPalette::Link, QColor(0x2e, 0xe6, 0xff));
  palette.setColor(QPalette::LinkVisited, QColor(0x2e, 0xe6, 0xff));
  palette.setColor(QPalette::ToolTipBase, QColor(0x0a, 0x14, 0x30));
  palette.setColor(QPalette::ToolTipText, QColor(0x3d, 0xff, 0x6e));
  palette.setColor(QPalette::Light, QColor(0xe0, 0x20, 0x2e));
  palette.setColor(QPalette::Mid, QColor(0x7a, 0x14, 0x20));
  palette.setColor(QPalette::Dark, QColor(0x7a, 0x14, 0x20));
  return palette;
}

} // namespace PrimedGunLauncher::Style
