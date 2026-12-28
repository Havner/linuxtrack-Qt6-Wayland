#define NEWS_SERIAL 2

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "ltr_gui.h"
#include "ltr_gui_prefs.h"
#include "ltr_state.h"
#include "pathconfig.h"
#include "prefs_link.h"
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QApplication>
#include <QIcon>
#include <QInputDialog>
#include <QMenu>
#include <QMessageBox>
#include <QSettings>
#include <QTimer>
#include <iostream>

#include "device_setup.h"
#include "guardian.h"
#include "help_view.h"
#include "log_view.h"
#include "ltr_dev_help.h"
#include "ltr_model.h"
#include "ltr_profiles.h"
#include "ltr_show.h"
#include "ltr_tracking.h"
#include "plugin_install.h"
#include "profile_selector.h"
#include "udp_bridge.h"
#include "udp_settings.h"
#include "utils.h"
#include "wine_launcher.h"
#include "wine_warn.h"
#include "xplugin.h"

static QMessageBox::StandardButton warnQuestion(const QString &message) {
  return QMessageBox::warning(nullptr, QString::fromUtf8("Linuxtrack"), message,
                              QMessageBox::Ok | QMessageBox::Cancel,
                              QMessageBox::Ok);
}

static QMessageBox::StandardButton warningMessage(const QString &message) {
  return QMessageBox::warning(nullptr, QString::fromUtf8("Linuxtrack"), message,
                              QMessageBox::Ok);
}

static QMessageBox::StandardButton infoMessage(const QString &message) {
  return QMessageBox::information(nullptr, QString::fromUtf8("Linuxtrack"),
                                  message, QMessageBox::Ok);
}

LinuxtrackGui::LinuxtrackGui(QWidget *parent, bool autostart)
    : QWidget(parent), ds(nullptr), xpInstall(nullptr), initialized(false),
      news_serial(-1), guiInit(true), showWineWarning(true), guiTracking(false),
      quitting(false), trayIcon(nullptr), trayStartStop(nullptr),
      trayRecenter(nullptr), trayPauseResume(nullptr),
      m_autostart(autostart) {
  ui.setupUi(this);
  PREF;
  setWindowTitle(QString::fromUtf8("Linuxtrack GUI v") +
                 QString::fromUtf8(PACKAGE_VERSION));
  grd = new Guardian(this);
  me = new ModelEdit(grd, this);
  lv = new LogView();
  pi = new PluginInstall(ui, this);
  ps = new ProfileSelector(this);
  QObject::connect(&STATE, SIGNAL(stateChanged(linuxtrack_state_type)), this,
                   SLOT(trackerStateHandler(linuxtrack_state_type)));
  QObject::connect(&TRACKER, SIGNAL(quitRequest()), this,
                   SLOT(stopTrackingHelpers()));
  QObject::connect(&TRACKER, SIGNAL(stateChanged(int)), this,
                   SLOT(updateTrackingControls(int)));
  QObject::connect(&TRACKER, SIGNAL(newFrame(struct frame_type *)), this,
                   SLOT(firstFrameRecenter(struct frame_type *)));
  QObject::connect(&zipper, SIGNAL(finished(int, QProcess::ExitStatus)), this,
                   SLOT(logsPackaged(int, QProcess::ExitStatus)));
  ui.ModelEditSite->addWidget(me);
  ui.ProfileSetupSite->addWidget(ps);

  gui_settings = new QSettings(QString::fromUtf8("linuxtrack"),
                               QString::fromUtf8("ltr_gui"));
  helper = new LtrDevHelp();
  gui_settings->beginGroup(QString::fromUtf8("MainWindow"));
  resize(
      gui_settings->value(QString::fromUtf8("size"), QSize(763, 627)).toSize());
  move(gui_settings->value(QString::fromUtf8("pos"), QPoint(0, 0)).toPoint());
  welcome = gui_settings->value(QString::fromUtf8("welcome"), true).toBool();
  news_serial = gui_settings->value(QString::fromUtf8("news"), -1).toInt();
  showWineWarning =
      gui_settings->value(QString::fromUtf8("wine_warning"), true).toBool();
  gui_settings->endGroup();
  gui_settings->beginGroup(QString::fromUtf8("HelperWindow"));
  helper->resize(
      gui_settings->value(QString::fromUtf8("size"), QSize(300, 80)).toSize());
  helper->move(
      gui_settings->value(QString::fromUtf8("pos"), QPoint(0, 0)).toPoint());
  gui_settings->endGroup();
  gui_settings->beginGroup(QString::fromUtf8("Profile"));
  ps->selectProfile(
      gui_settings
          ->value(QString::fromUtf8("LastProfile"), QString::fromUtf8("Default"))
          .toString());
  gui_settings->endGroup();
  HelpViewer::LoadPrefs(*gui_settings);

  ui.LegacyPose->setChecked(ltr_int_use_alter());
  ui.LegacyRotation->setChecked(ltr_int_use_oldrot());
  ui.TransRotDisable->setChecked(!ltr_int_do_tr_align());
  ui.FocalLength->setValue(ltr_int_get_focal_length());
  WineLauncher wl;
  if (!wl.wineAvailable() && showWineWarning) {
    WineWarn w(this);
    if (w.exec() == QDialog::Accepted) {
      showWineWarning = false;
    }
  }

  connect(ui.LALButton, &QPushButton::clicked, this,
          &LinuxtrackGui::onLALClicked);

  // Initialize UDP Bridge
  udpBridge = new UdpBridge(this);
  udpBridge->setProfile(PROFILE.getCurrentProfileName());
  // ltr_udp's profile comes from the game (PROF from the Wine bridge);
  // selecting a profile only chooses what is edited, and "Send to all" only
  // switches the running clients, not what ltr_udp starts with.
  QObject::connect(udpBridge, &UdpBridge::commandReceived, this,
                   [this](const QString &cmd) {
                     if (cmd.startsWith(QString::fromLatin1("PROF"))) {
                       QString profile = cmd.mid(4).trimmed();
                       if (!profile.isEmpty()) {
                         ps->selectProfile(profile, true); // to edit it
                         udpBridge->setProfile(profile);   // restarts ltr_udp
                       }
                     } else if (cmd == QString::fromLatin1("RECN")) {
                       TRACKER.recenter();
                       udpBridge->sendCommand("RSET");
                     } else if (cmd == QString::fromLatin1("PAUS")) {
                       udpBridge->sendCommand("PAUS");
                     }
                   });
  hotkeyProcess = nullptr; // Owned by main window
  QSettings udpSettings(QString::fromLatin1("linuxtrack"),
                        QString::fromLatin1("ltr_gui"));
  udpSettings.beginGroup(QString::fromLatin1("UDP"));
  udpBridge->setTarget(
      udpSettings
          .value(QString::fromLatin1("TargetIP"),
                 QString::fromLatin1("127.0.0.1"))
          .toString(),
      udpSettings.value(QString::fromLatin1("Port"), 4242).toInt());
  udpBridge->setProtocol(static_cast<UdpBridge::Protocol>(
      udpSettings.value(QString::fromLatin1("Protocol"), 0).toInt()));
  // "Run ltr_udp with tracking" = UDP/AutoStart. The old "Enable UDP Bridge"
  // setting (UDP/Enabled) is no longer used.
  udpSettings.remove(QString::fromLatin1("Enabled"));
  ui.UdpBridgeCheck->setChecked(
      udpSettings.value(QString::fromLatin1("AutoStart"), true).toBool());
  udpSettings.endGroup();
  QObject::connect(udpBridge, &UdpBridge::statusChanged, this,
                   &LinuxtrackGui::updateUdpStatus);
  updateUdpStatus(udpBridge->isRunning());

  // Native hotkeys (ltr_hotkeyd): own setting, independent of the UDP bridge.
  // Migrate the old UDP dialog "Enable hotkey utility" value once.
  {
    QSettings hkSettings(QString::fromLatin1("linuxtrack"),
                         QString::fromLatin1("ltr_gui"));
    const QString oldKey = QString::fromLatin1("UDP/EnableHotkeys");
    const QString newKey = QString::fromLatin1("NativeHotkeys/Enabled");
    if (!hkSettings.contains(newKey) && hkSettings.contains(oldKey)) {
      hkSettings.setValue(newKey, hkSettings.value(oldKey));
    }
    hkSettings.remove(oldKey);
    ui.NativeHotkeysCheck->setChecked(hkSettings.value(newKey, false).toBool());
  }
  updateHotkeyStatus();
  setupTray();
  updateTrackingControls(STOPPED);

  guiInit = false;
}

void LinuxtrackGui::show() {
  ds = new DeviceSetup(grd, ui.DeviceSetupSite, this);
  ui.DeviceSetupSite->insertWidget(0, ds);
  QString dbg = QProcessEnvironment::systemEnvironment().value(
      QString::fromUtf8("LINUXTRACK_DBG"));
  if (dbg.contains(QChar::fromLatin1('d'))) {
    helper->show();
  }
  QWidget::show();
  if (welcome) {
    HelpViewer::ChangePage(QString::fromUtf8("welcome.htm"));
    HelpViewer::ShowWindow();
  } else if (news_serial < NEWS_SERIAL) {
    HelpViewer::ChangePage(QString::fromUtf8("news.htm"));
    HelpViewer::ShowWindow();
  } else {
    HelpViewer::ChangePage(QString::fromUtf8("dev_setup.htm"));
  }

  // Auto-start tracking if --autostart flag was passed
  if (m_autostart) {
    ltr_int_log_message("Autostart: triggering tracking start\n");
    // Use a single-shot timer to start tracking after event loop begins
    QTimer::singleShot(500, this, &LinuxtrackGui::startTracking);
  }
}

LinuxtrackGui::~LinuxtrackGui() {
  PrefProxy::ClosePrefs();
  delete pi;
  pi = nullptr;
  delete showWindow; // QPointer: null if it was closed
  delete me;
  me = nullptr;
  delete helper;
  helper = nullptr;
  delete gui_settings;
  gui_settings = nullptr;
  delete ps;
  ps = nullptr;
  delete grd;
  grd = nullptr;
  delete lv;
  lv = nullptr;
  delete ds;
  ds = nullptr;
  if (xpInstall != nullptr) {
  }
  // Stop hotkey daemon before cleanup
  if (hotkeyProcess && hotkeyProcess->state() != QProcess::NotRunning) {
    hotkeyProcess->terminate();
    hotkeyProcess->waitForFinished(1000);
  }
  delete hotkeyProcess;
  hotkeyProcess = nullptr;
  delete udpBridge;
  udpBridge = nullptr;
}

// The tray icon is shown from startup until Quit. Closing the main window
// (X) only hides it; Quit (button or tray menu) exits.
void LinuxtrackGui::setupTray() {
  trayIcon = new QSystemTrayIcon(QIcon(QString::fromUtf8(":/ltr/linuxtrack.svg")), this);
  trayIcon->setToolTip(QString::fromUtf8("Linuxtrack"));
  QMenu *menu = new QMenu(this);
  menu->addAction(QString::fromUtf8("Show"), this, &LinuxtrackGui::showMainWindow);
  menu->addAction(QString::fromUtf8("Tracking window"), this,
                  &LinuxtrackGui::on_TrackingWindowButton_pressed);
  menu->addSeparator();
  trayStartStop = menu->addAction(QString::fromUtf8("Start"), this, [this]() {
    if (ui.StartButton->isEnabled()) {
      startTracking();
    } else {
      TRACKER.stop();
    }
  });
  trayRecenter = menu->addAction(QString::fromUtf8("Recenter"), this,
                                 [this]() { TRACKER.recenter(); });
  trayPauseResume = menu->addAction(QString::fromUtf8("Pause"), this, [this]() {
    if (ui.ResumeButton->isEnabled()) {
      TRACKER.wakeup();
    } else {
      TRACKER.pause();
    }
  });
  menu->addSeparator();
  menu->addAction(QString::fromUtf8("Quit"), this, &LinuxtrackGui::quitApp);
  trayIcon->setContextMenu(menu);
  connect(trayIcon, &QSystemTrayIcon::activated, this,
          &LinuxtrackGui::onTrayActivated);
  trayIcon->show();
}

void LinuxtrackGui::onTrayActivated(QSystemTrayIcon::ActivationReason reason) {
  if (reason == QSystemTrayIcon::Trigger ||
      reason == QSystemTrayIcon::DoubleClick) {
    showMainWindow();
  }
}

// Plain QWidget::show(): LinuxtrackGui::show() builds the device setup and
// must run only once, at startup.
void LinuxtrackGui::showMainWindow() {
  QWidget::show();
  raise();
  activateWindow();
}

void LinuxtrackGui::quitApp() {
  quitting = true;
  close();
}

void LinuxtrackGui::closeEvent(QCloseEvent *event) {
  if (!quitting) {
    hide();
    event->ignore();
    return;
  }
  static bool invokedAlready = false;
  if (invokedAlready) {
    event->accept();
    return;
  }
  invokedAlready = true;
  TRACKER.stop();
  PREF.SavePrefsOnExit();
  HelpViewer::CloseWindow();
  gui_settings->beginGroup(QString::fromUtf8("MainWindow"));
  gui_settings->setValue(QString::fromUtf8("size"), size());
  gui_settings->setValue(QString::fromUtf8("pos"), pos());
  gui_settings->setValue(QString::fromUtf8("welcome"), false);
  gui_settings->setValue(QString::fromUtf8("news"), NEWS_SERIAL);
  gui_settings->setValue(QString::fromUtf8("wine_warning"), showWineWarning);
  gui_settings->endGroup();
  gui_settings->beginGroup(QString::fromUtf8("HelperWindow"));
  gui_settings->setValue(QString::fromUtf8("size"), helper->size());
  gui_settings->setValue(QString::fromUtf8("pos"), helper->pos());
  gui_settings->endGroup();
  gui_settings->beginGroup(QString::fromUtf8("Profile"));
  gui_settings->setValue(QString::fromUtf8("LastProfile"),
                         PROFILE.getCurrentProfileName());
  gui_settings->endGroup();
  HelpViewer::StorePrefs(*gui_settings);
  if (showWindow) {
    showWindow->close(); // stores its own geometry and preview mode
  }
  helper->close();
  lv->close();
  ps->close();
  pi->close();
  if (trayIcon) {
    trayIcon->hide();
  }
  event->accept();
  // Hidden windows don't end the app by themselves (main.cpp:
  // setQuitOnLastWindowClosed(false)), so quit explicitly.
  QCoreApplication::quit();
}

void LinuxtrackGui::on_QuitButton_pressed() { quitApp(); }

void LinuxtrackGui::on_XplanePluginButton_pressed() {
  if (xpInstall == nullptr) {
    xpInstall = new XPluginInstall();
  }
  xpInstall->exec();
}

void LinuxtrackGui::on_SaveButton_pressed() {
  PREF.savePrefs();
  gui_settings->beginGroup(QString::fromUtf8("Profile"));
  gui_settings->setValue(QString::fromUtf8("LastProfile"),
                         PROFILE.getCurrentProfileName());
  gui_settings->endGroup();
  gui_settings->sync();
}

void LinuxtrackGui::on_ViewLogButton_pressed() { lv->show(); }

void LinuxtrackGui::rereadPrefs() {
  PREF.rereadPrefs();
  if (initialized) {
    ds->refresh();
    // track->refresh();
  }
}

void LinuxtrackGui::on_DefaultsButton_pressed() {
  if (warnQuestion(QString::fromUtf8("You are about to load default settings, "
                                     "removing all changes you ever did!\n") +
                   QString::fromUtf8("Do you really want to do that?")) ==
      QMessageBox::Ok) {
    PREF.copyDefaultPrefs();
    rereadPrefs();
    ds->refresh();
  }
}

void LinuxtrackGui::on_DiscardChangesButton_pressed() {
  if (warnQuestion(QString::fromUtf8("You are about to discard modifications "
                                     "you did since last save!\n") +
                   QString::fromUtf8("Do you really want to do that?")) ==
      QMessageBox::Ok) {
    rereadPrefs();
  }
}

void LinuxtrackGui::on_HelpButton_pressed() { HelpViewer::ShowWindow(); }

void LinuxtrackGui::on_TrackingWindowButton_pressed() {
  if (!showWindow) {
    showWindow = new LtrGuiForm();
  }
  showWindow->show();
  showWindow->raise();
  showWindow->activateWindow();
}

void LinuxtrackGui::on_LtrTab_currentChanged(int index) {
  switch (index) {
  case 0:
    HelpViewer::ChangePage(QString::fromUtf8("dev_setup.htm"));
    break;
  case 1:
    HelpViewer::ChangePage(QString::fromUtf8("model_setup.htm"));
    break;
  case 2:
    HelpViewer::ChangePage(QString::fromUtf8("axes_setup.htm"));
    break;
  case 3:
    HelpViewer::ChangePage(QString::fromUtf8("misc.htm"));
    break;
  default:
    break;
  }
}

void LinuxtrackGui::trackerStateHandler(linuxtrack_state_type current_state) {
  switch (current_state) {
  case INITIALIZING:
    break;
  case RUNNING:
  case PAUSED:
    // ui.DeviceSelector->setDisabled(true);
    // ui.CameraOrientation->setDisabled(true);
    // ui.ModelSelector->setDisabled(true);
    // ui.Profiles->setDisabled(true);
    ui.DefaultsButton->setDisabled(true);
    ui.DiscardChangesButton->setDisabled(true);
    // ui.LegacyPose->setDisabled(true);
    // ui.LegacyRotation->setDisabled(true);

    guiTracking = true;
    // Auto-start the helpers when GUI tracking begins. ltr_udp's and
    // ltr_hotkeyd's slaves then attach to the GUI, the master while it tracks.
    if (current_state == RUNNING) {
      if (ui.NativeHotkeysCheck->isChecked()) {
        startHotkeyDaemon(); // no-op when already running
      }
      if (ui.UdpBridgeCheck->isChecked()) {
        startUdpStack(); // no-op when already running
      }
    }
    break;
  default:
    // GUI tracking stopped: stop ltr_udp and ltr_hotkeyd.
    guiTracking = false;
    stopTrackingHelpers();
    // ui.DeviceSelector->setEnabled(true);
    // ui.CameraOrientation->setEnabled(true);
    // ui.ModelSelector->setEnabled(true);
    // ui.Profiles->setEnabled(true);
    ui.DefaultsButton->setEnabled(true);
    ui.DiscardChangesButton->setEnabled(true);
    // ui.LegacyPose->setEnabled(true);
    // ui.LegacyRotation->setEnabled(true);
    break;
  }
}

// UDP stack = ltr_udp (via UdpBridge). Runs only with GUI tracking, like
// ltr_hotkeyd: ltr_udp's slave then attaches to the GUI master; started
// without one it would start a standalone ltr_server1 master of its own.
void LinuxtrackGui::startUdpStack() {
  if (udpBridge) {
    udpBridge->start();
  }
}

void LinuxtrackGui::stopUdpStack() {
  if (udpBridge) {
    udpBridge->stop();
  }
}

// Everything tied to GUI tracking: ltr_udp and ltr_hotkeyd.
void LinuxtrackGui::stopTrackingHelpers() {
  stopUdpStack();
  stopHotkeyDaemon();
}

// ltr_hotkeyd runs only with GUI tracking: started without a running master,
// its slave would start a standalone ltr_server1 master of its own.
void LinuxtrackGui::on_NativeHotkeysCheck_toggled(bool checked) {
  if (guiInit) {
    return;
  }
  QSettings settings(QString::fromLatin1("linuxtrack"),
                     QString::fromLatin1("ltr_gui"));
  settings.setValue(QString::fromLatin1("NativeHotkeys/Enabled"), checked);
  if (checked && guiTracking) {
    startHotkeyDaemon();
  } else if (!checked) {
    stopHotkeyDaemon();
  }
}

void LinuxtrackGui::on_UdpBridgeCheck_toggled(bool checked) {
  if (guiInit) {
    return;
  }
  QSettings settings(QString::fromLatin1("linuxtrack"),
                     QString::fromLatin1("ltr_gui"));
  settings.setValue(QString::fromLatin1("UDP/AutoStart"), checked);
  if (checked && guiTracking) {
    startUdpStack();
  } else if (!checked) {
    stopUdpStack();
  }
}

void LinuxtrackGui::updateUdpStatus(bool running) {
  ui.UdpStatusLabel->setText(running ? QString::fromUtf8("Status: Running")
                                     : QString::fromUtf8("Status: Stopped"));
}

void LinuxtrackGui::on_LegacyPose_stateChanged(int state) {
  if (guiInit)
    return;
  if (state == Qt::Checked) {
    ltr_int_set_use_alter(true);
    TRACKER.miscChange(MISC_ALTER, true);
  } else {
    ltr_int_set_use_alter(false);
    TRACKER.miscChange(MISC_ALTER, false);
  }
}

void LinuxtrackGui::on_LegacyRotation_stateChanged(int state) {
  if (guiInit)
    return;
  if (state == Qt::Checked) {
    ltr_int_set_use_oldrot(true);
    TRACKER.miscChange(MISC_LEGR, true);
  } else {
    ltr_int_set_use_oldrot(false);
    TRACKER.miscChange(MISC_LEGR, false);
  }
}

void LinuxtrackGui::on_TransRotDisable_stateChanged(int state) {
  if (guiInit)
    return;
  if (state == Qt::Checked) {
    ltr_int_set_tr_align(false);
    TRACKER.miscChange(MISC_ALIGN, false);
  } else {
    ltr_int_set_tr_align(true);
    TRACKER.miscChange(MISC_ALIGN, true);
  }
}

void LinuxtrackGui::on_FocalLength_valueChanged(double val) {
  if (guiInit)
    return;
  ltr_int_set_focal_length(val);
  TRACKER.miscChange(MISC_FOCAL_LENGTH, (float)val);
}

void LinuxtrackGui::on_PackageLogsButton_pressed() {
  QString fname;
  ui.PackageLogsButton->setEnabled(false);
  fname = QFileDialog::getSaveFileName(
      this, QStringLiteral("Save the package as..."), QDir::homePath(),
      QStringLiteral("Zip (*.zip)"));
  if (fname.isEmpty()) {
    return;
  }
  QStringList args;
  args << QStringLiteral("-c")
       << QStringLiteral("zip %1 /tmp/linuxtrack*").arg(fname);
  zipper.start(QStringLiteral("bash"), args);
}

void LinuxtrackGui::logsPackaged(int exitCode,
                                 QProcess::ExitStatus exitStatus) {
  (void)exitCode;
  if ((exitCode == 0) && (exitStatus == QProcess::NormalExit)) {
    infoMessage(QString::fromUtf8("Package created successfully..."));
  } else {
    warningMessage(QString::fromUtf8("Couldn't create the package!\n"
                                     "Please check that you have write access "
                                     "to the destination directory!"));
  }
  ui.PackageLogsButton->setEnabled(true);
}

#include "lal_dialog.h"

void LinuxtrackGui::onLALClicked() {
  LALDialog dlg(this);
  dlg.exec();
}

#include "moc_ltr_gui.cpp"

// Tracking controls (moved here from the tracking window).
void LinuxtrackGui::startTracking() {
  static QString sec(QString::fromUtf8("Default"));
  TRACKER.start(sec);
}

void LinuxtrackGui::on_StartButton_pressed() { startTracking(); }

void LinuxtrackGui::on_RecenterButton_pressed() { TRACKER.recenter(); }

void LinuxtrackGui::on_PauseButton_pressed() { TRACKER.pause(); }

void LinuxtrackGui::on_ResumeButton_pressed() { TRACKER.wakeup(); }

void LinuxtrackGui::on_StopButton_pressed() { TRACKER.stop(); }

void LinuxtrackGui::updateTrackingControls(int current_state) {
  bool stopped = false, paused = false;
  switch (current_state) {
  case INITIALIZING:
  case RUNNING:
    break;
  case PAUSED:
    paused = true;
    break;
  default:
    stopped = true;
    break;
  }
  ui.StartButton->setEnabled(stopped);
  ui.RecenterButton->setEnabled(!stopped && !paused);
  ui.PauseButton->setEnabled(!stopped && !paused);
  ui.ResumeButton->setEnabled(paused);
  ui.StopButton->setEnabled(!stopped);
  ui.TrackingStatus->setText(stopped  ? QString::fromUtf8("Status: Stopped")
                             : paused ? QString::fromUtf8("Status: Paused")
                                      : QString::fromUtf8("Status: Running"));
  if (trayStartStop) {
    trayStartStop->setText(stopped ? QString::fromUtf8("Start")
                                   : QString::fromUtf8("Stop"));
    trayRecenter->setEnabled(!stopped && !paused);
    trayPauseResume->setText(paused ? QString::fromUtf8("Resume")
                                    : QString::fromUtf8("Pause"));
    trayPauseResume->setEnabled(!stopped);
  }
}

// Recenter on the first frame delivered, as the tracking window used to.
void LinuxtrackGui::firstFrameRecenter(struct frame_type *frame) {
  (void)frame;
  static bool first = true;
  if (first) {
    first = false;
    TRACKER.recenter();
  }
}

void LinuxtrackGui::on_UdpSettingsButton_pressed() {
  UdpSettings dialog(udpBridge, this);
  dialog.exec();
}

void LinuxtrackGui::startHotkeyDaemon() {
  if (!ui.NativeHotkeysCheck->isChecked()) {
    return;
  }

  // Already running?
  if (hotkeyProcess && hotkeyProcess->state() != QProcess::NotRunning) {
    return;
  }

  if (!hotkeyProcess) {
    hotkeyProcess = new QProcess(this);
    connect(hotkeyProcess, &QProcess::started, this,
            &LinuxtrackGui::updateHotkeyStatus);
    connect(hotkeyProcess, &QProcess::finished, this,
            &LinuxtrackGui::updateHotkeyStatus);
    connect(hotkeyProcess, &QProcess::errorOccurred, this,
            &LinuxtrackGui::updateHotkeyStatus);
    connect(hotkeyProcess, &QProcess::errorOccurred, this,
            [](QProcess::ProcessError error) {
              qWarning() << "ltr_hotkeyd error:" << error;
            });
  }

  QString exePath =
      PrefProxy::getExecutablePath(QString::fromLatin1("ltr_hotkeyd"));

  if (!exePath.isEmpty()) {
    qDebug() << "Starting ltr_hotkeyd from:" << exePath;
    hotkeyProcess->start(exePath, QStringList());
  } else {
    qWarning() << "ltr_hotkeyd not found in any expected location";
  }
}

void LinuxtrackGui::stopHotkeyDaemon() {
  if (hotkeyProcess && hotkeyProcess->state() != QProcess::NotRunning) {
    hotkeyProcess->terminate();
    hotkeyProcess->waitForFinished(1000);
  }
}

void LinuxtrackGui::on_NativeHotkeysConfigButton_pressed() {
  // Launch ltr_hotkey_gui
  QProcess *guiProcess = new QProcess(this);
  connect(guiProcess, &QProcess::finished, guiProcess, &QObject::deleteLater);

  QString exePath =
      PrefProxy::getExecutablePath(QString::fromLatin1("ltr_hotkey_gui"));

  if (!exePath.isEmpty()) {
    guiProcess->start(exePath, QStringList());
  } else {
    QMessageBox::warning(
        this, QStringLiteral("Error"),
        QStringLiteral("Could not find ltr_hotkey_gui executable!"));
  }
}

void LinuxtrackGui::updateHotkeyStatus() {
  if (hotkeyProcess && hotkeyProcess->state() == QProcess::Running) {
    ui.NativeHotkeysStatus->setText(QString::fromUtf8("Status: Running"));
  } else if (hotkeyProcess && hotkeyProcess->state() == QProcess::Starting) {
    ui.NativeHotkeysStatus->setText(QString::fromUtf8("Status: Starting..."));
  } else {
    ui.NativeHotkeysStatus->setText(QString::fromUtf8("Status: Stopped"));
  }
}
