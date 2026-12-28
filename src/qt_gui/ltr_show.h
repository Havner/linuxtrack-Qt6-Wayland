#ifndef LTR_SHOW__H
#define LTR_SHOW__H

#include "ui_ltr_gui.h"
#include "ui_ltr.h"
#include <linuxtrack.h>
#include "cal.h"
#include <QThread>
#include <QCloseEvent>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QGraphicsPixmapItem>
#include <QVBoxLayout>
#include <QElapsedTimer>
#include <QString>

#include "window.h"
#include "buffering.h"
#include "prefs_link.h"

class LtrGuiForm;
class QSettings;

class CameraView : public QWidget
{
  Q_OBJECT
 public:
  CameraView(QWidget *parent = 0);
  ~CameraView();
  void redraw();
  void setProcessedView(bool processed);
 private:
  QGraphicsScene *scene;
  QGraphicsView *view;
  QGraphicsPixmapItem *item;
  QVBoxLayout *layout;
  bool processedView;
};

class LtrGuiForm : public QWidget
{
   Q_OBJECT
  public:
   LtrGuiForm(const Ui::LinuxtrackMainForm &tmp_gui, QSettings &settings);
   ~LtrGuiForm();
   void allowCloseWindow();
   void StorePrefs(QSettings &settings);
  public slots:
   void update();
   void updateFps();
    
  private slots:
   void disableCamView_stateChanged(int state);
   void disable3DView_stateChanged(int state);
   void previewModeChanged(int index);
   void stateChanged(int current_state);
   void newFrameDelivered(struct frame_type *frame);
   void on_tabWidget_currentChanged(int index);
  protected:
   void closeEvent(QCloseEvent *event);
  private:
   Ui::Ltr_gui ui;
   Window *glw;
   QTimer *timer;
   QTimer *fpsTimer;
   QElapsedTimer *stopwatch;
   CameraView *cv;
   bool allowClose;
   float fps;
   const Ui::LinuxtrackMainForm &main_gui;
   void updateCameraDiagnostics();
   void updateCameraDiagnostics(const struct frame_type *frame);
   void startPreviewTimers();
   void stopPreviewTimers();
   QString previewModeText() const;
   QString latestCameraDiag;
   QString latestCameraDiag2;
};

#endif
