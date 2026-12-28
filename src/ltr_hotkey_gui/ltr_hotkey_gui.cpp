/*
 * ltr_hotkey_gui - Native hotkey configuration GUI for Linuxtrack
 */

#include "ltr_hotkey_gui.h"

#include <QApplication>
#include <QCloseEvent>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QVBoxLayout>

HotkeyGUI::HotkeyGUI(QWidget *parent)
    : QMainWindow(parent), daemonProcess(nullptr), statusTimer(nullptr) {
  setWindowTitle("Linuxtrack - Native Hotkey Controller");
  setFixedSize(420, 200);

  settings = new QSettings("linuxtrack", "ltr_hotkey_gui");

  setupUI();
  setupTray();
  loadSettings();
  updateHotkeyLabels();

  // Check daemon status periodically
  statusTimer = new QTimer(this);
  connect(statusTimer, &QTimer::timeout, this, &HotkeyGUI::checkDaemonStatus);
  statusTimer->start(2000);
  checkDaemonStatus();
}

HotkeyGUI::~HotkeyGUI() {
  stopDaemon();
  delete settings;
}

void HotkeyGUI::setupUI() {
  QWidget *central = new QWidget(this);
  setCentralWidget(central);

  QVBoxLayout *mainLayout = new QVBoxLayout(central);

  // Hotkey configuration group
  QGroupBox *hotkeyGroup = new QGroupBox("Hotkey Configuration", this);
  QGridLayout *gridLayout = new QGridLayout(hotkeyGroup);

  // Recenter key
  recenterLabel = new QLabel("Recenter: F12", this);
  recenterBtn = new QPushButton("Redefine", this);
  gridLayout->addWidget(recenterLabel, 0, 0);
  gridLayout->addWidget(recenterBtn, 0, 1);

  // Pause key
  pauseLabel = new QLabel("Toggle Pause: Pause", this);
  pauseBtn = new QPushButton("Redefine", this);
  gridLayout->addWidget(pauseLabel, 1, 0);
  gridLayout->addWidget(pauseBtn, 1, 1);

  mainLayout->addWidget(hotkeyGroup);

  // Status
  QHBoxLayout *statusLayout = new QHBoxLayout();
  statusLabel = new QLabel("Status: Not running", this);
  statusLabel->setStyleSheet("font-weight: bold;");
  statusLayout->addWidget(statusLabel);
  mainLayout->addLayout(statusLayout);

  // Bottom buttons
  QHBoxLayout *buttonLayout = new QHBoxLayout();
  startStopBtn = new QPushButton("Start Daemon", this);
  quitBtn = new QPushButton("Quit", this);
  buttonLayout->addStretch();
  buttonLayout->addWidget(startStopBtn);
  buttonLayout->addWidget(quitBtn);
  mainLayout->addLayout(buttonLayout);

  // Connections
  connect(recenterBtn, &QPushButton::clicked, this,
          &HotkeyGUI::onRecenterRedefine);
  connect(pauseBtn, &QPushButton::clicked, this, &HotkeyGUI::onPauseRedefine);
  connect(startStopBtn, &QPushButton::clicked, this,
          &HotkeyGUI::onStartStopClicked);
  connect(quitBtn, &QPushButton::clicked, this, &HotkeyGUI::onQuitClicked);
}

void HotkeyGUI::setupTray() {
  trayIcon = new QSystemTrayIcon(this);
  trayIcon->setIcon(
      QIcon::fromTheme("input-gaming", QIcon(":/icons/linuxtrack.png")));
  trayIcon->setToolTip("Linuxtrack Hotkey Controller");

  QMenu *trayMenu = new QMenu(this);
  trayMenu->addAction("Show", this, [this]() {
    show();
    raise();
    activateWindow();
  });
  trayMenu->addSeparator();
  trayMenu->addAction("Recenter Now", this,
                      [this]() { QProcess::execute("ltr_recenter", {}); });
  trayMenu->addSeparator();
  trayMenu->addAction("Quit", this, &HotkeyGUI::onQuitClicked);
  trayIcon->setContextMenu(trayMenu);

  connect(trayIcon, &QSystemTrayIcon::activated, this,
          &HotkeyGUI::onTrayActivated);

  // The tray icon is always shown, so the app is visible while its window
  // is hidden or open alike.
  trayIcon->show();
}

void HotkeyGUI::closeEvent(QCloseEvent *event) {
  // Hide to tray instead of closing (Quit, here or in the tray menu, exits)
  hide();
  event->ignore();
}

void HotkeyGUI::onTrayActivated(QSystemTrayIcon::ActivationReason reason) {
  if (reason == QSystemTrayIcon::DoubleClick ||
      reason == QSystemTrayIcon::Trigger) {
    show();
    raise();
    activateWindow();
  }
}

void HotkeyGUI::loadSettings() {
  recenterKey = QKeySequence(settings->value("recenter_key", "F12").toString());
  pauseKey = QKeySequence(settings->value("pause_key", "Pause").toString());
  quitKey = QKeySequence(settings->value("quit_key", "Ctrl+F12").toString());
}

void HotkeyGUI::saveSettings() {
  settings->setValue("recenter_key", recenterKey.toString());
  settings->setValue("pause_key", pauseKey.toString());
  settings->setValue("quit_key", quitKey.toString());
  settings->sync();
}

void HotkeyGUI::updateHotkeyLabels() {
  recenterLabel->setText(QString("Recenter: %1").arg(recenterKey.toString()));
  pauseLabel->setText(QString("Toggle Pause: %1").arg(pauseKey.toString()));
}

void HotkeyGUI::onRecenterRedefine() {
  QKeySequenceEdit *edit = new QKeySequenceEdit(recenterKey, this);
  edit->setWindowFlags(Qt::Dialog);
  edit->setWindowTitle("Press new Recenter key");
  edit->setFixedSize(200, 50);
  edit->show();
  edit->setFocus();

  connect(edit, &QKeySequenceEdit::editingFinished, this, [this, edit]() {
    // Handle only the first editingFinished: a message box from
    // applyNewKeys() takes the focus and makes the edit emit it again.
    edit->disconnect(this);
    edit->hide();
    if (!edit->keySequence().isEmpty()) {
      recenterKey = edit->keySequence();
      updateHotkeyLabels();
      saveSettings();
      applyNewKeys();
    }
    edit->deleteLater();
  });
}

void HotkeyGUI::onPauseRedefine() {
  QKeySequenceEdit *edit = new QKeySequenceEdit(pauseKey, this);
  edit->setWindowFlags(Qt::Dialog);
  edit->setWindowTitle("Press new Pause key");
  edit->setFixedSize(200, 50);
  edit->show();
  edit->setFocus();

  connect(edit, &QKeySequenceEdit::editingFinished, this, [this, edit]() {
    // Handle only the first editingFinished: a message box from
    // applyNewKeys() takes the focus and makes the edit emit it again.
    edit->disconnect(this);
    edit->hide();
    if (!edit->keySequence().isEmpty()) {
      pauseKey = edit->keySequence();
      updateHotkeyLabels();
      saveSettings();
      applyNewKeys();
    }
    edit->deleteLater();
  });
}

void HotkeyGUI::onStartStopClicked() {
  if (isOwnDaemonRunning()) {
    stopDaemon();
  } else {
    startDaemon();
  }
  checkDaemonStatus();
}

void HotkeyGUI::onQuitClicked() {
  stopDaemon();
  qApp->quit();
}

// ltr_hotkeyd reads its keys only at startup.
void HotkeyGUI::applyNewKeys() {
  if (isOwnDaemonRunning()) {
    stopDaemon();
    startDaemon();
  } else if (isAnyDaemonRunning()) {
    QMessageBox::information(
        this, "Linuxtrack hotkeys",
        "ltr_hotkeyd is running from another program (e.g. ltr_gui).\n"
        "Restart it there (stop and start tracking) to use the new keys.");
  }
}

void HotkeyGUI::startDaemon() {
  if (isOwnDaemonRunning()) {
    return;
  }
  // A second daemon would grab the same keys; a toggle (pause) would then
  // fire twice and cancel itself.
  if (isAnyDaemonRunning()) {
    QMessageBox::information(
        this, "Linuxtrack hotkeys",
        "ltr_hotkeyd is already running (started by another program, "
        "e.g. ltr_gui).");
    return;
  }

  delete daemonProcess;
  daemonProcess = new QProcess(this);
  daemonProcess->start("ltr_hotkeyd", QStringList());
}

// Stop only the daemon this window started; one started by ltr_gui is
// ltr_gui's to stop.
void HotkeyGUI::stopDaemon() {
  if (daemonProcess) {
    if (daemonProcess->state() != QProcess::NotRunning) {
      daemonProcess->terminate();
      if (!daemonProcess->waitForFinished(1000)) {
        daemonProcess->kill();
        daemonProcess->waitForFinished(1000);
      }
    }
    delete daemonProcess;
    daemonProcess = nullptr;
  }
}

bool HotkeyGUI::isOwnDaemonRunning() {
  return daemonProcess && daemonProcess->state() != QProcess::NotRunning;
}

bool HotkeyGUI::isAnyDaemonRunning() {
  QProcess pgrep;
  pgrep.start("pgrep", {"-x", "ltr_hotkeyd"});
  pgrep.waitForFinished();
  return pgrep.exitCode() == 0;
}

void HotkeyGUI::checkDaemonStatus() {
  if (isOwnDaemonRunning()) {
    statusLabel->setText("Status: Running ✓");
    statusLabel->setStyleSheet("font-weight: bold; color: green;");
    startStopBtn->setText("Stop Daemon");
    startStopBtn->setEnabled(true);
  } else if (isAnyDaemonRunning()) {
    statusLabel->setText("Status: Running (other instance)");
    statusLabel->setStyleSheet("font-weight: bold; color: green;");
    startStopBtn->setText("Start Daemon");
    startStopBtn->setEnabled(false);
  } else {
    statusLabel->setText("Status: Not running");
    statusLabel->setStyleSheet("font-weight: bold; color: red;");
    startStopBtn->setText("Start Daemon");
    startStopBtn->setEnabled(true);
  }
}

// MOC include for single-file builds
#include "moc_ltr_hotkey_gui.cpp"
