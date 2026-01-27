#include <arpa/inet.h>
#include <cjson/cJSON.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <stdbool.h>

#define PORT 8080
#define MAX_MESSAGE_LENGTH 2048

void interactive_menu(int sock) {
    char buffer[MAX_MESSAGE_LENGTH];
    while (1) {
        printf("\n=== Refuge Monitoring Client ===\n");
        printf("1. View Current State\n");
        printf("2. Send Supplies Update (JSON)\n");
        printf("3. Exit\n");
        printf("Choice: ");
        
        int choice;
        if (scanf("%d", &choice) != 1) {
            while(getchar() != '\n');
            continue;
        }
        
        while(getchar() != '\n');
        
        if (choice == 3) {
            break;
        } else if (choice == 1) {
            // Already receiving updates from server, wait for a message
            printf("Waiting for state broadcast...\n");
            memset(buffer, 0, sizeof(buffer));
            int valread = read(sock, buffer, MAX_MESSAGE_LENGTH);
            if (valread > 0) {
                printf("\n--- REFUGE STATE ---\n%s\n", buffer);
            }
        } else if (choice == 2) {
            printf("Enter JSON payload to update supplies:\n");
            char json_payload[1024];
            fgets(json_payload, sizeof(json_payload), stdin);
            json_payload[strcspn(json_payload, "\n")] = 0;
            
            send(sock, json_payload, strlen(json_payload), 0);
            
            memset(buffer, 0, sizeof(buffer));
            int valread = read(sock, buffer, MAX_MESSAGE_LENGTH);
            if (valread > 0) {
                printf("Server reply: %s\n", buffer);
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
        return -1;
    }

    if (connect(sock, (struct sockaddr *)&serv_addr, sizeof(serv_addr)) < 0) {
        printf("\nConnection Failed \n");
        return -1;
    }
    
    int valread = read(sock, buffer, MAX_MESSAGE_LENGTH);
    if (valread > 0 && strstr(buffer, "AUTH_REQUIRED")) {
        send(sock, hostname, strlen(hostname), 0);
    }
    
    memset(buffer, 0, sizeof(buffer));
    valread = read(sock, buffer, MAX_MESSAGE_LENGTH);
    if (valread > 0) {
        printf("\nInitial State Summary:\n%s\n", buffer);
    }
    
    interactive_menu(sock);
    
    close(sock);
    return 0;
}
