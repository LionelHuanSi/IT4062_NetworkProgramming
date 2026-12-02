#include <ctype.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/uio.h>
#include <unistd.h>

#define BUF_SIZE 256
#define TRUE 1
#define FALSE 0

int main(int argc, char *argv[]) {
  int i, len, rc, on = 1;
  int listen_sd, max_sd, new_sd;
  int desc_ready, end_server = FALSE;
  int close_conn;
  char buffer[BUF_SIZE];
  struct sockaddr_in addr;
  struct timeval timeout;
  fd_set master_set, working_set;

  /* Kiem tra tham so dong lenh (Port) */
  if (argc != 2) {
    fprintf(stderr, "Usage: %s Port_Number\n", argv[0]);
    exit(EXIT_FAILURE);
  }

  int port = atoi(argv[1]);
  if (port <= 0 || port > 65535) {
    fprintf(stderr, "Invalid port number\n");
    exit(EXIT_FAILURE);
  }

  /* Tao socket TCP */
  listen_sd = socket(AF_INET, SOCK_STREAM, 0);
  if (listen_sd < 0) {
    perror("socket() failed");
    exit(EXIT_FAILURE);
  }

  /* Bat che do non-blocking cho socket lang nghe */
  rc = ioctl(listen_sd, FIONBIO, (char *)&on);
  if (rc < 0) {
    perror("ioctl() failed");
    close(listen_sd);
    exit(EXIT_FAILURE);
  }

  /* Thiet lap dia chi IPv4 va cong cho server */
  memset(&addr, 0, sizeof(addr));
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_ANY);
  addr.sin_port = htons(port);

  /* Gan dia chi va cong vao socket */
  rc = bind(listen_sd, (struct sockaddr *)&addr, sizeof(addr));
  if (rc < 0) {
    perror("bind() failed");
    close(listen_sd);
    exit(EXIT_FAILURE);
  }

  /* Lang nghe ket noi tu client */
  rc = listen(listen_sd, 32);
  if (rc < 0) {
    perror("listen() failed");
    close(listen_sd);
    exit(EXIT_FAILURE);
  }

  /* Khoi tao tap socket theo doi cho select() */
  FD_ZERO(&master_set);
  max_sd = listen_sd;
  FD_SET(listen_sd, &master_set);

  printf("Server listening on port %d...\n", port);

  do {
    memcpy(&working_set, &master_set, sizeof(master_set));

    timeout.tv_sec = 3 * 60;
    timeout.tv_usec = 0;

    /* Cho su kien tren cac socket (timeout 3 phut) */
    rc = select(max_sd + 1, &working_set, NULL, NULL, &timeout);
    if (rc < 0) {
      perror("select() failed");
      break;
    }
    if (rc == 0) {
      printf("select() timed out. End program.\n");
      break;
    }

    desc_ready = rc;
    for (i = 0; i <= max_sd && desc_ready > 0; ++i) {
      if (FD_ISSET(i, &working_set)) {
        desc_ready -= 1;

        if (i == listen_sd) {
          /* Chap nhan tat ca ket noi moi dang cho */
          do {
            new_sd = accept(listen_sd, NULL, NULL);
            if (new_sd < 0) {
              if (errno != EWOULDBLOCK) {
                perror("accept() failed");
                end_server = TRUE;
              }
              break;
            }

            /* Bat non-blocking cho socket client moi */
            ioctl(new_sd, FIONBIO, (char *)&on);

            printf("New incoming connection - %d\n", new_sd);
            FD_SET(new_sd, &master_set);
            if (new_sd > max_sd)
              max_sd = new_sd;
          } while (new_sd != -1);
        } else {
          close_conn = FALSE;
          do {
            /* Nhan du lieu tu client */
            rc = recv(i, buffer, sizeof(buffer) - 1, 0);
            if (rc < 0) {
              if (errno != EWOULDBLOCK) {
                perror("recv() failed");
                close_conn = TRUE;
              }
              break;
            }
            if (rc == 0) {
              printf("Connection closed - %d\n", i);
              close_conn = TRUE;
              break;
            }

            len = rc;
            buffer[len] = '\0';
            buffer[strcspn(buffer, "\r\n")] = '\0';

            if (strlen(buffer) == 0)
              continue;

            /* Tach xau thanh chu so (digits) va chu cai (letters) */
            char digits[BUF_SIZE];
            char letters[BUF_SIZE];
            memset(digits, 0, sizeof(digits));
            memset(letters, 0, sizeof(letters));

            int d_idx = 0, l_idx = 0, valid = 1;
            for (int k = 0; buffer[k] != '\0'; k++) {
              unsigned char ch = (unsigned char)buffer[k];
              if (isdigit(ch)) {
                digits[d_idx++] = (char)ch;
              } else if (isalpha(ch)) {
                letters[l_idx++] = (char)ch;
              } else {
                valid = 0;
                break;
              }
            }

            if (!valid) {
              memset(digits, 0, sizeof(digits));
              memset(letters, 0, sizeof(letters));
              strcpy(digits, "Error");
              printf("Client %d sent: \"%s\" -> Error\n", i, buffer);
            } else {
              printf(
                  "Client %d sent: \"%s\" -> digits: \"%s\", letters: \"%s\"\n",
                  i, buffer, digits, letters);
            }

            /* Gui dong thoi 2 xau ket qua bang writev() */
            struct iovec iov[2];
            iov[0].iov_base = digits;
            iov[0].iov_len = BUF_SIZE;
            iov[1].iov_base = letters;
            iov[1].iov_len = BUF_SIZE;

            rc = (int)writev(i, iov, 2);
            if (rc < 0) {
              if (errno != EWOULDBLOCK) {
                perror("writev() failed");
                close_conn = TRUE;
                break;
              }
            }
          } while (TRUE);

          /* Dong ket noi va xoa khoi master_set neu client thoat/loi */
          if (close_conn) {
            close(i);
            FD_CLR(i, &master_set);
            if (i == max_sd) {
              while (FD_ISSET(max_sd, &master_set) == FALSE)
                max_sd -= 1;
            }
          }
        }
      }
    }
  } while (end_server == FALSE);

  /* Dong tat ca socket truoc khi thoat */
  for (i = 0; i <= max_sd; ++i) {
    if (FD_ISSET(i, &master_set))
      close(i);
  }
  return 0;
}
