#ifndef EMERGENCY_NOTIFICATION_MODULE_H
#define EMERGENCY_NOTIFICATION_MODULE_H

void initialize_logger(void);
void log_event(const char *event);
void close_logger(void);

#endif
