#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdbool.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <errno.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>

#define BUF_SIZE 4096

static volatile sig_atomic_t sigio_flag = 0;

/* Ham xu ly tin hieu SIGIO khi co du lieu den UDP socket */
static void sigio_handler(int signo)
{
   (void)signo;
   sigio_flag = 1;
}

/* Kiem tra chuoi chi gom chu so va it nhat mot dau cham */
static bool is_numeric_address(const char *str)
{
   if (str == NULL || *str == '\0')
      return false;

   bool has_dot = false;
   for (int i = 0; str[i] != '\0'; i++)
   {
      if (str[i] == '.')
         has_dot = true;
      else if (!isdigit((unsigned char)str[i]))
         return false;
   }
   return has_dot;
}

/* Kiem tra dia chi IPv4 hop le (4 octet, moi octet 0..255) */
static bool is_valid_ipv4(const char *str)
{
   struct in_addr addr;
   if (inet_pton(AF_INET, str, &addr) != 1)
      return false;

   int dot_count = 0;
   for (int i = 0; str[i] != '\0'; i++)
   {
      if (str[i] == '.')
         dot_count++;
   }
   return (dot_count == 3);
}

/* Phan giai ten mien <-> IP va ghi ket qua vao response */
static void resolve_query(const char *query, char *response, size_t response_size)
{
   if (query == NULL || *query == '\0')
   {
      snprintf(response, response_size, "Not found information");
      return;
   }

   /* Truong hop 1: Chuoi nhap vao la dia chi IP -> phan giai nguoc sang ten mien */
   if (is_numeric_address(query))
   {
      if (!is_valid_ipv4(query))
      {
         snprintf(response, response_size, "IP Address is invalid");
         return;
      }

      struct in_addr addr;
      inet_pton(AF_INET, query, &addr);

      struct hostent *host = gethostbyaddr((const void *)&addr, sizeof(addr), AF_INET);
      if (host == NULL || host->h_name == NULL)
      {
         snprintf(response, response_size, "Not found information");
         return;
      }

      char buf[BUF_SIZE];
      int offset = snprintf(buf, sizeof(buf), "Official name: %s\nAlias name:\n", host->h_name);
      if (host->h_aliases != NULL)
      {
         for (int i = 0; host->h_aliases[i] != NULL && offset < (int)sizeof(buf); i++)
            offset += snprintf(buf + offset, sizeof(buf) - offset, "%s\n", host->h_aliases[i]);
      }

      if (offset > 0 && buf[offset - 1] == '\n')
         buf[offset - 1] = '\0';

      snprintf(response, response_size, "%s", buf);
      return;
   }

   /* Truong hop 2: Chuoi nhap vao la ten mien -> phan giai sang dia chi IP */
   struct hostent *host = gethostbyname(query);
   if (host == NULL || host->h_addr_list == NULL || host->h_addr_list[0] == NULL)
   {
      snprintf(response, response_size, "Not found information");
      return;
   }

   char buf[BUF_SIZE];
   int offset = snprintf(buf, sizeof(buf), "Official IP: %s\nAlias IP:\n",
                         inet_ntoa(*(struct in_addr *)host->h_addr_list[0]));
   for (int i = 1; host->h_addr_list[i] != NULL && offset < (int)sizeof(buf); i++)
   {
      offset += snprintf(buf + offset, sizeof(buf) - offset, "%s\n",
                         inet_ntoa(*(struct in_addr *)host->h_addr_list[i]));
   }

   if (offset > 0 && buf[offset - 1] == '\n')
      buf[offset - 1] = '\0';

   snprintf(response, response_size, "%s", buf);
}

int main(int argc, char *argv[])
{
   /* Kiem tra tham so dong lenh (Port) */
   if (argc != 2)
   {
      fprintf(stderr, "Usage: %s Port_Number\n", argv[0]);
      exit(EXIT_FAILURE);
   }

   int port = atoi(argv[1]);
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

   /* Gan dia chi IPv4 va cong cho server */
   struct sockaddr_in servaddr;
   memset(&servaddr, 0, sizeof(servaddr));
   servaddr.sin_family      = AF_INET;
   servaddr.sin_addr.s_addr = htonl(INADDR_ANY);
   servaddr.sin_port        = htons(port);

   if (bind(sockfd, (struct sockaddr *)&servaddr, sizeof(servaddr)) < 0)
   {
      perror("bind() failed");
      close(sockfd);
      exit(EXIT_FAILURE);
   }

   /* Buoc 1 (Signal-driven I/O): Dang ky handler cho tin hieu SIGIO */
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

   /* Buoc 2: Gan tien trinh so huu nhan tin hieu SIGIO */
   if (fcntl(sockfd, F_SETOWN, getpid()) < 0)
   {
      perror("fcntl(F_SETOWN) failed");
      close(sockfd);
      exit(EXIT_FAILURE);
   }

   /* Buoc 3: Bat che do O_ASYNC va O_NONBLOCK tren UDP socket */
   int flags = fcntl(sockfd, F_GETFL, 0);
   if (flags < 0 || fcntl(sockfd, F_SETFL, flags | O_ASYNC | O_NONBLOCK) < 0)
   {
      perror("fcntl(F_SETFL) failed");
      close(sockfd);
      exit(EXIT_FAILURE);
   }

   /* Chan tam SIGIO de dung sigsuspend() cho tin hieu an toan */
   sigset_t block_mask, old_mask;
   sigemptyset(&block_mask);
   sigaddset(&block_mask, SIGIO);
   if (sigprocmask(SIG_BLOCK, &block_mask, &old_mask) < 0)
   {
      perror("sigprocmask() failed");
      close(sockfd);
      exit(EXIT_FAILURE);
   }

   printf("UDP Server (Signal-driven I/O) listening on port %d...\n", port);

   char recv_buf[BUF_SIZE];
   char resp_buf[BUF_SIZE];
   struct sockaddr_in cliaddr;

   while (1)
   {
      /* Ngu cho den khi nhan duoc tin hieu SIGIO */
      while (!sigio_flag)
         sigsuspend(&old_mask);
      sigio_flag = 0;

      /* Doc tat ca datagram dang cho trong bo dem cho toi EWOULDBLOCK */
      while (1)
      {
         socklen_t cli_len = sizeof(cliaddr);
         ssize_t n = recvfrom(sockfd, recv_buf, sizeof(recv_buf) - 1, 0,
                              (struct sockaddr *)&cliaddr, &cli_len);
         if (n < 0)
         {
            if (errno == EWOULDBLOCK || errno == EAGAIN)
               break;
            perror("recvfrom() failed");
            break;
         }

         recv_buf[n] = '\0';
         recv_buf[strcspn(recv_buf, "\r\n")] = '\0';

         /* Phan giai ten mien / IP va gui ket qua ve cho client */
         resolve_query(recv_buf, resp_buf, sizeof(resp_buf));
         printf("Query: \"%s\" ->\n%s\n\n", recv_buf, resp_buf);

         if (sendto(sockfd, resp_buf, strlen(resp_buf), 0,
                    (struct sockaddr *)&cliaddr, cli_len) < 0)
         {
            perror("sendto() failed");
         }
      }
   }

   close(sockfd);
   return 0;
}
