#!/bin/sh
# Builds build/loop0_charger.bin and .hex in Docker. The image needs gcc-riscv64-unknown-elf and ch32fun (commit b28d285), CH32FUN set to its folder.
# https://github.com/Het-Bhavsar/Atrium builds its case firmware with the same image.
set -e
cd "$(dirname "$0")/.."
docker run --rm -v "$PWD":/w -w /w atrium-case:ch32fun-b28d285 sh -c "make firmware && riscv64-unknown-elf-size build/loop0_charger.elf"
