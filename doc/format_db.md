# DOCUMENTATIE TEHNICA SI MANUAL DE UTILIZARE - TEMA 3

## 1. Prezentare Generala a Proiectului
Acest proiect implementeaza o platforma de monitorizare a sistemului de fisiere si a proceselor rulante. Sistemul este capabil sa genereze "snapshot-uri" ale starii curente si sa le stocheze in baze de date binare personalizate. Proiectul suporta executie concurenta, utilizand mecanisme de blocare la nivel de fisier pentru a garanta integritatea datelor cand mai multe instante scriu simultan.

Proiectul este alcatuit din trei componente (module executabile) principale:
1. **fileops_indexer**: Parcurge recursiv un director si extrage metadatele fisierelor.
2. **proc_snapshot**: Fotografiza starea proceselor active din sistem (`/proc`).
3. **db_diff**: Compara doua baze de date binare de acelasi tip si raporteaza diferentele (fisiere modificate, procese cu fluctuatii de memorie).

---

## 2. Manual de Utilizare (Prin intermediul fileops.sh)
Interactiunea cu componentele proiectului se face exclusiv prin intermediul utilitarului de orchestrare `tools/fileops.sh`. Acesta asigura o executie consistenta, indiferent de directorul curent din care este apelat.

### Comenzi disponibile:
* **Initializare mediu:** Creeaza structura de directoare necesara (bin, src, data, logs, reports, tmp, tests, doc, tools).
  `./tools/fileops.sh init`

* **Compilare (Build):** Descopera automat toate fisierele sursa (`.c`) din `src` si le compileaza in executabile in `bin/`, aplicand flag-uri pentru avertismente si debugging (`-Wall -Wextra -g`).
  `./tools/fileops.sh build`

* **Rulare Utilitare:** Lanseaza un modul executabil specific, specificand direct argumentele necesare.
  `./tools/fileops.sh run fileops_indexer --root src --db data/index.db`
  `./tools/fileops.sh run proc_snapshot --db data/proc.db`
  `./tools/fileops.sh run db_diff --old data/index_old.db --new data/index_new.db --out reports/diff.txt`

* **Testare:** Ruleaza intreaga suita de validare si teste de concurenta din directorul `tests/`, generand rapoarte de trecere in directorul `reports/`.
  `./tools/fileops.sh test`

* **Curatare:** Sterge artefactele rezultate in urma compilarii, fisierele temporare, bazele de date si rapoartele anterioare.
  `./tools/fileops.sh clean`

---

## 3. FORMAT_DB - Arhitectura Bazelor de Date

### 3.1 Structura Header-ului
Orice baza de date (index.db sau proc.db) este versionata si incepe cu un antet fix de 32 de octeti:
- `magic` (4 bytes, char): Identificator fix pentru validarea tipului ("IDX1" pentru fisiere, "PRCI" pentru procese).
- `format_version` (4 bytes, uint32_t): Versiunea formatului binar, setata la valoarea 1.
- `snapshot_id` (8 bytes, uint64_t): Identificator unic, dat de timestamp-ul la care este creata baza de date.
- `snapshot_state` (4 bytes, uint32_t): Starea bazei de date (0 = OPEN, 1 = SEALED).
- `active_writers` (4 bytes, uint32_t): Numarul instantelor care contribuie concurent.
- `record_count` (8 bytes, uint64_t): Numarul total de inregistrari stocate in fisier.

### 3.2 Structura Inregistrarilor (Records)
Inregistrarile au dimensiune fixa, permitand accesul facil si rapid la date in modul binar.

#### 3.2.1 Baza de date de fisiere (index.db)
Limita maxima alocata pentru calea absoluta (`MAX_PATH`) este de 1024 caractere.
- `path`: Calea absoluta a fisierului (char array 1024 caractere).
- `type`: Tipul (0=Regulat, 1=Director, 2=Symlink, 3=Fifo).
- `size`: Dimensiunea continutului in octeti.
- `mtime`: Timpul ultimei modificari (timestamp Unix).
- `checksum`: Sir (9 caractere) calculat matematic (algoritm hash) pentru a verifica daca 2 fisiere au continutul identic. Aceasta amprenta digitala este cruciala in logica de verificare (diff), deoarece permite detectarea fisierelor modificate chiar si in situatiile exceptionale in care dimensiunea in octeti si timpul de modificare raman aceleasi sau sunt manipulate intentionat, calculand o valoare de 8 caractere in baza 16 (32 biti) in functie de continutul acestuia.
- `st_dev` si `st_ino`: Componentele care asigura identificarea unica a inodului pe disc.
- `symlink_target`: Tinta legaturii simbolice, fara dereferentiere recursiva.

#### 3.2.2 Baza de date de procese (proc.db)
Limita pentru numele comenzii (`MAX_COMM`) este 256, iar pentru linia de comanda (`MAX_CMDLINE`) este 1024.
- `pid` si `ppid`: Identificatorii procesului si parintelui.
- `state`: Starea curenta a procesului (ex: 'R', 'S', 'Z').
- `comm`: Numele executabilului.
- `cmdline`: Linia de comanda trunchiata.
- `rss`: Resident Set Size (memoria fizica raportata in octeti).
- `cpu_time`: Timpul CPU total calculat.

### 3.3 Strategia de Actualizare
Sincronizarea pentru accesul concurent se realizeaza direct pe fisierul bazei de date, utilizand exclusiv lacate de tipul `fcntl(2)`.
- Orice operatie care modifica metadatele globale (header-ul) este protejata prin blocare exclusiva (Write Lock) pe regiunea relevanta (primii 32 de octeti).
- Pentru a asigura persistenta corecta a datelor, inregistrarile sunt adaugate secvential sub lacat exclusiv pe portiunea inregistrarii curente, prevenind coruperea in caz de concurenta masiva.

### 3.4 Conditii de Validitate a Bazei de Date
O baza de date este validata pentru citire daca indeplineste simultan urmatoarele criterii:
1. Identificatorul magic de la inceputul fisierului corespunde utilitarului apelat (IDX1, respectiv PRCI).
2. Nu exista scrieri partiale: dimensiunea totala a fisierului corespunde matematic ecuatiei `[Dimensiune Antet] + ([Numar Inregistrari] * [Dimensiune Structura Record])`.
3. Snapshot-ul a fost inchis corect si inregistreaza starea SEALED (1) in antet.

### 3.5 Regulile de Comparare (db_diff)
Compararea se face exclusiv intre snapshot-uri de acelasi tip.
- **Fisiere:** Compararea se realizeaza folosind calea absoluta (path) ca si cheie primara. O intrare este raportata ca modificata daca se inregistreaza o diferenta pe oricare dintre campurile mentionate anterior (dimensiune, timp sau checksum).
- **Procese:** Compararea se realizeaza dupa identificatorul PID. Pentru a filtra fluctuatiile normale ale sistemului de operare, a fost ales un prag hardware pentru Resident Set Size (RSS); un proces apare in raport ca modificat doar daca diferenta absoluta de memorie consumata intre snapshot-uri depaseste valoarea de 1 MB.