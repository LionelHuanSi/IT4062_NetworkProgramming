#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <sys/uio.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <errno.h>

#define BUF_SIZE 256

int main(int argc, char *argv[])
{
   int sockfd, rc, on = 1;
   struct sockaddr_in servaddr;
   char send_buf[BUF_SIZE];
   char digits[BUF_SIZE];
   char letters[BUF_SIZE];

   /* Kiem tra tham so dong lenh (IP va Port) */
   if (argc != 3)
   {
      fprintf(stderr, "Usage: %s IP_Addr Port_Number\n", argv[0]);
      exit(EXIT_FAILURE);
   }

   int port = atoi(argv[2]);
   if (port <= 0 || port > 65535)
   {
      fprintf(stderr, "Invalid port number\n");
      exit(EXIT_FAILURE);
   }

   /* Tao socket TCP */
   sockfd = socket(AF_INET, SOCK_STREAM, 0);
   if (sockfd < 0)
   {
      perror("socket() failed");
      exit(EXIT_FAILURE);
   }

   /* Thiet lap dia chi IPv4 va cong cua server */
   memset(&servaddr, 0, sizeof(servaddr));
   servaddr.sin_family = AF_INET;
   servaddr.sin_port   = htons(port);
   if (inet_pton(AF_INET, argv[1], &servaddr.sin_addr) <= 0)
   {
      fprintf(stderr, "Invalid IP address\n");
      close(sockfd);
      exit(EXIT_FAILURE);
   }

   /* Ket noi toi server */
   if (connect(sockfd, (struct sockaddr *)&servaddr, sizeof(servaddr)) < 0)
   {
      perror("connect() failed");
      close(sockfd);
      exit(EXIT_FAILURE);
   }

   /* Bat che do non-blocking cho socket client */
   rc = ioctl(sockfd, FIONBIO, (char *)&on);
   if (rc < 0)
   {
      perror("ioctl() failed");
      close(sockfd);
      exit(EXIT_FAILURE);
   }

   while (1)
   {
      /* Nhap xau tu ban phim, thoat neu rong */
      printf("Input: ");
      if (fgets(send_buf, sizeof(send_buf), stdin) == NULL)
         break;

      send_buf[strcspn(send_buf, "\r\n")] = '\0';
      if (strlen(send_buf) == 0)
         break;

      /* Gui xau len server */
      rc = (int)send(sockfd, send_buf, strlen(send_buf), 0);
      if (rc < 0)
      {
         perror("send() failed");
         break;
      }

      /* Cho socket co du lieu phan hoi bang select() */
      fd_set read_fds;
      FD_ZERO(&read_fds);
      FD_SET(sockfd, &read_fds);

      rc = select(sockfd + 1, &read_fds, NULL, NULL, NULL);
      if (rc < 0)
      {
         perror("select() failed");
         break;
      }

      /* Nhan dong thoi 2 xau ket qua bang readv() */
      memset(digits, 0, sizeof(digits));
      memset(letters, 0, sizeof(letters));

      struct iovec iov[2];
      iov[0].iov_base = digits;
      iov[0].iov_len  = BUF_SIZE;
      iov[1].iov_base = letters;
      iov[1].iov_len  = BUF_SIZE;

      ssize_t nread = readv(sockfd, iov, 2);
      if (nread < 0)
      {
         if (errno != EWOULDBLOCK)
         {
            perror("readv() failed");
            break;
         }
         continue;
      }
      if (nread == 0)
      {
         printf("Server closed connection.\n");
         break;
      }

      digits[BUF_SIZE - 1]  = '\0';
      letters[BUF_SIZE - 1] = '\0';

      if (strlen(digits) > 0)
         printf("%s\n", digits);
      if (strlen(letters) > 0)
         printf("%s\n", letters);
   }

   /* Dong socket truoc khi thoat */
   close(sockfd);
   return 0;
}
