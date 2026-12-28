#!/usr/bin/env bash
set -euo pipefail

path="Lab/Test/"
for file in "${path}"*.cmm; do
    echo "=== $(basename "$file") ==="
    ./Lab/Code/parser "$file" -
done
