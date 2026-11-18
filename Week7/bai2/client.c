#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>

#define BUFFER_SIZE 1024

int main(int argc, char *argv[]) {
    if (argc != 3) {
        printf("Su dung: %s <IP_Addr> <Port_Number>\n", argv[0]);
        return 1;
    }

    int port = atoi(argv[2]);
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) {
        perror("Loi tao socket");
        return 1;
    }

    struct sockaddr_in serv_addr;
    memset(&serv_addr, 0, sizeof(serv_addr));
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(port);

    if (inet_pton(AF_INET, argv[1], &serv_addr.sin_addr) <= 0) {
        printf("Dia chi IP khong hop le: %s\n", argv[1]);
        close(sock);
        return 1;
    }

    if (connect(sock, (struct sockaddr *)&serv_addr, sizeof(serv_addr)) < 0) {
        perror("Khong the ket noi toi server");
        close(sock);
        return 1;
    }

    printf("Ket noi toi server %s:%d thanh cong!\n", argv[1], port);

    while (1) {
        printf("\n------------- MENU -------------\n");
        printf("1. Dang nhap (Log in)\n");
        printf("2. Dang xuat (Log out)\n");
        printf("3. Thoat (Exit)\n");
        printf("Lua chon cua ban: ");
        fflush(stdout);

        char line[100];
        if (fgets(line, sizeof(line), stdin) == NULL) break;

        int choice = atoi(line);

        if (choice == 1) {
            char user[50], pass[50], msg[150];
            printf("Username: ");
            fflush(stdout);
            if (scanf("%49s", user) != 1) break;

            printf("Password: ");
            fflush(stdout);
            if (scanf("%49s", pass) != 1) break;

            // Xoa bo dem ban phim con lai
            int c;
            while ((c = getchar()) != '\n' && c != EOF);

            snprintf(msg, sizeof(msg), "LOGIN %s %s\n", user, pass);
            send(sock, msg, strlen(msg), 0);

            char res[BUFFER_SIZE];
            int n = recv(sock, res, sizeof(res) - 1, 0);
            if (n <= 0) {
                printf("Mat ket noi toi server!\n");
                break;
            }
            res[n] = '\0';
            printf("\n[Server]: %s", res);

        } else if (choice == 2) {
            send(sock, "LOGOUT\n", 7, 0);

            char res[BUFFER_SIZE];
            int n = recv(sock, res, sizeof(res) - 1, 0);
            if (n <= 0) {
                printf("Mat ket noi toi server!\n");
                break;
            }
            res[n] = '\0';
            printf("\n[Server]: %s", res);

        } else if (choice == 3) {
            printf("Dang thoat ung dung...\n");
            break;
        } else {
            printf("Lua chon khong hop le! Vui long chon 1, 2 hoac 3.\n");
        }
    }

    close(sock);
    return 0;
}
