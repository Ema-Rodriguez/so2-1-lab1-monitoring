#include "alert_invasion_module.h"
#include "emergency_notification_module.h"
#include "supplies_data_module.h"
#include <arpa/inet.h>
#include <cjson/cJSON.h>
#include <errno.h>
#include <fcntl.h>
#include <mqueue.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#define PORT_TCP 8080
#define PORT_UDP 12345
#define MAX_CLIENTS 30
#define MAX_MESSAGE_LENGTH 1024

#define NORTH_ENTRY 0
#define EAST_ENTRY 1
#define WEST_ENTRY 2
#define SOUTH_ENTRY 3

typedef struct {
    int fd;
    bool authenticated;
    char hostname[64];
} ClientInfo;

int tcp4_fd, tcp6_fd, udp4_fd, udp6_fd;
ClientInfo clients[MAX_CLIENTS];
int infection_alerts[4] = {0};
Supplies global_supplies;
mqd_t mq;
pthread_t simulation_thread;

void close_client(int index) {
    if (clients[index].fd > 0) {
        send(clients[index].fd, "Server closing\n", 15, 0);
        shutdown(clients[index].fd, SHUT_RDWR);
        close(clients[index].fd);
        printf("\nClient disconnected: %s\n", clients[index].hostname);
        clients[index].fd = 0;
        clients[index].authenticated = false;
        memset(clients[index].hostname, 0, sizeof(clients[index].hostname));
    }
}

void shutdown_server(int sig) {
    (void)sig;
    printf("\nShutting down server...\n");
    log_event("Server failure/Server shutdown. Emergency notification sent to all connected clients.");
    
    for (int i = 0; i < MAX_CLIENTS; i++) {
        close_client(i);
    }
    
    if (tcp4_fd > 0) close(tcp4_fd);
    if (tcp6_fd > 0) close(tcp6_fd);
    if (udp4_fd > 0) close(udp4_fd);
    if (udp6_fd > 0) close(udp6_fd);
    
    if (mq != (mqd_t)-1) {
        mq_close(mq);
        mq_unlink(MQ_ALERT_NAME);
    }
    close_logger();
    exit(0);
}

void *simulation_wrapper(void *arg) {
    (void)arg;
    start_simulation();
    return NULL;
}

char *build_state_summary() {
    cJSON *root = cJSON_CreateObject();
    cJSON *alerts = cJSON_CreateObject();
    
    cJSON_AddItemToObject(root, "alerts", alerts);
    cJSON_AddNumberToObject(alerts, "north_entry", infection_alerts[NORTH_ENTRY]);
    cJSON_AddNumberToObject(alerts, "east_entry", infection_alerts[EAST_ENTRY]);
    cJSON_AddNumberToObject(alerts, "west_entry", infection_alerts[WEST_ENTRY]);
    cJSON_AddNumberToObject(alerts, "south_entry", infection_alerts[SOUTH_ENTRY]);
    
    char *supplies_json_str = supplies_to_json(&global_supplies);
    cJSON *supplies_json = cJSON_Parse(supplies_json_str);
    cJSON_AddItemToObject(root, "supplies", supplies_json);
    free(supplies_json_str);
    
    char time_buf[100];
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    strftime(time_buf, 100, "%a %b %d %H:%M:%S %Y", t);
    
    cJSON *emergency = cJSON_CreateObject();
    cJSON_AddItemToObject(root, "emergency", emergency);
    cJSON_AddStringToObject(emergency, "last_keepalived", time_buf);
    cJSON_AddStringToObject(emergency, "last_event", "Server running normally");
    
    char *string = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return string;
}

void broadcast_state() {
    char *json_data = build_state_summary();
    strcat(json_data, "\n");
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].fd > 0 && clients[i].authenticated) {
            send(clients[i].fd, json_data, strlen(json_data), 0);
        }
    }
    free(json_data);
}

int setup_socket(int domain, int type, int port) {
    int fd = socket(domain, type, 0);
    if (fd < 0) {
        perror("Socket creation failed");
        return -1;
    }
    
    int opt = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    
    if (domain == AF_INET6) {
        int no = 0;
        setsockopt(fd, IPPROTO_IPV6, IPV6_V6ONLY, &no, sizeof(no));
    }

    struct sockaddr_storage addr;
    memset(&addr, 0, sizeof(addr));
    if (domain == AF_INET) {
        struct sockaddr_in *addr4 = (struct sockaddr_in *)&addr;
        addr4->sin_family = AF_INET;
        addr4->sin_addr.s_addr = INADDR_ANY;
        addr4->sin_port = htons(port);
    } else {
        struct sockaddr_in6 *addr6 = (struct sockaddr_in6 *)&addr;
        addr6->sin6_family = AF_INET6;
        addr6->sin6_addr = in6addr_any;
        addr6->sin6_port = htons(port);
    }

    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("Bind failed");
        return -1;
    }
    
    if (type == SOCK_STREAM && listen(fd, 10) < 0) {
        perror("Listen failed");
        return -1;
    }
    
    return fd;
}

void process_mq() {
    char buffer[MAX_ALERT_MSG];
    unsigned int prio;
    while (mq_receive(mq, buffer, MAX_ALERT_MSG, &prio) >= 0) {
        log_event(buffer);
        if (strstr(buffer, "NORTH ENTRY")) infection_alerts[NORTH_ENTRY]++;
        else if (strstr(buffer, "EAST ENTRY")) infection_alerts[EAST_ENTRY]++;
        else if (strstr(buffer, "WEST ENTRY")) infection_alerts[WEST_ENTRY]++;
        else if (strstr(buffer, "SOUTH ENTRY")) infection_alerts[SOUTH_ENTRY]++;
        
        broadcast_state();
    }
}

int main() {
    signal(SIGINT, shutdown_server);
    signal(SIGTERM, shutdown_server);
    
    initialize_logger();
    initialize_supplies(&global_supplies);
    
    for (int i = 0; i < MAX_CLIENTS; i++) {
        clients[i].fd = 0;
        clients[i].authenticated = false;
        memset(clients[i].hostname, 0, sizeof(clients[i].hostname));
    }
    
    // Setup IPC POSIX Message Queue
    struct mq_attr attr;
    attr.mq_flags = 0;
    attr.mq_maxmsg = 10;
    attr.mq_msgsize = MAX_ALERT_MSG;
    attr.mq_curmsgs = 0;
    
    mq_unlink(MQ_ALERT_NAME);
    mq = mq_open(MQ_ALERT_NAME, O_CREAT | O_RDONLY | O_NONBLOCK, 0644, &attr);
    if (mq == (mqd_t)-1) {
        perror("Server failed to create message queue");
        exit(EXIT_FAILURE);
    }
    
    pthread_create(&simulation_thread, NULL, simulation_wrapper, NULL);
    
    tcp4_fd = setup_socket(AF_INET, SOCK_STREAM, PORT_TCP);
    udp4_fd = setup_socket(AF_INET, SOCK_DGRAM, PORT_UDP);
    
    fd_set readfds;
    int max_sd;
    
    printf("Server listening on ports TCP %d and UDP %d\n", PORT_TCP, PORT_UDP);
    log_event("Server started");

    while (1) {
        FD_ZERO(&readfds);
        FD_SET(tcp4_fd, &readfds);
        FD_SET(udp4_fd, &readfds);
        max_sd = (tcp4_fd > udp4_fd) ? tcp4_fd : udp4_fd;
        
        for (int i = 0; i < MAX_CLIENTS; i++) {
            if (clients[i].fd > 0) {
                FD_SET(clients[i].fd, &readfds);
                if (clients[i].fd > max_sd) {
                    max_sd = clients[i].fd;
                }
            }
        }
        
        struct timeval timeout;
        timeout.tv_sec = 1; // 1 second timeout to poll MQ periodically
        timeout.tv_usec = 0;
        
        int activity = select(max_sd + 1, &readfds, NULL, NULL, &timeout);
        
        if ((activity < 0) && (errno != EINTR)) {
            perror("select error");
        }
        
        process_mq(); // Poll for IPC messages
        
        if (activity > 0) {
            // New TCP connection
            if (FD_ISSET(tcp4_fd, &readfds)) {
                struct sockaddr_in address;
                socklen_t addrlen = sizeof(address);
                int new_socket = accept(tcp4_fd, (struct sockaddr *)&address, &addrlen);
                
                if (new_socket >= 0) {
                    for (int i = 0; i < MAX_CLIENTS; i++) {
                        if (clients[i].fd == 0) {
                            clients[i].fd = new_socket;
                            send(new_socket, "AUTH_REQUIRED\n", 14, 0);
                            
                            char log_msg[256];
                            snprintf(log_msg, sizeof(log_msg), "Connection from new client (%s)", inet_ntoa(address.sin_addr));
                            log_event(log_msg);
                            break;
                        }
                    }
                }
            }
            
            // Client messages
            for (int i = 0; i < MAX_CLIENTS; i++) {
                if (clients[i].fd > 0 && FD_ISSET(clients[i].fd, &readfds)) {
                    char buffer[MAX_MESSAGE_LENGTH];
                    memset(buffer, 0, sizeof(buffer));
                    int valread = read(clients[i].fd, buffer, MAX_MESSAGE_LENGTH);
                    
                    if (valread <= 0) {
                        char log_msg[256];
                        snprintf(log_msg, sizeof(log_msg), "Connection close from client (%s)", clients[i].hostname);
                        log_event(log_msg);
                        close_client(i);
                    } else {
                        buffer[strcspn(buffer, "\r\n")] = 0;
                        
                        if (!clients[i].authenticated) {
                            strncpy(clients[i].hostname, buffer, sizeof(clients[i].hostname) - 1);
                            clients[i].authenticated = true;
                            
                            char *state = build_state_summary();
                            strcat(state, "\n");
                            send(clients[i].fd, state, strlen(state), 0);
                            free(state);
                        } else {
                            // Only ubuntu can update
                            if (strcmp(clients[i].hostname, "ubuntu") == 0) {
                                supplies_from_json(&global_supplies, buffer);
                                log_event("Update of supplies from client - Authorized");
                                broadcast_state();
                            } else {
                                log_event("Update of supplies from client - Denied invalid hostname");
                                send(clients[i].fd, "DENIED\n", 7, 0);
                            }
                        }
                    }
                }
            }
        }
    }
    
    return 0;
}
