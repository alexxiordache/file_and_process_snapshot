#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <ctype.h>
#include <errno.h>
#include <time.h>
#include "../include/db_format.h"

int apply_lock(int fd, short type) {
    struct flock fl;
    fl.l_type = type;
    fl.l_whence = SEEK_SET;
    fl.l_start = 0;
    fl.l_len = 0;

    if (fcntl(fd, F_SETLKW, &fl) == -1) {
        perror("Eroare la aplicarea lacatului");
        return -1;
    }
    return 0;
}

void snapshot_processes(int db_fd) {
    DIR *proc_dir = opendir("/proc");
    if (!proc_dir) {
        perror("Nu pot deschide /proc");
        return;
    }

    struct dirent *entry;
    char path[512];
    char stat_buffer[2048];
    char cmdline_buffer[MAX_CMDLINE];

    while ((entry = readdir(proc_dir))) {
        if (!isdigit(entry->d_name[0])) {
            continue;
        }

        ProcRecord record;
        memset(&record, 0, sizeof(ProcRecord));
        record.pid = atoi(entry->d_name);

        snprintf(path, sizeof(path), "/proc/%s/stat", entry->d_name);
        int fd_stat = open(path, O_RDONLY);
        if (fd_stat == -1) continue; 

        ssize_t bytes_read = read(fd_stat, stat_buffer, sizeof(stat_buffer) - 1);
        close(fd_stat);
        
        if (bytes_read > 0) {
            stat_buffer[bytes_read] = '\0';
            
            // extrag numele dintre parantezele rotunde
            char *start_comm = strchr(stat_buffer, '(');
            char *end_comm = strrchr(stat_buffer, ')');
            
            if (start_comm && end_comm) {
                size_t comm_len = end_comm - start_comm - 1;
                if (comm_len >= MAX_COMM) comm_len = MAX_COMM - 1;
                strncpy(record.comm, start_comm + 1, comm_len);
                
                unsigned long utime, stime;
                long rss_pages;
                // %c = stare, %d = PPID, sarim peste campuri până la utime(14), stime(15) și rss(24)
                sscanf(end_comm + 2, "%c %d %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %lu %lu %*d %*d %*d %*d %*d %*d %*u %*u %ld", 
                       &record.state, &record.ppid, &utime, &stime, &rss_pages);                
                record.cpu_time = utime + stime;
                
                // RSS este dat în pagini de memorie, calculam in octeti cat inseamna asta
                long page_size = sysconf(_SC_PAGESIZE);
                record.rss = (uint64_t)rss_pages * page_size;
            }
        }

        snprintf(path, sizeof(path), "/proc/%s/cmdline", entry->d_name);
        int fd_cmd = open(path, O_RDONLY);
        if (fd_cmd != -1) {
            bytes_read = read(fd_cmd, cmdline_buffer, sizeof(cmdline_buffer) - 1);
            if (bytes_read > 0) {
                // cmdline e separat prin caracterul NULL. Le inlocuim cu spatiu pt a le copia in record
                for (ssize_t i = 0; i < bytes_read - 1; i++) {
                    if (cmdline_buffer[i] == '\0') cmdline_buffer[i] = ' ';
                }
                cmdline_buffer[bytes_read] = '\0';
                strncpy(record.cmdline, cmdline_buffer, MAX_CMDLINE - 1);
            }
            close(fd_cmd);
        }
        apply_lock(db_fd, F_WRLCK);

        lseek(db_fd, 0, SEEK_END);
        write(db_fd, &record, sizeof(ProcRecord));

        DBHeader header;
        lseek(db_fd, 0, SEEK_SET);
        read(db_fd, &header, sizeof(DBHeader));
        header.record_count++;
        lseek(db_fd, 0, SEEK_SET);
        write(db_fd, &header, sizeof(DBHeader));

        apply_lock(db_fd, F_UNLCK);
    }
    closedir(proc_dir);
}

int main(int argc, char *argv[]) {
    const char *db_path = "data/proc.db";
    if (argc >= 3 && strcmp(argv[1], "--db") == 0) {
        db_path = argv[2];
    }

    int fd = open(db_path, O_RDWR | O_CREAT, 0644);
    if (fd == -1) {
        perror("Eroare deschidere baza de date proc");
        return 1;
    }

    apply_lock(fd, F_WRLCK);

    DBHeader header;
    if (lseek(fd, 0, SEEK_END) == 0) {
        memset(&header, 0, sizeof(DBHeader));
        strncpy(header.magic, PRC_MAGIC, 4);
        header.format_version = FORMAT_VERSION;
        header.snapshot_state = STATE_OPEN;
        header.active_writers = 1;
        header.record_count = 0;
        header.snapshot_id = (uint64_t)time(NULL);

        
        lseek(fd, 0, SEEK_SET);
        write(fd, &header, sizeof(DBHeader));
    } else {
        lseek(fd, 0, SEEK_SET);
        read(fd, &header, sizeof(DBHeader));
        
        if (strncmp(header.magic, PRC_MAGIC, 4) != 0) {
            fprintf(stderr, "Eroare: Magic number gresit pentru proc.db!\n");
            apply_lock(fd, F_UNLCK);
            close(fd);
            return 1;
        }

        if (header.snapshot_state == STATE_SEALED) {
            fprintf(stderr, "Snapshot-ul '%s' este SEALED. Nu se mai pot adauga procese!\n", db_path);
            apply_lock(fd, F_UNLCK);
            close(fd);
            return 1;
        }

        header.active_writers++;
        lseek(fd, 0, SEEK_SET);
        write(fd, &header, sizeof(DBHeader));
    }

    apply_lock(fd, F_UNLCK);

    printf("Capturez procesele in '%s'...\n", db_path);
    snapshot_processes(fd);

    apply_lock(fd, F_WRLCK);
    lseek(fd, 0, SEEK_SET);
    read(fd, &header, sizeof(DBHeader));
    
    header.active_writers--;
    if (header.active_writers == 0)
        header.snapshot_state = STATE_SEALED;
    
    lseek(fd, 0, SEEK_SET);
    write(fd, &header, sizeof(DBHeader));
    apply_lock(fd, F_UNLCK);

    close(fd);
    printf("Snapshot procese finalizat.\n");
    return 0;
}