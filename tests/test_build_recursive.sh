#!/bin/bash

rm -rf tmp/test_folder bin/demo tmp/rezultat_test.txt

mkdir -p tmp/test_folder/app
mkdir -p tmp/test_folder/lib/include

echo "int aduna(int a, int b);" > tmp/test_folder/lib/include/util.h

echo '#include "util.h"' > tmp/test_folder/lib/util.c
echo "int aduna(int a, int b) { return a + b; }" >> tmp/test_folder/lib/util.c

echo '#include <stdio.h>' > tmp/test_folder/app/main_demo.c
echo '#include "util.h"' >> tmp/test_folder/app/main_demo.c
echo 'int main() { printf("%d\n", aduna(2, 3)); return 0; }' >> tmp/test_folder/app/main_demo.c

export CFLAGS="-I tmp/test_folder/lib/include"
bash tools/fileops.sh build --src tmp/test_folder

if [ ! -x "bin/demo" ]; then
    echo "Eroare: Programul demo nu a fost creat!"
    exit 1
fi

./bin/demo > tmp/rezultat_test.txt
REZULTAT=$(cat tmp/rezultat_test.txt)

if [ "$REZULTAT" == "5" ]; then
    echo "Test trecut: Programul a calculat corect!"
    exit 0
else
    echo "Test picat: Rezultatul este gresit."
    exit 1
fi
