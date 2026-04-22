#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <sys/stat.h>
#include <errno.h>
#include <time.h>
#include "../include/db_format.h"

// Functie de calcul checksum (Algoritm FNV-1a)
void calculate_checksum(const char *filepath, char *out_hash) {
    int fd = open(filepath, O_RDONLY);
    if (fd < 0) {
        snprintf(out_hash, 9, "ERR_READ");
        return;
    }

    uint32_t hash = 2166136261u;
    unsigned char buffer[4096];
    ssize_t bytes_read;

    while ((bytes_read = read(fd, buffer, sizeof(buffer))) > 0) {
        for (ssize_t i = 0; i < bytes_read; i++) {
            hash ^= buffer[i]; 
            hash *= 16777619u;
        }
    }
    close(fd);

    // pune in out_hash hash-ul convertit in hexa (caracterul x) si umple cu 0-uri pana cand sunt 8 caractere 
    snprintf(out_hash, 9, "%08x", hash);
}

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


void index_directory(const char *dir_path, int db_fd) {
    DIR *dir = opendir(dir_path);
    if (!dir) {
        perror("Eroare la deschiderea directorului");
        return;
    }

    struct dirent *entry;
    struct stat st;
    char full_path[MAX_PATH];

    while ((entry = readdir(dir))) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }
        snprintf(full_path, sizeof(full_path), "%s/%s", dir_path, entry->d_name);
        if (lstat(full_path, &st) == -1) {
            continue;
        }

        FileRecord record;
        memset(&record, 0, sizeof(FileRecord));
        strncpy(record.path, full_path, MAX_PATH - 1);
        record.size = st.st_size;
        record.mtime = st.st_mtime;
        record.st_dev = st.st_dev;
        record.st_ino = st.st_ino;

        if (S_ISREG(st.st_mode)) {
            record.type = 0;
            calculate_checksum(record.path, record.checksum);
        }
        else if (S_ISDIR(st.st_mode)) {
            record.type = 1;
            strncpy(record.checksum, "-", 33);
        }
        else if (S_ISLNK(st.st_mode)) {
            record.type = 2;
            strncpy(record.checksum, "-", 33);
            readlink(full_path, record.symlink_target, MAX_PATH - 1);
        }
        else if (S_ISFIFO(st.st_mode)) {
            record.type = 3;
            strncpy(record.checksum, "-", 33);
        }
        else {
            record.type = 255;
            strncpy(record.checksum, "-", 33);
        }

        apply_lock(db_fd, F_WRLCK); 

        lseek(db_fd, 0, SEEK_END);
        write(db_fd, &record, sizeof(FileRecord));

        // suprascriere header (incrementare record_count)
        DBHeader header;
        lseek(db_fd, 0, SEEK_SET);
        read(db_fd, &header, sizeof(DBHeader));
        header.record_count++;
        lseek(db_fd, 0, SEEK_SET);
        write(db_fd, &header, sizeof(DBHeader));
        apply_lock(db_fd, F_UNLCK);

        if (S_ISDIR(st.st_mode)) {
            index_directory(full_path, db_fd);
        }
    }
    closedir(dir);
}

int main(int argc, char *argv[]) {
    if (argc != 3 && argc != 5) {
        fprintf(stderr, "Folosire: %s --root <director_de_indexat> [--db <cale_baza_de_date>] [optional]\n", argv[0]);
        return 1;
    }
    const char *target_dir = ".";
    const char *db_path = "data/index.db";
    int has_root = 0;
    for (int i = 1; i < argc - 1; i++) {
        if (strcmp(argv[i], "--root") == 0) {
            target_dir = argv[++i];
            has_root = 1;
        } 
        else if (strcmp(argv[i], "--db") == 0)
            db_path = argv[++i];
    }
    if(!has_root) {
        fprintf(stderr, "Nu ati specificat argumentul --root, urmat de directorul ce va fi indexat");
        return 1;
    }

    int fd = open(db_path, O_RDWR | O_CREAT, 0644);
    if (fd == -1) {
        perror("Nu pot deschide baza de date");
        return 1;
    }
    apply_lock(fd, F_WRLCK);

    DBHeader header;
    if (lseek(fd, 0, SEEK_END) == 0) { // daca fisierul e gol (offset-ul de la end == 0)
        memset(&header, 0, sizeof(DBHeader));
        strncpy(header.magic, IDX_MAGIC, 4);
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
        if (strncmp(header.magic, IDX_MAGIC, 4) != 0) {
            fprintf(stderr, "Eroare: Fisierul nu este o baza de date index (Magic number gresit)!\n");
            apply_lock(fd, F_UNLCK);
            close(fd);
            return 1;
        }

        if (header.snapshot_state == STATE_SEALED) {
            fprintf(stderr, "Eroare: Snapshot-ul '%s' este SEALED. Nu se mai pot adauga fisiere!\n", db_path);
            apply_lock(fd, F_UNLCK);
            close(fd);
            return 1;
        }

        header.active_writers++;
        header.snapshot_state = STATE_OPEN;
        
        lseek(fd, 0, SEEK_SET);
        write(fd, &header, sizeof(DBHeader));
    }

    apply_lock(fd, F_UNLCK);

    printf("Indexez directorul '%s' in '%s'...\n", target_dir, db_path);
    index_directory(target_dir, fd);

    apply_lock(fd, F_WRLCK);
    lseek(fd, 0, SEEK_SET);
    read(fd, &header, sizeof(DBHeader));
    
    header.active_writers--;
    if (header.active_writers == 0) {
        header.snapshot_state = STATE_SEALED;
    }
    
    lseek(fd, 0, SEEK_SET);
    write(fd, &header, sizeof(DBHeader));
    apply_lock(fd, F_UNLCK);

    close(fd);
    printf("Indexare completa pentru '%s'.\n", target_dir);
    return 0;
}