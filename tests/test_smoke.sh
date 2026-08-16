#!/usr/bin/env bash
set -e

make clean
make
make test

echo "all smoke tests passed"
