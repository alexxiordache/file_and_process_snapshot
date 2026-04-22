#!/bin/bash

cd "$(dirname "$0")/.." || exit 1 # "$0" -> path-ul rulat; dirname -> calea directorului
START_TS=$(date +%s)
CMD_NAME="${1:-none}"
LOG_DIR="logs"
mkdir -p "$LOG_DIR"
LOG_FILE="${LOG_DIR}/fileops_$(date +%Y%m%d_%H%M%S).log"
CFLAGS="$CFLAGS -Wall -Wextra -g" # pasterz CFLAGS-urile pe care le pot primi din alte teste (build_recursive)

cleanup() {
    EXIT_CODE=$?
    END_TS=$(date +%s)
    DIFF=$((END_TS - START_TS))
    
    echo "Subcomanda: $CMD_NAME" > "$LOG_FILE"
    echo "Start: $START_TS" >> "$LOG_FILE"
    echo "End: $END_TS" >> "$LOG_FILE"
    echo "Durata: $DIFF secunde" >> "$LOG_FILE"
    echo "Exit code: $EXIT_CODE" >> "$LOG_FILE"
    
    exit "$EXIT_CODE"
}
trap cleanup EXIT


find_c_files() {
    local dir="$1"
    for item in "$dir"/*; do
        if [ -d "$item" ]; then
            find_c_files "$item"
        elif [[ "$item" == *.c ]]; then
            echo "$item"
        fi
    done
}


case "$1" in
    init)
        echo "Initializare proiect..."
        mkdir -p bin src include data logs reports tmp/obj tests doc tools
        if ! command -v gcc &> /dev/null; then
            echo "Eroare: Compilatorul gcc lipseste!"
            exit 1
        fi
        echo "Proiect initializat cu succes."
        ;;
        
    build)
        SRC_DIR="src"
        if [ "$2" == "--src" ] && [ -n "$3" ]; then
            SRC_DIR="$3"
        fi
        
        echo "Incepere build din directorul: $SRC_DIR"
        mkdir -p tmp/obj bin
        
        MODULES_OBJ=""
        MAIN_FILES=""
        
        for c_file in $(find_c_files "$SRC_DIR" 2>/dev/null); do
            filename=$(basename "$c_file")
            o_file="tmp/obj/${filename%.c}.o"	
            
            if [ ! -f "$o_file" ] || [ "$c_file" -nt "$o_file" ]; then
                echo "Compilez: $c_file"
                gcc $CFLAGS -c "$c_file" -o "$o_file" || exit 1
            else
                echo "Up-to-date: $c_file"
            fi
            
            if [[ "$filename" == main_*.c ]]; then
                MAIN_FILES="$MAIN_FILES $c_file"
            else
                MODULES_OBJ="$MODULES_OBJ $o_file"
            fi
        done
        
        for main_file in $MAIN_FILES; do
            filename=$(basename "$main_file")
            exe_name="${filename#main_}"
            exe_name="${exe_name%.c}"
            o_file="tmp/obj/${filename%.c}.o"
            
            echo "Generez executabil: bin/$exe_name"
            gcc $CFLAGS "$o_file" $MODULES_OBJ -o "bin/$exe_name" || exit 1
        done
        
        echo "Build finalizat."
        ;;
        
    run)
        if [ -z "$2" ]; then
            echo "Eroare: Lipseste numele executabilului."
            exit 1
        fi
        EXE_PATH="bin/$2"
        if [ ! -x "$EXE_PATH" ]; then
            echo "Eroare: Executabilul $EXE_PATH nu exista sau nu are drepturi de executie."
            exit 1
        fi

        "$EXE_PATH" "${@:3}"
        ;;
        
    clean)
        echo "Curatare artefacte..."
        rm -rf tmp/obj/* bin/* 2>/dev/null
        echo "Curatare finalizata."
        ;;
        
    test)
        echo "Rulare teste..."
        mkdir -p reports
        REPORT_FILE="reports/rezumat_teste.txt"
        > "$REPORT_FILE"
        
        GLOBAL_STATUS=0
        

        while IFS= read -r test_script; do
            echo "Rulez $test_script..."
            if bash "$test_script"; then
                echo "$test_script: PASS" >> "$REPORT_FILE"
            else
                echo "$test_script: FAIL" >> "$REPORT_FILE"
                GLOBAL_STATUS=1
            fi
        done < <(find tests/ -type f -name "*.sh")
        
        echo "Teste finalizate. Raport salvat in $REPORT_FILE."
        exit $GLOBAL_STATUS
        ;;
        
    *)
        echo "Utilizare: $0 {init|build|run|clean|test}"
        exit 1
        ;;
esac
