#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
g++ -std=gnu++11 -Wall -Itools/vendor tests/t2/test_adts.cpp -o "$T/adts"
gcc -O2 -Wall -pthread tests/t2/test_producer.c -o "$T/producer"
"$T/adts"
"$T/producer"
