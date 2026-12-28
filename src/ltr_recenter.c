#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include "ipc_utils.h"
#include <ltr_srv_comm.h>

int main(int argc, char *argv[]){
  (void) argc;
  (void) argv;

  //redirect stderr to /dev/null to avoid console spamming
  fflush(stderr);
  int n = open("/dev/null", O_WRONLY);
  if(n > 0){
    dup2(n, 2);
    close(n);
  }

  int socket =  ltr_int_connect_to_socket(ltr_int_master_socket_name());
  if(socket < 0){
    //printf("Server not running!\n");
    return 1;
  }
  // Send the recenter straight to the master. A full client (ltr_init) would
  // start a slave and send an implicit wakeup, resuming a paused tracker.
  int res = ltr_int_send_message(socket, CMD_RECENTER, 0);
  ltr_int_close_socket(socket);
  return (res < 0) ? 1 : 0;
}
