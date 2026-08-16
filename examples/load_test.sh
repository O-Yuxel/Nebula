#!/usr/bin/env bash
set -e

for i in $(seq 1 10); do
    ./nebula_client >/dev/null &
done

wait

echo "10 concurrent clients completed"
