/*
 * ltr_pause - pause/resume Linuxtrack tracking, the counterpart of ltr_recenter.
 *
 * Talks to the running master (ltr_gui while it tracks, or the standalone
 * ltr_server1) directly over its socket: no slave is started and no profile
 * is registered, and unlike a full client (ltr_init) it does not send the
 * implicit wakeup that would resume a paused tracker.
 *
 * Usage: ltr_pause            toggle
 *        ltr_pause --pause    pause
 *        ltr_pause --resume   resume
 */

#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "ipc_utils.h"
#include <ltr_srv_comm.h>

int main(int argc, char *argv[])
{
  uint32_t cmd = CMD_TOGGLE_PAUSE;
  if (argc > 1) {
    if (strcmp(argv[1], "--pause") == 0) {
      cmd = CMD_PAUSE;
    } else if (strcmp(argv[1], "--resume") == 0) {
      cmd = CMD_WAKEUP;
    } else {
      fprintf(stderr, "Usage: %s [--pause|--resume]\n"
                      "Without an argument, toggles pause.\n", argv[0]);
      return 2;
    }
  }

  // The ipc helpers log to stderr; keep it quiet, as ltr_recenter does.
  fflush(stderr);
  int saved_stderr = dup(2);
  int devnull = open("/dev/null", O_WRONLY);
  if (devnull >= 0) {
    dup2(devnull, 2);
    close(devnull);
  }

  int res = -1;
  int socket = ltr_int_connect_to_socket(ltr_int_master_socket_name());
  if (socket >= 0) {
    res = ltr_int_send_message(socket, cmd, 0);
    ltr_int_close_socket(socket);
  }

  if (saved_stderr >= 0) {
    dup2(saved_stderr, 2);
    close(saved_stderr);
  }
  if (socket < 0) {
    fprintf(stderr, "Linuxtrack server not running.\n");
    return 1;
  }
  return (res < 0) ? 1 : 0;
}
