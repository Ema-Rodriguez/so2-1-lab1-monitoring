#include <arpa/inet.h>
#include <cjson/cJSON.h>
#include <errno.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

#define PORT 8080
#define PORT_UDP 12345
#define MAX_MESSAGE_LENGTH 2048

static atomic_bool client_running = true;
static int g_udp_sock = -1;

void *udp_alert_receiver(void *arg) {
    (void)arg;
    char buffer[MAX_MESSAGE_LENGTH];
    
    while (atomic_load(&client_running)) {
        struct sockaddr_in from_addr;
        socklen_t from_len = sizeof(from_addr);
        int n = recvfrom(g_udp_sock, buffer, sizeof(buffer) - 1, 0, (struct sockaddr *)&from_addr, &from_len);
        if (n > 0) {
            buffer[n] = '\0';
            if (strncmp(buffer, "EMERGENCY_ALERT: ", 17) == 0) {
                buffer[strcspn(buffer, "\r\n")] = '\0';
                printf("\n\n🚨 [ALERTA DE EMERGENCIA UDP]: %s\n", buffer + 17);
                if (strstr(buffer, "SERVER SHUTDOWN")) {
                    printf("⚠️  El servidor central ha anunciado su cierre inmediato.\n");
                } else {
                    printf("Choice: ");
                    fflush(stdout);
                }
            }
        } else if (!atomic_load(&client_running)) {
            break;
        }
    }
    return NULL;
}

void print_pretty_json(char *buffer, const char *prefix) {
    char *line = strtok(buffer, "\n");
    while (line != NULL) {
        if (strlen(line) > 0) { 
            cJSON *json = cJSON_Parse(line);
            if (json) {
                char *pretty = cJSON_Print(json);
                printf("\n%s\n%s\n", prefix, pretty);
                free(pretty);
                cJSON_Delete(json);
            } else {
                if (strcmp(line, "AUTH_REQUIRED") != 0) {
                    if (strncmp(line, "DENIED", 6) == 0) {
                        printf("\n❌ %s\n", line);
                    } else {
                        printf("\n%s\n%s\n", prefix, line);
                    }
                }
            }
        }
        line = strtok(NULL, "\n");
    }
}

static void flush_socket(int sock) {
    char junk[1024];
    while (recv(sock, junk, sizeof(junk), MSG_DONTWAIT) > 0);
}

void interactive_menu(int sock) {
    char buffer[MAX_MESSAGE_LENGTH];
    while (atomic_load(&client_running)) {
        printf("\n=== Refuge Monitoring Client ===\n");
        printf("1. View Current State\n");
        printf("2. Send Supplies Update (JSON)\n");
        printf("3. Exit\n");
        printf("Choice: ");
        fflush(stdout);

        fd_set readfds;
        FD_ZERO(&readfds);
        FD_SET(STDIN_FILENO, &readfds);
        FD_SET(sock, &readfds);
        int max_fd = (sock > STDIN_FILENO) ? sock : STDIN_FILENO;

        int activity = select(max_fd + 1, &readfds, NULL, NULL, NULL);
        if (activity < 0) {
            if (errno == EINTR) continue;
            break;
        }

        if (FD_ISSET(sock, &readfds)) {
            char check_buf[256];
            int n = recv(sock, check_buf, sizeof(check_buf) - 1, 0);
            if (n <= 0) {
                printf("\n\n⚠️  [DESCONEXIÓN] El servidor central se ha desconectado o apagado. Saliendo del cliente...\n");
                atomic_store(&client_running, false);
                break;
            } else {
                check_buf[n] = '\0';
                printf("\n\n⚠️  [NOTIFICACIÓN DEL SERVIDOR]: %sSaliendo del cliente...\n", check_buf);
                atomic_store(&client_running, false);
                break;
            }
        }

        if (FD_ISSET(STDIN_FILENO, &readfds)) {
            char input_buf[64];
            if (!fgets(input_buf, sizeof(input_buf), stdin)) {
                break;
            }
            int choice = atoi(input_buf);

            if (choice == 3) {
                break;
            } else if (choice == 1) {
                flush_socket(sock);
                send(sock, "GET_STATE\n", 10, 0);
                memset(buffer, 0, sizeof(buffer));
                int valread = read(sock, buffer, MAX_MESSAGE_LENGTH);
                if (valread <= 0) {
                    printf("\n⚠️  [DESCONEXIÓN] El servidor se cerró antes de responder.\n");
                    atomic_store(&client_running, false);
                    break;
                }
                print_pretty_json(buffer, "--- REFUGE STATE ---");

            } else if (choice == 2) {
                int category, item_choice, amount;
                printf("\n--- Update Supplies ---\n");
                printf("1. Food\n");
                printf("2. Medicine\n");
                printf("Select category: ");
                if (scanf("%d", &category) != 1) { while(getchar() != '\n'); continue; }
                
                cJSON *root = cJSON_CreateObject();
                cJSON *cat_obj = cJSON_CreateObject();
                
                if (category == 1) {
                    cJSON_AddItemToObject(root, "food", cat_obj);
                    printf("1. Meat\n2. Vegetables\n3. Fruits\n4. Water\nSelect item: ");
                    if (scanf("%d", &item_choice) != 1) { while(getchar() != '\n'); cJSON_Delete(root); continue; }
                    printf("Enter new amount: ");
                    if (scanf("%d", &amount) != 1) { while(getchar() != '\n'); cJSON_Delete(root); continue; }
                    
                    if (item_choice == 1) cJSON_AddNumberToObject(cat_obj, "meat", amount);
                    else if (item_choice == 2) cJSON_AddNumberToObject(cat_obj, "vegetables", amount);
                    else if (item_choice == 3) cJSON_AddNumberToObject(cat_obj, "fruits", amount);
                    else if (item_choice == 4) cJSON_AddNumberToObject(cat_obj, "water", amount);
                    
                } else if (category == 2) {
                    cJSON_AddItemToObject(root, "medicine", cat_obj);
                    printf("1. Antibiotics\n2. Analgesics\n3. Bandages\nSelect item: ");
                    if (scanf("%d", &item_choice) != 1) { while(getchar() != '\n'); cJSON_Delete(root); continue; }
                    printf("Enter new amount: ");
                    if (scanf("%d", &amount) != 1) { while(getchar() != '\n'); cJSON_Delete(root); continue; }
                    
                    if (item_choice == 1) cJSON_AddNumberToObject(cat_obj, "antibiotics", amount);
                    else if (item_choice == 2) cJSON_AddNumberToObject(cat_obj, "analgesics", amount);
                    else if (item_choice == 3) cJSON_AddNumberToObject(cat_obj, "bandages", amount);
                } else {
                    printf("Invalid category.\n");
                    cJSON_Delete(root);
                    continue;
                }
                
                flush_socket(sock);
                char *json_payload = cJSON_PrintUnformatted(root);
                send(sock, json_payload, strlen(json_payload), 0);
                
                printf("\n[Sent payload: %s]\n", json_payload); 
                
                free(json_payload);
                cJSON_Delete(root);
                
                memset(buffer, 0, sizeof(buffer));
                int valread = read(sock, buffer, MAX_MESSAGE_LENGTH);
                if (valread <= 0) {
                    printf("\n⚠️  [DESCONEXIÓN] El servidor se cerró durante la actualización.\n");
                    atomic_store(&client_running, false);
                    break;
                }
                print_pretty_json(buffer, "Server reply:");
            }
        }
    }
}

int main(int argc, char *argv[]) {
    if (argc != 2) {
        printf("Usage: %s <hostname>\n", argv[0]);
        return -1;
    }
    
    char *hostname = argv[1];
    int sock = 0;
    struct sockaddr_in serv_addr;
    char buffer[MAX_MESSAGE_LENGTH] = {0};

    if ((sock = socket(AF_INET, SOCK_STREAM, 0)) < 0) {
        printf("\n Socket creation error \n");
        return -1;
    }

    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(PORT);

    if (inet_pton(AF_INET, "127.0.0.1", &serv_addr.sin_addr) <= 0) {
        printf("\nInvalid address/ Address not supported \n");
        close(sock);
        return -1;
    }

    if (connect(sock, (struct sockaddr *)&serv_addr, sizeof(serv_addr)) < 0) {
        printf("\nConnection Failed \n");
        close(sock);
        return -1;
    }
    
    int valread = read(sock, buffer, MAX_MESSAGE_LENGTH);
    if (valread > 0 && strstr(buffer, "AUTH_REQUIRED")) {
        send(sock, hostname, strlen(hostname), 0);
    }
    
    memset(buffer, 0, sizeof(buffer));
    valread = read(sock, buffer, MAX_MESSAGE_LENGTH);
    if (valread > 0) {
        if (strstr(buffer, "DENIED")) {
            printf("\n%s\n", buffer);
            close(sock);
            return 1;
        }
        print_pretty_json(buffer, "Initial State Summary:");
    }
    
    // Setup UDP alert listener with dynamic registration
    pthread_t alert_thread = 0;
    g_udp_sock = socket(AF_INET, SOCK_DGRAM, 0);
    if (g_udp_sock >= 0) {
        struct sockaddr_in serv_udp_addr;
        memset(&serv_udp_addr, 0, sizeof(serv_udp_addr));
        serv_udp_addr.sin_family = AF_INET;
        serv_udp_addr.sin_port = htons(PORT_UDP);
        inet_pton(AF_INET, "127.0.0.1", &serv_udp_addr.sin_addr);
        
        char reg_msg[128];
        snprintf(reg_msg, sizeof(reg_msg), "REGISTER %s", hostname);
        sendto(g_udp_sock, reg_msg, strlen(reg_msg), 0, (struct sockaddr *)&serv_udp_addr, sizeof(serv_udp_addr));
        
        pthread_create(&alert_thread, NULL, udp_alert_receiver, NULL);
    }
    
    interactive_menu(sock);
    
    // Clean shutdown
    atomic_store(&client_running, false);
    if (g_udp_sock >= 0) {
        struct sockaddr_in serv_udp_addr;
        memset(&serv_udp_addr, 0, sizeof(serv_udp_addr));
        serv_udp_addr.sin_family = AF_INET;
        serv_udp_addr.sin_port = htons(PORT_UDP);
        inet_pton(AF_INET, "127.0.0.1", &serv_udp_addr.sin_addr);
        
        char unreg_msg[128];
        snprintf(unreg_msg, sizeof(unreg_msg), "UNREGISTER %s", hostname);
        sendto(g_udp_sock, unreg_msg, strlen(unreg_msg), 0, (struct sockaddr *)&serv_udp_addr, sizeof(serv_udp_addr));
        
        shutdown(g_udp_sock, SHUT_RDWR);
        close(g_udp_sock);
        if (alert_thread) {
            pthread_cancel(alert_thread);
            pthread_join(alert_thread, NULL);
        }
    }
    
    close(sock);
    return 0;
}
