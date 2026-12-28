#ifndef LTR_GUI__H
#define LTR_GUI__H

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include <QCloseEvent>
#include <QPointer>
#include <QProcess>
#include <QSystemTrayIcon>
#include <linuxtrack.h>

#include "ui_ltr.h"

class LtrGuiForm;
class LtrDevHelp;
class ModelEdit;
// class LtrTracking;
class LogView;
// class ScpForm;
class QSettings;
class HelpViewer;
class PluginInstall;
class DeviceSetup;
class ProfileSelector;
class Guardian;
class XPluginInstall;
class UdpBridge;
class QAction;

class LinuxtrackGui : public QWidget {
  Q_OBJECT
public:
  LinuxtrackGui(QWidget *parent = 0, bool autostart = false);
  ~LinuxtrackGui();

protected:
  void closeEvent(QCloseEvent *event);
public slots:
  void show();
private slots:
  void on_QuitButton_pressed();
  // void on_EditSCButton_pressed();
  void on_SaveButton_pressed();
  void on_DefaultsButton_pressed();
  void on_DiscardChangesButton_pressed();
  void on_HelpButton_pressed();
  void on_TrackingWindowButton_pressed();
  void on_LtrTab_currentChanged(int index);
  void trackerStateHandler(linuxtrack_state_type current_state);
  void on_LegacyPose_stateChanged(int state);
  void on_LegacyRotation_stateChanged(int state);
  void on_FocalLength_valueChanged(double val);
  void on_TransRotDisable_stateChanged(int state);
  void on_ViewLogButton_pressed();
  void on_XplanePluginButton_pressed();
  void on_PackageLogsButton_pressed();
  void onLALClicked();
  void logsPackaged(int exitCode, QProcess::ExitStatus exitStatus);
  void on_UdpSettingsButton_pressed();
  void startUdpStack();
  void stopUdpStack();
  void stopTrackingHelpers();
  void on_NativeHotkeysCheck_toggled(bool checked);
  void on_UdpBridgeCheck_toggled(bool checked);
  void updateUdpStatus(bool running);
  void on_NativeHotkeysConfigButton_pressed();
  void updateHotkeyStatus();
  void startTracking();
  void on_StartButton_pressed();
  void on_RecenterButton_pressed();
  void on_PauseButton_pressed();
  void on_ResumeButton_pressed();
  void on_StopButton_pressed();
  void updateTrackingControls(int current_state);
  void onTrayActivated(QSystemTrayIcon::ActivationReason reason);
  void showMainWindow();
  void quitApp();
  void firstFrameRecenter(struct frame_type *frame);

private:
  Ui::LinuxtrackMainForm ui;
  QPointer<LtrGuiForm> showWindow; // optional; deletes itself on close
  LtrDevHelp *helper;
  DeviceSetup *ds;
  ModelEdit *me;
  Guardian *grd;
  // LtrTracking *track;
  // ScpForm *sc;
  LogView *lv;
  PluginInstall *pi;
  ProfileSelector *ps;
  XPluginInstall *xpInstall;
  bool initialized;
  QSettings *gui_settings;
  void rereadPrefs();
  bool welcome;
  int news_serial;
  QProcess zipper;
  bool guiInit;
  bool showWineWarning;
  UdpBridge *udpBridge;
  QProcess *hotkeyProcess; // Owned by main window, not dialog
  bool m_autostart;
  bool guiTracking; // GUI tracking is RUNNING/PAUSED (the GUI is the master)
  bool quitting;    // close() comes from Quit, not from the window's X
  QSystemTrayIcon *trayIcon;
  QAction *trayStartStop;
  QAction *trayRecenter;
  QAction *trayPauseResume;
  void setupTray();

  void startHotkeyDaemon();
  void stopHotkeyDaemon();
};

#endif
