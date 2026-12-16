#!/bin/sh
set -e
gcc -m32 -c boot.s
gcc -m32 -std=gnu99 -ffreestanding -O2 -Wall -Wextra -fno-pie -fno-stack-protector -c kernel.c
gcc -m32 -no-pie -T linker.ld -ffreestanding -nostdlib -o kernel.bin boot.o kernel.o
rm *.o
