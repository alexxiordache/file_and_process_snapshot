# FORMAT_DB - Arhitectura Bazelor de Date

## 1. Structura Header-ului
Orice baza de date (index.db sau proc.db) este versionata si incepe cu un antet fix de 32 de octeti:
- `magic` (4 bytes, char): Identificator fix pentru validarea tipului ("IDX1" pentru fisiere, "PRCI" pentru procese).
- `format_version` (4 bytes, uint32_t): Versiunea formatului binar, setata la valoarea 1.
- `snapshot_id` (8 bytes, uint64_t): Identificator unic al sesiunii de captura (ex: timestamp).
- `snapshot_state` (4 bytes, uint32_t): Starea bazei de date (0 = OPEN, 1 = SEALED).
- `active_writers` (4 bytes, uint32_t): Numarul instantelor care contribuie concurent.
- `record_count` (8 bytes, uint64_t): Numarul total de inregistrari stocate in fisier.

## 2. Structura Inregistrarilor (Records)
Inregistrarile au dimensiune fixa, permitand accesul facil si rapid la date in modul binar.

### 2.1 Baza de date de fisiere (index.db)
Limita maxima alocata pentru calea absoluta (`MAX_PATH`) este de 1024 caractere.
- `path`: Calea absoluta a fisierului (char array 1024 caractere).
- `type`: Tipul (0=Regulat, 1=Director, 2=Symlink, 3=Fifo).
- `size`: Dimensiunea continutului in octeti.
- `mtime`: Timpul ultimei modificari (timestamp Unix).
- `checksum`: Sir calculat matematic pentru a verifica daca 2 fisiere au continutul identic (9 caractere)
- `st_dev` si `st_ino`: Componentele care asigura identificarea unica a inodului pe disc.
- `symlink_target`: Tinta legaturii simbolice, fara dereferentiere recursiva.

### 2.2 Baza de date de procese (proc.db)
Limita pentru numele comenzii (`MAX_COMM`) este 256, iar pentru linia de comanda (`MAX_CMDLINE`) este 1024.
- `pid` si `ppid`: Identificatorii procesului si parintelui.
- `state`: Starea curenta a procesului (ex: 'R', 'S', 'Z').
- `comm`: Numele executabilului.
- `cmdline`: Linia de comanda trunchiata.
- `rss`: Resident Set Size (memoria fizica raportata in octeti).
- `cpu_time`: Timpul CPU total calculat.

## 3. Strategia de Actualizare
Sincronizarea pentru accesul concurent se realizeaza direct pe fisierul bazei de date, utilizand exclusiv lacate de tipul `fcntl(2)`.
- Orice operatie care modifica metadatele globale (header-ul) este protejata prin blocare exclusiva (Write Lock) pe regiunea relevanta (primii 32 de octeti).
- Pentru a asigura persistenta corecta a datelor, inregistrarile sunt adaugate secvential sub lacat exclusiv pe portiunea inregistrarii curente, prevenind coruperea in caz de concurenta masiva.

## 4. Conditii de Validitate a Bazei de Date
O baza de date este validata pentru citire daca indeplineste simultan urmatoarele criterii:
1. Identificatorul magic de la inceputul fisierului corespunde utilitarului apelat (IDX1, respectiv PRCI).
2. Nu exista scrieri partiale: dimensiunea totala a fisierului corespunde matematic ecuatiei `[Dimensiune Antet] + ([Numar Inregistrari] * [Dimensiune Structura Record])`.
3. Snapshot-ul a fost inchis corect si inregistreaza starea SEALED (1) in antet.

## 5. Regulile de Comparare (db_diff)
Compararea se face exclusiv intre snapshot-uri de acelasi tip.
- **Fisiere:** Compararea se realizeaza folosind calea absoluta (path) ca si cheie primara. O intrare este raportata ca modificata daca se inregistreaza o diferenta pe oricare dintre campurile mentionate anterior.
- **Procese:** Compararea se realizeaza dupa identificatorul PID. Pentru a filtra fluctuatiile normale ale sistemului de operare, a fost ales un prag hardware pentru Resident Set Size (RSS); un proces apare in raport ca modificat doar daca diferenta absoluta de memorie consumata intre snapshot-uri depaseste valoarea de 1 MB.