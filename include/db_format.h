#ifndef DB_FORMAT_H
#define DB_FORMAT_H

#include <stdint.h>
#include <sys/types.h>
#include <time.h>

#define IDX_MAGIC "IDX1"
#define PRC_MAGIC "PRCI"

#define STATE_OPEN 0
#define STATE_SEALED 1

#define FORMAT_VERSION 1

typedef struct {
    char magic[4];
    uint32_t format_version;
    uint64_t snapshot_id;
    uint32_t snapshot_state;
    uint32_t active_writers;
    uint64_t record_count; 
} DBHeader;

#define MAX_PATH 1024

typedef struct {
    char path[MAX_PATH];
    uint8_t type;
    uint64_t size;
    time_t mtime;
    uint32_t checksum;
    uint64_t st_dev; // pe ce partitie e
    uint64_t st_ino; // nr inode
    char symlink_target[MAX_PATH];
} FileRecord;

#define MAX_COMM 256
#define MAX_CMDLINE 1024

typedef struct {
    pid_t pid;
    pid_t ppid;
    char state;
    char comm[MAX_COMM];
    char cmdline[MAX_CMDLINE];
    uint64_t rss;
    uint64_t cpu_time;
} ProcRecord;

#endif 