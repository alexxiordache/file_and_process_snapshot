#!/bin/bash

./tools/fileops.sh init

DIRECTORIES=("bin" "src" "include" "data" "logs" "reports" "tmp" "tests" "doc" "tools")
MISSING=0

for dir in "${DIRECTORIES[@]}"; do
    if [ ! -d "$dir" ]; then
        echo "Eroare: Directorul $dir lipseste!"
        MISSING=1
    fi
done

if [ $MISSING -eq 0 ]; then
    echo "Toate directoarele au fost create corect."
    exit 0
else
    exit 1
fi
