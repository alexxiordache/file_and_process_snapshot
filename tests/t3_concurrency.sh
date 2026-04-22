#!/bin/bash

echo "========================================================="
echo " START TESTARE CONCURENTA (Tema 3)"
echo "========================================================="

echo "[*] Curatare mediu de testare (stergere baze de date si rapoarte anterioare)..."
rm -f data/*.db
rm -f reports/T3_filediff.txt reports/T3_procdiff.txt
mkdir -p data reports tmp/test_dir

touch tmp/test_dir/fisier_test_1.txt tmp/test_dir/fisier_test_2.txt

echo "[*] Initializare executie concurenta pentru 3 instante fileops_indexer..."

./tools/fileops.sh run fileops_indexer --root src &
./tools/fileops.sh run fileops_indexer --root include &
./tools/fileops.sh run fileops_indexer --root tmp/test_dir &

wait

if [ -f "data/index.db" ]; then
    echo "[OK] Fisierul data/index.db a fost generat cu succes in mod concurent."
else
    echo "[EROARE] Fisierul data/index.db nu a fost creat."
    exit 1
fi

echo "[*] Initializare executie concurenta pentru 3 instante proc_snapshot..."

./tools/fileops.sh run proc_snapshot &
./tools/fileops.sh run proc_snapshot &
./tools/fileops.sh run proc_snapshot &

wait

if [ -f "data/proc.db" ]; then
    echo "[OK] Fisierul data/proc.db a fost generat cu succes in mod concurent."
else
    echo "[EROARE] Fisierul data/proc.db nu a fost creat."
    exit 1
fi

echo "[*] Generare snapshot nou de fisiere pentru comparatie..."
mv data/index.db data/index_old.db
touch tmp/test_dir/fisier_nou_test.txt

./tools/fileops.sh run fileops_indexer --root tmp/test_dir --db data/index_new.db

echo "[*] Rulare utilitar db_diff pentru compararea fisierelor..."
./tools/fileops.sh run db_diff --old data/index_old.db --new data/index_new.db --out reports/T3_filediff.txt

echo "[*] Generare snapshot nou de procese pentru comparatie..."
mv data/proc.db data/proc_old.db
sleep 10 &
SLEEP_PID=$!

./tools/fileops.sh run proc_snapshot --db data/proc_new.db
kill $SLEEP_PID 2>/dev/null

echo "[*] Rulare utilitar db_diff pentru compararea proceselor..."
./tools/fileops.sh run db_diff --old data/proc_old.db --new data/proc_new.db --out reports/T3_procdiff.txt

echo "========================================================="
if [ -f "reports/T3_filediff.txt" ] && [ -f "reports/T3_procdiff.txt" ]; then
    echo "[SUCCES] Testare finalizata. Rapoartele au fost generate in:"
    echo "  -> reports/T3_filediff.txt"
    echo "  -> reports/T3_procdiff.txt"
else
    echo "[EROARE] Lipseste cel putin un raport de diferente din directorul reports/."
    exit 1
fi
echo "========================================================="