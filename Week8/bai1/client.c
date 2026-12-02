#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/uio.h>
#include <unistd.h>

#define BUF_SIZE 256

/**
 * @function main: Khoi tao TCP client o che do non-blocking, ket noi toi
 * server, doc xau tu ban phim gui len server va dung readv() de nhan dong thoi
 * 2 xau ket qua tra ve cho toi khi nhap xau rong.
 *
 * @param argc: So luong tham so dong lenh truyen vao chuong trinh.
 * @param argv: Mang cac chuoi tham so dong lenh (argv[1]: IP_Addr, argv[2]:
 * Port_Number).
 *
 * @return: 0 neu client ket thuc binh thuong, EXIT_FAILURE neu co loi tham so
 * hoac ket noi.
 */
int main(int argc, char *argv[]) {
  int sockfd, rc,
      on = 1; /* Socket client, bien luu ket qua tra ve, co bat non-blocking */
  struct sockaddr_in servaddr; /* IPv4, địa chỉ IP, cổng */
  char send_buf[BUF_SIZE];     /* Bo dem luu xau nguoi dung nhap tu ban phim */
  char digits[BUF_SIZE];  /* Bo dem nhan xau chu so (hoac "Error") tu server */
  char letters[BUF_SIZE]; /* Bo dem nhan xau chu cai tu server */

  /* Kiem tra nguoi dung co truyen du IP va Port hay khong */
  if (argc != 3) {
    fprintf(stderr, "Usage: %s IP_Addr Port_Number\n", argv[0]);
    exit(EXIT_FAILURE);
  }

  /* Chuyen chuoi cong sang so nguyen va kiem tra tinh hop le */
  int port = atoi(argv[2]);        /*ASCII to integer*/
  if (port <= 0 || port > 65535) { /*16bit*/
    fprintf(stderr, "Invalid port number\n");
    exit(EXIT_FAILURE);
  }

  /* Tao socket TCP (AF_INET: IPv4, SOCK_STREAM: TCP) */
  sockfd = socket(AF_INET, SOCK_STREAM, 0);
  if (sockfd < 0) {
    perror("socket() failed");
    exit(EXIT_FAILURE);
  }

  /* Xoa trang struct dia chi server va thiet lap IP/Port */
  memset(&servaddr, 0, sizeof(servaddr));
  servaddr.sin_family = AF_INET;   /* Su dung giao thuc IPv4 */
  servaddr.sin_port = htons(port); /* Host to Network Short */
  /* Chuyen chuoi IP (vd "127.0.0.1") sang dang nhi phan luu vao sin_addr */
  if (inet_pton(AF_INET, argv[1], &servaddr.sin_addr) <= 0) {
    fprintf(stderr, "Invalid IP address\n");
    close(sockfd);
    exit(EXIT_FAILURE);
  }

  /* Thiet lap ket noi TCP toi server */
  if (connect(sockfd, (struct sockaddr *)&servaddr, sizeof(servaddr)) < 0) {
    perror("connect() failed");
    close(sockfd);
    exit(EXIT_FAILURE);
  }

  /* Chuyen socket client sang che do non-blocking bang ioctl(FIONBIO) */
  rc = ioctl(sockfd, FIONBIO, (char *)&on);
  if (rc < 0) {
    perror("ioctl() failed");
    close(sockfd);
    exit(EXIT_FAILURE);
  }

  /* Vong lap nhap xau, gui len server va nhan ket qua tra ve */
  while (1) {
    printf("Input: ");
    /* Doc mot dong tu ban phim; thoat neu gap EOF */
    if (fgets(send_buf, sizeof(send_buf), stdin) == NULL)
      break;

    /* Xoa ky tu xuong dong \r hoac \n o cuoi chuoi */
    send_buf[strcspn(send_buf, "\r\n")] = '\0';
    /* Neu nguoi dung nhap xau rong thi thoat vong lap theo yeu cau de bai */
    if (strlen(send_buf) == 0)
      break;

    /* Gui xau da nhap len server */
    rc = (int)send(sockfd, send_buf, strlen(send_buf), 0);
    if (rc < 0) {
      perror("send() failed");
      break;
    }

    /* Khoi tao tap read_fds va dung select() cho toi khi socket co du lieu phan
     * hoi */
    fd_set read_fds;
    FD_ZERO(&read_fds);
    FD_SET(sockfd, &read_fds);

    rc = select(sockfd + 1, &read_fds, NULL, NULL, NULL);
    if (rc < 0) {
      perror("select() failed");
      break;
    }

    /* Xoa trang 2 bo dem truoc khi nhan du lieu moi */
    memset(digits, 0, sizeof(digits));
    memset(letters, 0, sizeof(letters));

    /* Khai bao mang iovec de nhan dong thoi 2 xau bang ham readv() */
    struct iovec iov[2];
    iov[0].iov_base = digits;  /* Ngan 0 nhan xau chu so (hoac "Error") */
    iov[0].iov_len = BUF_SIZE; /* Kich thuoc toi da BUF_SIZE byte */
    iov[1].iov_base = letters; /* Ngan 1 nhan xau chu cai */
    iov[1].iov_len = BUF_SIZE; /* Kich thuoc toi da BUF_SIZE byte */

    /* Doc dong thoi du lieu tu socket vao 2 bo dem digits va letters */
    ssize_t nread = readv(sockfd, iov, 2);
    if (nread < 0) {
      /* Neu chua san sang (EWOULDBLOCK) thi quay lai vong lap, nguoc lai bao
       * loi */
      if (errno != EWOULDBLOCK) {
        perror("readv() failed");
        break;
      }
      continue;
    }
    /* Server da dong ket noi */
    if (nread == 0) {
      printf("Server closed connection.\n");
      break;
    }

    /* Dam bao 2 chuoi luon duoc ket thuc bang ky tu null */
    digits[BUF_SIZE - 1] = '\0';
    letters[BUF_SIZE - 1] = '\0';

    /* Hien thi ket qua (chi in xau nao co noi dung) */
    if (strlen(digits) > 0)
      printf("%s\n", digits);
    if (strlen(letters) > 0)
      printf("%s\n", letters);
  }

  /* Dong socket ket noi truoc khi ket thuc chuong trinh */
  close(sockfd);
  return 0;
}
