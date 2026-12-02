#include <stdio.h>      /* Thu vien nhap xuat chuan (printf, fprintf, perror) */
#include <stdlib.h>     /* Thu vien tien ich (atoi, exit, EXIT_FAILURE) */
#include <string.h>     /* Thu vien xu ly chuoi (memset, memcpy, strcpy, strlen, strcspn) */
#include <ctype.h>      /* Thu vien kiem tra ky tu (isdigit, isalpha) */
#include <unistd.h>     /* Thu vien he thong POSIX (close) */
#include <sys/ioctl.h>  /* Thu vien dieu khien thiet bi/socket (ioctl, FIONBIO) */
#include <sys/socket.h> /* Thu vien socket (socket, setsockopt, bind, listen, accept, recv) */
#include <sys/time.h>   /* Thu vien thoi gian (struct timeval) */
#include <sys/uio.h>    /* Thu vien I/O phan tan/gom cum (struct iovec, writev) */
#include <netinet/in.h> /* Thu vien dia chi Internet (struct sockaddr_in, htons, htonl, INADDR_ANY) */
#include <errno.h>      /* Thu vien ma loi he thong (errno, EWOULDBLOCK) */

#define BUF_SIZE 256    /* Kich thuoc bo dem cho moi xau gui/nhan */
#define TRUE     1      /* Hang gia tri dung */
#define FALSE    0      /* Hang gia tri sai */

/**
 * @function main: Khoi tao TCP server o che do non-blocking ket hop select(),
 *                 tiep nhan chuoi tu client, tach thanh 2 xau chu so va chu cai
 *                 (hoac bao "Error" neu co ky tu khac) roi gui dong thoi qua writev().
 *
 * @param argc: So luong tham so dong lenh truyen vao chuong trinh.
 * @param argv: Mang cac chuoi tham so dong lenh (argv[1] la Port_Number).
 *
 * @return: 0 neu server ket thuc binh thuong, EXIT_FAILURE neu co loi khoi tao.
 */
int main(int argc, char *argv[])
{
   int    i, len, rc, on = 1;               /* Bien dem, do dai du lieu, ma tra ve, co bat non-blocking */
   int    listen_sd, max_sd, new_sd;        /* Socket lang nghe, gia tri fd lon nhat, socket client moi */
   int    desc_ready, end_server = FALSE;   /* So socket san sang, co dung server */
   int    close_conn;                       /* Co danh dau can dong ket noi client hien tai */
   char   buffer[BUF_SIZE];                 /* Bo dem luu du lieu nhan tu client */
   struct sockaddr_in   addr;               /* Cau truc luu dia chi IP va cong cua server */
   struct timeval       timeout;            /* Cau truc quy dinh thoi gian cho toi da cua select() */
   fd_set               master_set, working_set; /* Tap hop socket goc va tap hop tam cho select() */

   /* Kiem tra nguoi dung co truyen dung 1 tham so cong hay khong */
   if (argc != 2)
   {
      fprintf(stderr, "Usage: %s Port_Number\n", argv[0]);
      exit(EXIT_FAILURE);
   }

   /* Chuyen chuoi tham so cong sang so nguyen va kiem tra tinh hop le */
   int port = atoi(argv[1]);
   if (port <= 0 || port > 65535)
   {
      fprintf(stderr, "Invalid port number\n");
      exit(EXIT_FAILURE);
   }

   /* Tao socket TCP (AF_INET: IPv4, SOCK_STREAM: TCP) */
   listen_sd = socket(AF_INET, SOCK_STREAM, 0);
   if (listen_sd < 0)
   {
      perror("socket() failed");
      exit(EXIT_FAILURE);
   }

   /* Cho phep tai su dung lai dia chi/cong ngay sau khi tat server */
   rc = setsockopt(listen_sd, SOL_SOCKET, SO_REUSEADDR, (char *)&on, sizeof(on));
   if (rc < 0)
   {
      perror("setsockopt() failed");
      close(listen_sd);
      exit(EXIT_FAILURE);
   }

   /* Chuyen socket lang nghe sang che do non-blocking bang ioctl(FIONBIO) */
   rc = ioctl(listen_sd, FIONBIO, (char *)&on);
   if (rc < 0)
   {
      perror("ioctl() failed");
      close(listen_sd);
      exit(EXIT_FAILURE);
   }

   /* Xoa trang struct dia chi va thiet lap thong tin IP/Port cho server */
   memset(&addr, 0, sizeof(addr));
   addr.sin_family      = AF_INET;          /* Su dung giao thuc IPv4 */
   addr.sin_addr.s_addr = htonl(INADDR_ANY);/* Lang nghe tren tat ca card mang cua may */
   addr.sin_port        = htons(port);      /* Chuyen so cong sang thu tu byte mang */

   /* Gan dia chi IP va cong vao socket lang nghe */
   rc = bind(listen_sd, (struct sockaddr *)&addr, sizeof(addr));
   if (rc < 0)
   {
      perror("bind() failed");
      close(listen_sd);
      exit(EXIT_FAILURE);
   }

   /* Bat trang thai lang nghe ket noi voi hang doi toi da 32 ket noi */
   rc = listen(listen_sd, 32);
   if (rc < 0)
   {
      perror("listen() failed");
      close(listen_sd);
      exit(EXIT_FAILURE);
   }

   /* Khoi tao tap hop master_set va dua listen_sd vao de theo doi */
   FD_ZERO(&master_set);
   max_sd = listen_sd;                      /* Luu fd lon nhat hien tai de truyen cho select() */
   FD_SET(listen_sd, &master_set);

   printf("Server listening on port %d...\n", port);

   /* Vong lap chinh cho su kien ket noi hoac du lieu den tren cac socket */
   do
   {
      /* Sao chep master_set sang working_set vi select() se sua doi tap hop nay */
      memcpy(&working_set, &master_set, sizeof(master_set));

      /* Thiet lap timeout 3 phut cho moi lan goi select() */
      timeout.tv_sec  = 3 * 60;
      timeout.tv_usec = 0;

      /* Doi cho den khi co it nhat 1 socket san sang doc hoac het timeout */
      rc = select(max_sd + 1, &working_set, NULL, NULL, &timeout);
      if (rc < 0)
      {
         perror("select() failed");
         break;
      }
      if (rc == 0)
      {
         printf("select() timed out. End program.\n");
         break;
      }

      /* So luong socket dang san sang duoc select() tra ve */
      desc_ready = rc;
      for (i = 0; i <= max_sd && desc_ready > 0; ++i)
      {
         /* Kiem tra socket i co nam trong danh sach san sang hay khong */
         if (FD_ISSET(i, &working_set))
         {
            desc_ready -= 1;                /* Giam bien dem so socket con lai can xu ly */

            /* Truong hop 1: Socket lang nghe co ket noi moi tu client */
            if (i == listen_sd)
            {
               do
               {
                  /* Chap nhan ket noi moi (tra ve -1 va EWOULDBLOCK neu da het) */
                  new_sd = accept(listen_sd, NULL, NULL);
                  if (new_sd < 0)
                  {
                     if (errno != EWOULDBLOCK)
                     {
                        perror("accept() failed");
                        end_server = TRUE;
                     }
                     break;
                  }

                  /* Bat che do non-blocking cho socket moi duoc chap nhan */
                  ioctl(new_sd, FIONBIO, (char *)&on);

                  printf("New incoming connection - %d\n", new_sd);
                  /* Them socket moi vao tap master_set de theo doi */
                  FD_SET(new_sd, &master_set);
                  if (new_sd > max_sd)
                     max_sd = new_sd;       /* Cap nhat max_sd neu can */
               } while (new_sd != -1);
            }
            /* Truong hop 2: Socket cua mot client da ket noi co du lieu gui den */
            else
            {
               close_conn = FALSE;
               do
               {
                  /* Nhan du lieu tu client (non-blocking) */
                  rc = recv(i, buffer, sizeof(buffer) - 1, 0);
                  if (rc < 0)
                  {
                     /* EWOULDBLOCK nghia la da doc het du lieu trong bo dem, khong phai loi */
                     if (errno != EWOULDBLOCK)
                     {
                        perror("recv() failed");
                        close_conn = TRUE;
                     }
                     break;
                  }
                  /* rc == 0 nghia la client da chu dong dong ket noi */
                  if (rc == 0)
                  {
                     printf("Connection closed - %d\n", i);
                     close_conn = TRUE;
                     break;
                  }

                  /* Gan ky tu ket thuc chuoi va xoa ky tu xuong dong \r\n neu co */
                  len = rc;
                  buffer[len] = '\0';
                  buffer[strcspn(buffer, "\r\n")] = '\0';

                  /* Bo qua neu chuoi rong */
                  if (strlen(buffer) == 0)
                     continue;

                  /* Khoi tao 2 mang luu xau chu so va xau chu cai */
                  char digits[BUF_SIZE];
                  char letters[BUF_SIZE];
                  memset(digits, 0, sizeof(digits));
                  memset(letters, 0, sizeof(letters));

                  int d_idx = 0, l_idx = 0, valid = 1;
                  /* Duyet tung ky tu trong xau nhan duoc de phan loai */
                  for (int k = 0; buffer[k] != '\0'; k++)
                  {
                     unsigned char ch = (unsigned char)buffer[k];
                     if (isdigit(ch))
                     {
                        digits[d_idx++] = (char)ch;   /* Ky tu so -> dua vao mang digits */
                     }
                     else if (isalpha(ch))
                     {
                        letters[l_idx++] = (char)ch;  /* Ky tu chu -> dua vao mang letters */
                     }
                     else
                     {
                        valid = 0;          /* Co ky tu khac -> khong hop le */
                        break;
                     }
                  }

                  /* Neu khong hop le thi dat thong bao "Error" vao digits */
                  if (!valid)
                  {
                     memset(digits, 0, sizeof(digits));
                     memset(letters, 0, sizeof(letters));
                     strcpy(digits, "Error");
                     printf("Client %d sent: \"%s\" -> Error\n", i, buffer);
                  }
                  else
                  {
                     printf("Client %d sent: \"%s\" -> digits: \"%s\", letters: \"%s\"\n",
                            i, buffer, digits, letters);
                  }

                  /* Dong goi 2 xau vao mang cau truc iovec de gui dong thoi */
                  struct iovec iov[2];
                  iov[0].iov_base = digits;           /* Phan tu 0 tro toi xau chu so (hoac "Error") */
                  iov[0].iov_len  = BUF_SIZE;         /* Do dai co dinh BUF_SIZE byte */
                  iov[1].iov_base = letters;          /* Phan tu 1 tro toi xau chu cai */
                  iov[1].iov_len  = BUF_SIZE;         /* Do dai co dinh BUF_SIZE byte */

                  /* Gui dong thoi ca 2 xau ve cho client bang ham writev() */
                  rc = (int)writev(i, iov, 2);
                  if (rc < 0)
                  {
                     if (errno != EWOULDBLOCK)
                     {
                        perror("writev() failed");
                        close_conn = TRUE;
                        break;
                     }
                  }
               } while (TRUE);

               /* Neu client da ngat ket noi hoac gap loi thi dong socket va xoa khoi master_set */
               if (close_conn)
               {
                  close(i);
                  FD_CLR(i, &master_set);
                  /* Cap nhat lai max_sd neu socket vua dong la socket lon nhat */
                  if (i == max_sd)
                  {
                     while (FD_ISSET(max_sd, &master_set) == FALSE)
                        max_sd -= 1;
                  }
               }
            }
         }
      }
   } while (end_server == FALSE);

   /* Dong tat ca cac socket con mo truoc khi thoat chuong trinh */
   for (i = 0; i <= max_sd; ++i)
   {
      if (FD_ISSET(i, &master_set))
         close(i);
   }
   return 0;
}
