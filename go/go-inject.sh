#!/bin/bash
# Use --check to test the generated assembly without installing it.
set -euo pipefail
export LC_ALL=C

if (( $# > 1 )) || [[ $# == 1 && $1 != --check ]]; then
    echo "usage: bash go-inject.sh [--check]" >&2
    exit 2
fi

go_dir=$(cd "$(dirname "$0")" && pwd)
work_dir=$(mktemp -d "$go_dir/.go-inject.XXXXXXXX")
trap 'rm -rf -- "$work_dir"' EXIT
cd "$work_dir"

clang -O3 -std=c++14 -march=x86-64-v3 \
    -fno-asynchronous-unwind-tables -fno-exceptions \
    -DC_ALL_IN_ONE -S -fPIE -I"$go_dir/../include" "$go_dir/../src/pbf-c.cc" -o origin.asm
python3 -E "$go_dir/wash-asm.py" origin.asm washed.asm
as washed.asm -o inject.o
# Raw instruction bytes cannot carry unresolved ELF relocations into Go.
objdump -r -j .text inject.o > relocations.txt
if grep -q '^RELOCATION RECORDS' relocations.txt; then
    cat relocations.txt >&2
    exit 1
fi
objdump -s --section=.rodata.func_size inject.o > func-size.txt
objdump -s --section=.text inject.o > func-data.txt
objdump -dz --section=.text inject.o > func-code.txt
python3 -E "$go_dir/go-inject.py" func-size.txt func-data.txt func-code.txt inject_amd64.s

python3 - "$go_dir/inject_amd64.s" "$work_dir/inject_amd64.s" > overlay.json <<'PY'
import json
import sys

print(json.dumps({"Replace": {sys.argv[1]: sys.argv[2]}}))
PY
cd "$go_dir"
export GOOS=linux GOARCH=amd64 GOAMD64=v3
go test -overlay "$work_dir/overlay.json" -count=1 .
go test -overlay "$work_dir/overlay.json" -buildmode=pie -count=1 .

if (( $# == 0 )); then
    mv -- "$work_dir/inject_amd64.s" "$go_dir/inject_amd64.s"
fi
