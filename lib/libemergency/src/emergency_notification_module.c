#include "emergency_notification_module.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <string.h>

static FILE *log_file = NULL;

static void current_time_str(char *buffer) {
    time_t now = time(NULL);
    struct tm t;
    localtime_r(&now, &t);
    strftime(buffer, 100, "%a %b %d %H:%M:%S %Y", &t);
}

void initialize_logger(void) {
    log_file = fopen("refuge.log", "a");
    if (log_file == NULL) {
        perror("Failed to open refuge.log");
    }
}

void log_event(const char *event) {
    if (log_file != NULL) {
        char time_buf[100];
        current_time_str(time_buf);
        fprintf(log_file, "%s, %s\n", time_buf, event);
        fflush(log_file); // Ensure it's written immediately
        
        // También imprimir en consola para verlo en tiempo real
        printf("[LOG] %s: %s\n", time_buf, event);
    }
}

void close_logger(void) {
    if (log_file != NULL) {
        fclose(log_file);
        log_file = NULL;
    }
}
