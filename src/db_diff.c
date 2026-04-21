#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <math.h>

#include "../include/db_format.h"

#define RSS_DIFF_THRESHOLD (1024 * 1024)

void diff_files(int fd_old, int fd_new, DBHeader *h_old, DBHeader *h_new, FILE *out) {
    FileRecord *old_records = malloc(h_old->record_count * sizeof(FileRecord));
    FileRecord *new_records = malloc(h_new->record_count * sizeof(FileRecord));

    read(fd_old, old_records, h_old->record_count * sizeof(FileRecord));
    read(fd_new, new_records, h_new->record_count * sizeof(FileRecord));

    fprintf(out, "=== RAPORT DIFERENTE FISIERE ===\n\n");

    fprintf(out, "1. INTRARI APARUTE (In New, dar nu în Old):\n");
    for (uint64_t i = 0; i < h_new->record_count; i++) {
        int found = 0;
        for (uint64_t j = 0; j < h_old->record_count; j++) {
            if (strcmp(new_records[i].path, old_records[j].path) == 0) {
                found = 1; break;
            }
        }
        if (!found) fprintf(out, "  + %s\n", new_records[i].path);
    }

    fprintf(out, "\n2. INTRARI DISPARUTE (In Old, dar nu in New):\n");
    for (uint64_t i = 0; i < h_old->record_count; i++) {
        int found = 0;
        for (uint64_t j = 0; j < h_new->record_count; j++) {
            if (strcmp(old_records[i].path, new_records[j].path) == 0) {
                found = 1; break;
            }
        }
        if (!found) fprintf(out, "  - %s\n", old_records[i].path);
    }

    fprintf(out, "\n3. INTRARI MODIFICATE:\n");
    for (uint64_t i = 0; i < h_old->record_count; i++) {
        for (uint64_t j = 0; j < h_new->record_count; j++) {
            if (strcmp(old_records[i].path, new_records[j].path) == 0) {
                FileRecord *o = &old_records[i];
                FileRecord *n = &new_records[j];
                
                if (o->size != n->size || o->mtime != n->mtime || o->type != n->type || 
                    strcmp(o->symlink_target, n->symlink_target) || o->checksum != n->checksum) {
                        fprintf(out, "  ~ %s (", o->path);
                        if (o->size != n->size) fprintf(out, "Dimensiune schimbată; ");
                        if (o->mtime != n->mtime) fprintf(out, "Timp modificat; ");
                        fprintf(out, ")\n");
                }
                break;
            }
        }
    }
    free(old_records);
    free(new_records);
}

void diff_procs(int fd_old, int fd_new, DBHeader *h_old, DBHeader *h_new, FILE *out) {
    ProcRecord *old_records = malloc(h_old->record_count * sizeof(ProcRecord));
    ProcRecord *new_records = malloc(h_new->record_count * sizeof(ProcRecord));

    read(fd_old, old_records, h_old->record_count * sizeof(ProcRecord));
    read(fd_new, new_records, h_new->record_count * sizeof(ProcRecord));

    fprintf(out, "=== RAPORT DIFERENTE PROCESE ===\n\n");

    fprintf(out, "1. PROCESE APARUTE:\n");
    for (uint64_t i = 0; i < h_new->record_count; i++) {
        int found = 0;
        for (uint64_t j = 0; j < h_old->record_count; j++) {
            if (new_records[i].pid == old_records[j].pid) { found = 1; break; }
        }
        if (!found) fprintf(out, "  + PID: %d [%s]\n", new_records[i].pid, new_records[i].comm);
    }

    fprintf(out, "\n2. PROCESE DISPARUTE:\n");
    for (uint64_t i = 0; i < h_old->record_count; i++) {
        int found = 0;
        for (uint64_t j = 0; j < h_new->record_count; j++) {
            if (old_records[i].pid == new_records[j].pid) { found = 1; break; }
        }
        if (!found) fprintf(out, "  - PID: %d [%s]\n", old_records[i].pid, old_records[i].comm);
    }

    fprintf(out, "\n3. PROCESE MODIFICATE SEMNIFICATIV (Diferență RSS > 1MB):\n");
    for (uint64_t i = 0; i < h_old->record_count; i++) {
        for (uint64_t j = 0; j < h_new->record_count; j++) {
            if (old_records[i].pid == new_records[j].pid) {
                ProcRecord *o = &old_records[i];
                ProcRecord *n = &new_records[j];
                
                long long mem_diff = (long long)n->rss - (long long)o->rss;
                if (mem_diff < 0) mem_diff = -mem_diff;
                
                if (mem_diff > RSS_DIFF_THRESHOLD) {
                    fprintf(out, "  ~ PID: %d [%s] (Vechi: %llu bytes, Nou: %llu bytes)\n", 
                            o->pid, o->comm, (unsigned long long)o->rss, (unsigned long long)n->rss);
                }
                break;
            }
        }
    }

    free(old_records);
    free(new_records);
}

int main(int argc, char *argv[]) {
    char *file_old = NULL;
    char *file_new = NULL;
    char *file_out = NULL;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--old") == 0 && i + 1 < argc) file_old = argv[++i];
        else if (strcmp(argv[i], "--new") == 0 && i + 1 < argc) file_new = argv[++i];
        else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) file_out = argv[++i];
    }

    if (!file_old || !file_new || !file_out) {
        fprintf(stderr, "Folosire: %s --old <db_vechi> --new <db_nou> --out <fisier_raport>\n", argv[0]);
        return 1;
    }

    int fd_old = open(file_old, O_RDONLY);
    int fd_new = open(file_new, O_RDONLY);
    if (fd_old == -1 || fd_new == -1) {
        perror("Eroare la deschiderea bazelor de date");
        return 1;
    }

    DBHeader h_old, h_new;
    read(fd_old, &h_old, sizeof(DBHeader));
    read(fd_new, &h_new, sizeof(DBHeader));

    if (strncmp(h_old.magic, h_new.magic, 4) != 0) {
        fprintf(stderr, "Eroare: Bazele de date nu sunt de același tip (magic mismatch)!\n");
        return 1;
    }
    if (h_old.format_version != h_new.format_version) {
        fprintf(stderr, "Eroare: Versiunile formatului nu coincid!\n");
        return 1;
    }

    FILE *out = fopen(file_out, "w");
    if (!out) {
        perror("Eroare la crearea fisierului de raport");
        return 1;
    }

    if (strncmp(h_old.magic, IDX_MAGIC, 4) == 0) {
        diff_files(fd_old, fd_new, &h_old, &h_new, out);
    } else if (strncmp(h_old.magic, PRC_MAGIC, 4) == 0) {
        diff_procs(fd_old, fd_new, &h_old, &h_new, out);
    } else {
        fprintf(stderr, "Eroare: Tip de baza de date necunoscut!\n");
        return 1;
    }

    printf("Raport generat cu succes in '%s'.\n", file_out);

    fclose(out);
    close(fd_old);
    close(fd_new);
    return 0;
}