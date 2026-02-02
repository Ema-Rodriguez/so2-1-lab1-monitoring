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
    struct sockaddr_in udp_addr;
    bool has_udp;
} ClientInfo;

int tcp4_fd, tcp6_fd, udp4_fd, udp6_fd;
ClientInfo clients[MAX_CLIENTS];
int infection_alerts[4] = {0};
Supplies global_supplies;
mqd_t mq;
pthread_t simulation_thread;
char current_last_event[256] = "Server running normally";

void log_event_and_update(const char *msg) {
    log_event(msg);
    strncpy(current_last_event, msg, sizeof(current_last_event) - 1);
    current_last_event[sizeof(current_last_event) - 1] = '\0';
}

void close_client(int index) {
    if (clients[index].fd > 0) {
        close(clients[index].fd);
        printf("\nClient disconnected: %s\n", clients[index].hostname);
        clients[index].fd = 0;
        clients[index].authenticated = false;
        clients[index].has_udp = false;
        memset(&clients[index].udp_addr, 0, sizeof(clients[index].udp_addr));
        memset(clients[index].hostname, 0, sizeof(clients[index].hostname));
    }
}

void shutdown_server(int sig) {
    (void)sig;
    printf("\nShutting down server...\n");
    log_event_and_update("Server failure/Server shutdown. Emergency notification sent to all connected clients.");
    
    // Broadcast emergency notification via UDP to all registered clients
    const char *emerg_shutdown = "EMERGENCY_ALERT: SERVER SHUTDOWN / EMERGENCY BLACKOUT: Refuge server is closing!\n";
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].fd > 0 && clients[i].has_udp) {
            sendto(udp4_fd, emerg_shutdown, strlen(emerg_shutdown), 0,
                   (struct sockaddr *)&clients[i].udp_addr, sizeof(clients[i].udp_addr));
        }
    }
    usleep(50000); // 50ms to allow datagram dispatch

    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].fd > 0) {
            send(clients[i].fd, "Server closing\n", 15, MSG_NOSIGNAL);
            close(clients[i].fd);
            clients[i].fd = 0;
        }
    }
    
    if (simulation_thread) {
        pthread_cancel(simulation_thread);
        pthread_join(simulation_thread, NULL);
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
    struct tm t;
    localtime_r(&now, &t);
    strftime(time_buf, 100, "%a %b %d %H:%M:%S %Y", &t);
    
    cJSON *emergency = cJSON_CreateObject();
    cJSON_AddItemToObject(root, "emergency", emergency);
    cJSON_AddStringToObject(emergency, "last_keepalived", time_buf);
    cJSON_AddStringToObject(emergency, "last_event", current_last_event);
    
    char *raw = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (!raw) return NULL;

    size_t len = strlen(raw);
    char *string = malloc(len + 2);
    if (string) {
        memcpy(string, raw, len);
        string[len] = '\n';
        string[len + 1] = '\0';
    }
    free(raw);
    return string;
}

void broadcast_state() {
    char *json_data = build_state_summary();
    if (!json_data) return;
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].fd > 0 && clients[i].authenticated) {
            send(clients[i].fd, json_data, strlen(json_data), MSG_NOSIGNAL);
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
        log_event_and_update(buffer);
        if (strstr(buffer, "NORTH ENTRY")) infection_alerts[NORTH_ENTRY]++;
        else if (strstr(buffer, "EAST ENTRY")) infection_alerts[EAST_ENTRY]++;
        else if (strstr(buffer, "WEST ENTRY")) infection_alerts[WEST_ENTRY]++;
        else if (strstr(buffer, "SOUTH ENTRY")) infection_alerts[SOUTH_ENTRY]++;
        
        // Broadcast real-time emergency alert via UDP to all registered clients
        char alert_packet[MAX_ALERT_MSG + 64];
        snprintf(alert_packet, sizeof(alert_packet), "EMERGENCY_ALERT: %s\n", buffer);
        for (int i = 0; i < MAX_CLIENTS; i++) {
            if (clients[i].fd > 0 && clients[i].has_udp) {
                sendto(udp4_fd, alert_packet, strlen(alert_packet), 0,
                       (struct sockaddr *)&clients[i].udp_addr, sizeof(clients[i].udp_addr));
            }
        }
    }
}

int main() {
    signal(SIGINT, shutdown_server);
    signal(SIGTERM, shutdown_server);
    signal(SIGPIPE, SIG_IGN);
    
    tzset();
    initialize_logger();
    initialize_supplies(&global_supplies);
    
    for (int i = 0; i < MAX_CLIENTS; i++) {
        clients[i].fd = 0;
        clients[i].authenticated = false;
        clients[i].has_udp = false;
        memset(&clients[i].udp_addr, 0, sizeof(clients[i].udp_addr));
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
            
            // UDP Datagrams (Subscription management for emergency alerts)
            if (FD_ISSET(udp4_fd, &readfds)) {
                char buffer[MAX_MESSAGE_LENGTH];
                struct sockaddr_in udp_client;
                socklen_t udp_len = sizeof(udp_client);
                int n = recvfrom(udp4_fd, buffer, sizeof(buffer) - 1, 0, (struct sockaddr *)&udp_client, &udp_len);
                if (n > 0) {
                    buffer[n] = '\0';
                    buffer[strcspn(buffer, "\r\n")] = '\0';
                    
                    if (strncmp(buffer, "REGISTER ", 9) == 0) {
                        char *reg_hostname = buffer + 9;
                        bool found = false;
                        for (int i = 0; i < MAX_CLIENTS; i++) {
                            if (clients[i].fd > 0 && strcmp(clients[i].hostname, reg_hostname) == 0) {
                                memcpy(&clients[i].udp_addr, &udp_client, sizeof(udp_client));
                                clients[i].has_udp = true;
                                found = true;
                                
                                char log_msg[256];
                                snprintf(log_msg, sizeof(log_msg), "UDP alert channel registered for client (%s) at %s:%d",
                                         clients[i].hostname, inet_ntoa(udp_client.sin_addr), ntohs(udp_client.sin_port));
                                log_event(log_msg);
                                
                                const char *ack = "REGISTER_OK\n";
                                sendto(udp4_fd, ack, strlen(ack), 0, (struct sockaddr *)&udp_client, udp_len);
                                break;
                            }
                        }
                        if (!found) {
                            const char *nack = "REGISTER_FAILED\n";
                            sendto(udp4_fd, nack, strlen(nack), 0, (struct sockaddr *)&udp_client, udp_len);
                        }
                    } else if (strncmp(buffer, "UNREGISTER ", 11) == 0) {
                        char *unreg_hostname = buffer + 11;
                        for (int i = 0; i < MAX_CLIENTS; i++) {
                            if (clients[i].fd > 0 && strcmp(clients[i].hostname, unreg_hostname) == 0) {
                                clients[i].has_udp = false;
                                memset(&clients[i].udp_addr, 0, sizeof(clients[i].udp_addr));
                                char log_msg[256];
                                snprintf(log_msg, sizeof(log_msg), "UDP alert channel unregistered for client (%s)", clients[i].hostname);
                                log_event(log_msg);
                                const char *ack = "UNREGISTER_OK\n";
                                sendto(udp4_fd, ack, strlen(ack), 0, (struct sockaddr *)&udp_client, udp_len);
                                break;
                            }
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
                            // Check if hostname is already active on another client
                            bool duplicate = false;
                            for (int k = 0; k < MAX_CLIENTS; k++) {
                                if (k != i && clients[k].fd > 0 && clients[k].authenticated && strcmp(clients[k].hostname, buffer) == 0) {
                                    duplicate = true;
                                    break;
                                }
                            }
                            if (duplicate) {
                                char log_msg[256];
                                snprintf(log_msg, sizeof(log_msg), "Connection rejected: hostname '%.64s' already in use", buffer);
                                log_event(log_msg);
                                send(clients[i].fd, "DENIED: Hostname already connected\n", 35, 0);
                                close_client(i);
                                continue;
                            }

                            strncpy(clients[i].hostname, buffer, sizeof(clients[i].hostname) - 1);
                            clients[i].authenticated = true;
                            
                            char *state = build_state_summary();
                            if (state) {
                                send(clients[i].fd, state, strlen(state), 0);
                                free(state);
                            }
                        } else {
                            if (strcmp(buffer, "GET_STATE") == 0) {
                                char *state = build_state_summary();
                                if (state) {
                                    send(clients[i].fd, state, strlen(state), MSG_NOSIGNAL);
                                    free(state);
                                }
                            } else if (strcmp(clients[i].hostname, "ubuntu") == 0) {
                                supplies_from_json(&global_supplies, buffer);
                                log_event_and_update("Update of supplies from client - Authorized");
                                char *state = build_state_summary();
                                if (state) {
                                    send(clients[i].fd, state, strlen(state), MSG_NOSIGNAL);
                                    free(state);
                                }

                                // Broadcast UDP alert notification that supplies were updated
                                const char *upd_alert = "EMERGENCY_ALERT: Supplies inventory updated by administrator (ubuntu)\n";
                                for (int k = 0; k < MAX_CLIENTS; k++) {
                                    if (clients[k].fd > 0 && clients[k].has_udp) {
                                        sendto(udp4_fd, upd_alert, strlen(upd_alert), 0,
                                               (struct sockaddr *)&clients[k].udp_addr, sizeof(clients[k].udp_addr));
                                    }
                                }
                            } else {
                                log_event_and_update("Update of supplies from client - Denied invalid hostname");
                                const char *denied_msg = "DENIED: Unauthorized client. Only 'ubuntu' administrator can update supplies.\n";
                                send(clients[i].fd, denied_msg, strlen(denied_msg), MSG_NOSIGNAL);
                            }
                        }
                    }
                }
            }
        }
    }
    
    return 0;
}
