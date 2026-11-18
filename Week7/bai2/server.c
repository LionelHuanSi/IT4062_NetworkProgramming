#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>

#define MAX_ACCOUNTS 100
#define BUFFER_SIZE  1024

typedef struct {
    char user[50];
    char pass[50];
    int status;       // 1: Hoat dong, 0: Bi khoa
    int failed_count; // Dem so lan dang nhap sai lien tiep
} Account;

static Account accounts[MAX_ACCOUNTS];
static int num_accounts = 0;
static char client_user[FD_SETSIZE][50]; // Luu username dang nhap tren tung socket

void load_accounts(void) {
    FILE *f = fopen("account.txt", "r");
    if (!f) {
        printf("Khong the mo file account.txt!\n");
        exit(1);
    }
    num_accounts = 0;
    while (fscanf(f, "%49s %49s %d", accounts[num_accounts].user,
                  accounts[num_accounts].pass, &accounts[num_accounts].status) == 3) {
        accounts[num_accounts].failed_count = 0;
        num_accounts++;
        if (num_accounts >= MAX_ACCOUNTS) break;
    }
    fclose(f);
}

void save_accounts(void) {
    FILE *f = fopen("account.txt", "w");
    if (!f) return;
    for (int i = 0; i < num_accounts; i++) {
        fprintf(f, "%s %s %d\n", accounts[i].user, accounts[i].pass, accounts[i].status);
    }
    fclose(f);
}

int find_account(const char *user) {
    for (int i = 0; i < num_accounts; i++) {
        if (strcmp(accounts[i].user, user) == 0) return i;
    }
    return -1;
}

void handle_client_message(int fd, char *msg) {
    char cmd[20], user[50], pass[50], response[BUFFER_SIZE];
    int items = sscanf(msg, "%19s %49s %49s", cmd, user, pass);

    if (items >= 1 && strcmp(cmd, "LOGIN") == 0) {
        if (items < 3) {
            snprintf(response, sizeof(response), "Thieu username hoac password!\n");
        } else if (strlen(client_user[fd]) > 0) {
            snprintf(response, sizeof(response), "Cua so nay da dang nhap voi tai khoan '%s'. Vui long dang xuat truoc!\n", client_user[fd]);
        } else {
            int idx = find_account(user);
            if (idx < 0) {
                snprintf(response, sizeof(response), "Tai khoan khong ton tai!\n");
            } else if (accounts[idx].status == 0) {
                snprintf(response, sizeof(response), "Tai khoan dang bi khoa!\n");
            } else if (strcmp(accounts[idx].pass, pass) != 0) {
                accounts[idx].failed_count++;
                if (accounts[idx].failed_count >= 3) {
                    accounts[idx].status = 0;
                    save_accounts();
                    snprintf(response, sizeof(response), "Mat khau sai 3 lan lien tiep. Tai khoan da bi khoa!\n");
                    printf("[Socket %d] Tai khoan '%s' da bi khoa do nhap sai 3 lan.\n", fd, user);
                } else {
                    int remain = 3 - accounts[idx].failed_count;
                    snprintf(response, sizeof(response), "Sai mat khau! Ban con %d lan thu.\n", remain);
                }
            } else {
                accounts[idx].failed_count = 0;
                strcpy(client_user[fd], user);
                snprintf(response, sizeof(response), "Dang nhap thanh cong! Xin chao %s.\n", user);
                printf("[Socket %d] Nguoi dung '%s' dang nhap thanh cong.\n", fd, user);
            }
        }
    } else if (items >= 1 && strcmp(cmd, "LOGOUT") == 0) {
        if (strlen(client_user[fd]) == 0) {
            snprintf(response, sizeof(response), "Ban chua dang nhap tren cua so nay!\n");
        } else {
            printf("[Socket %d] Nguoi dung '%s' dang xuat.\n", fd, client_user[fd]);
            snprintf(response, sizeof(response), "Dang xuat thanh cong! Tam biet %s.\n", client_user[fd]);
            client_user[fd][0] = '\0';
        }
    } else {
        snprintf(response, sizeof(response), "Lenh khong hop le!\n");
    }

    send(fd, response, strlen(response), 0);
}

int main(int argc, char *argv[]) {
    if (argc != 2) {
        printf("Su dung: %s <Port_Number>\n", argv[0]);
        return 1;
    }

    int port = atoi(argv[1]);
    load_accounts();

    for (int i = 0; i < FD_SETSIZE; i++) {
        client_user[i][0] = '\0';
    }

    int listen_sock = socket(AF_INET, SOCK_STREAM, 0);
    if (listen_sock < 0) {
        perror("Loi tao socket");
        return 1;
    }

    int opt = 1;
    setsockopt(listen_sock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in serv_addr;
    memset(&serv_addr, 0, sizeof(serv_addr));
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_addr.s_addr = htonl(INADDR_ANY);
    serv_addr.sin_port = htons(port);

    if (bind(listen_sock, (struct sockaddr *)&serv_addr, sizeof(serv_addr)) < 0) {
        perror("Loi bind");
        close(listen_sock);
        return 1;
    }

    if (listen(listen_sock, 10) < 0) {
        perror("Loi listen");
        close(listen_sock);
        return 1;
    }

    printf("Server select() dang lang nghe tai cong %d...\n", port);

    fd_set master_fds, read_fds;
    FD_ZERO(&master_fds);
    FD_SET(listen_sock, &master_fds);
    int max_fd = listen_sock;

    while (1) {
        read_fds = master_fds;
        if (select(max_fd + 1, &read_fds, NULL, NULL, NULL) < 0) {
            continue;
        }

        for (int i = 0; i <= max_fd; i++) {
            if (!FD_ISSET(i, &read_fds)) continue;

            if (i == listen_sock) {
                struct sockaddr_in cli_addr;
                socklen_t cli_len = sizeof(cli_addr);
                int client_sock = accept(listen_sock, (struct sockaddr *)&cli_addr, &cli_len);
                if (client_sock >= 0) {
                    FD_SET(client_sock, &master_fds);
                    if (client_sock > max_fd) max_fd = client_sock;
                    client_user[client_sock][0] = '\0';
                    printf("[+] Client moi ket noi: Socket %d\n", client_sock);
                }
            } else {
                char buf[BUFFER_SIZE];
                int bytes = recv(i, buf, sizeof(buf) - 1, 0);
                if (bytes <= 0) {
                    printf("[-] Client socket %d ngat ket noi.\n", i);
                    close(i);
                    FD_CLR(i, &master_fds);
                    client_user[i][0] = '\0';
                } else {
                    buf[bytes] = '\0';
                    handle_client_message(i, buf);
                }
            }
        }
    }

    close(listen_sock);
    return 0;
}
