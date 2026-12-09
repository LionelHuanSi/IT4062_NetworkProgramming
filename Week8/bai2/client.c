#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <errno.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define BUF_SIZE 4096

static volatile sig_atomic_t sigio_flag = 0;

/* Ham xu ly tin hieu SIGIO khi co phan hoi tu UDP server */
static void sigio_handler(int signo)
{
   (void)signo;
   sigio_flag = 1;
}

int main(int argc, char *argv[])
{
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

   /* Tao UDP socket */
   int sockfd = socket(AF_INET, SOCK_DGRAM, 0);
   if (sockfd < 0)
   {
      perror("socket() failed");
      exit(EXIT_FAILURE);
   }

   /* Thiet lap dia chi server */
   struct sockaddr_in servaddr;
   memset(&servaddr, 0, sizeof(servaddr));
   servaddr.sin_family = AF_INET;
   servaddr.sin_port   = htons(port);
   if (inet_pton(AF_INET, argv[1], &servaddr.sin_addr) <= 0)
   {
      fprintf(stderr, "Invalid IP address\n");
      close(sockfd);
      exit(EXIT_FAILURE);
   }

   /* Ket noi logic UDP toi server (cho phep kiem tra loi ICMP va dung SIGIO) */
   if (connect(sockfd, (struct sockaddr *)&servaddr, sizeof(servaddr)) < 0)
   {
      perror("connect() failed");
      close(sockfd);
      exit(EXIT_FAILURE);
   }

   /* Thiet lap Signal-driven I/O: dang ky SIGIO, F_SETOWN, O_ASYNC | O_NONBLOCK */
   struct sigaction sa;
   memset(&sa, 0, sizeof(sa));
   sa.sa_handler = sigio_handler;
   sigemptyset(&sa.sa_mask);
   sa.sa_flags = 0;
   if (sigaction(SIGIO, &sa, NULL) < 0)
   {
      perror("sigaction() failed");
      close(sockfd);
      exit(EXIT_FAILURE);
   }

   if (fcntl(sockfd, F_SETOWN, getpid()) < 0)
   {
      perror("fcntl(F_SETOWN) failed");
      close(sockfd);
      exit(EXIT_FAILURE);
   }

   int flags = fcntl(sockfd, F_GETFL, 0);
   if (flags < 0 || fcntl(sockfd, F_SETFL, flags | O_ASYNC | O_NONBLOCK) < 0)
   {
      perror("fcntl(F_SETFL) failed");
      close(sockfd);
      exit(EXIT_FAILURE);
   }

   sigset_t block_mask, old_mask;
   sigemptyset(&block_mask);
   sigaddset(&block_mask, SIGIO);
   if (sigprocmask(SIG_BLOCK, &block_mask, &old_mask) < 0)
   {
      perror("sigprocmask() failed");
      close(sockfd);
      exit(EXIT_FAILURE);
   }

   char send_buf[BUF_SIZE];
   char recv_buf[BUF_SIZE];

   while (1)
   {
      /* Nhap ten mien hoac dia chi IP tu ban phim, thoat neu rong */
      printf("Input: ");
      if (fgets(send_buf, sizeof(send_buf), stdin) == NULL)
         break;

      send_buf[strcspn(send_buf, "\r\n")] = '\0';
      if (strlen(send_buf) == 0)
         break;

      sigio_flag = 0;

      /* Gui xau truy van len UDP server */
      if (sendto(sockfd, send_buf, strlen(send_buf), 0, NULL, 0) < 0)
      {
         perror("sendto() failed");
         break;
      }

      /* Cho tin hieu SIGIO bao co ket qua tra ve */
      while (!sigio_flag)
         sigsuspend(&old_mask);
      sigio_flag = 0;

      /* Doc phan hoi tu server */
      ssize_t n = recvfrom(sockfd, recv_buf, sizeof(recv_buf) - 1, 0, NULL, NULL);
      if (n < 0)
      {
         if (errno == EWOULDBLOCK || errno == EAGAIN)
            continue;
         perror("recvfrom() failed");
         break;
      }

      recv_buf[n] = '\0';
      printf("%s\n", recv_buf);
   }

   close(sockfd);
   return 0;
}
