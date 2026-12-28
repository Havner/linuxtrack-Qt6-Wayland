#ifndef LTR_SHOW__H
#define LTR_SHOW__H

#include "ui_ltr_gui.h"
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
   // Optional window with the tracking previews (camera view, 3D view). It is
   // created when opened and deleted when closed (Qt::WA_DeleteOnClose), so
   // the previews run only while it exists; tracking is controlled from the
   // main window.
   LtrGuiForm(QWidget *parent = nullptr);
   ~LtrGuiForm();
  public slots:
   void update();
   void updateFps();
    
  private slots:
   void previewModeChanged(int index);
   void stateChanged(int current_state);
   void newFrameDelivered(struct frame_type *frame);
   void on_tabWidget_currentChanged(int index);
  private:
   Ui::Ltr_gui ui;
   Window *glw;
   QTimer *timer;
   QTimer *fpsTimer;
   QElapsedTimer *stopwatch;
   CameraView *cv;
   float fps;
   void updateCameraDiagnostics();
   void updateCameraDiagnostics(const struct frame_type *frame);
   void startPreviewTimers();
   void stopPreviewTimers();
   QString latestCameraDiag;
   QString latestCameraDiag2;
};

#endif
