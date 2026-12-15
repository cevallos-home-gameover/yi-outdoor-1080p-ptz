#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
g++ -std=gnu++11 -Wall -Itools/vendor tests/t3/test_adts.cpp -o "$T/adts"
g++ -std=gnu++11 -Wall -Itools/vendor tests/t3/test_clock.cpp -o "$T/clock"
gcc -O2 -Wall -pthread tests/t3/test_producer.c -o "$T/producer"
"$T/adts"
"$T/clock"
timeout 15 "$T/producer"
