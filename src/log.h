#ifndef LOG_H
#define LOG_H

#define DATA_DIR "/data/catppuccin-ps5"

void log_line(const char *format, ...) __attribute__((format(printf, 1, 2)));

#endif
