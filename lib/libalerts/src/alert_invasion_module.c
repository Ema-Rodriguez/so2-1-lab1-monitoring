#include "alert_invasion_module.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <mqueue.h>

void current_datetime(char *buffer) {
    time_t now = time(NULL);
    struct tm t;
    localtime_r(&now, &t);
    strftime(buffer, 100, "%a %b %d %H:%M:%S %Y", &t);
}

void start_simulation(void) {
    const char *entries[] = {"NORTH ENTRY", "EAST ENTRY", "WEST ENTRY", "SOUTH ENTRY"};
    int n_entries = 4;
    char datetime[100];
    char log_entry[MAX_ALERT_MSG];
    char temp_log_entry[MAX_ALERT_MSG];
    
    // Open message queue (write only, non blocking)
    mqd_t mq = mq_open(MQ_ALERT_NAME, O_WRONLY | O_NONBLOCK);
    if (mq == (mqd_t)-1) {
        // Just print, we can retry in the loop
        perror("Sensor failed to open message queue");
    }

    while (1) {
        double temp = 35.0 + (rand() % 51) / 10.0;
        int entry_idx = rand() % n_entries;
        current_datetime(datetime);

        snprintf(log_entry, sizeof(log_entry), "%s, %s, %.1f", datetime, entries[entry_idx], temp);
        
        if (temp > 38.0) {
            snprintf(temp_log_entry, sizeof(temp_log_entry), "Alert of possible infection in %s", entries[entry_idx]);
            strncat(log_entry, " //Here! Quarantine!", sizeof(log_entry) - strlen(log_entry) - 1);
            
            // Retry open if it was closed or failed
            if (mq == (mqd_t)-1) {
                mq = mq_open(MQ_ALERT_NAME, O_WRONLY | O_NONBLOCK);
            }
            if (mq != (mqd_t)-1) {
                mq_send(mq, temp_log_entry, strlen(temp_log_entry) + 1, 0);
            }
        }

        // Write to log file (sensor log)
        FILE *file = fopen("entry_log.txt", "a");
        if (file != NULL) {
            fprintf(file, "%s\n", log_entry);
            fclose(file);
        }

        sleep(10);
    }
    
    if (mq != (mqd_t)-1) {
        mq_close(mq);
    }
}
