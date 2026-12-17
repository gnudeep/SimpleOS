#!/bin/sh
# build.sh - Compile and link SimpleOS into a bootable kernel image (kernel.bin).
#
# The build has three steps:
#   1. Assemble boot.s  -> boot.o   (machine code for the startup routine)
#   2. Compile kernel.c -> kernel.o (machine code for our C kernel)
#   3. Link both .o files into kernel.bin, using linker.ld to decide
#      where each piece goes in memory.

# Stop immediately if any command fails.
set -e

# Step 1: assemble the boot code.
#   -m32  produce 32-bit x86 code (the CPU starts our kernel in 32-bit mode)
#   -c    only compile/assemble, do not link yet
gcc -m32 -c boot.s

# Step 2: compile the C kernel.
#   -std=gnu99             use the C99 language standard (with GNU extensions)
#   -ffreestanding         there is no OS or C library: don't assume printf etc. exist
#   -O2                    optimize the code
#   -Wall -Wextra          show helpful warnings
#   -fno-pie               don't make position-independent code; our kernel is
#                          loaded at one fixed address
#   -fno-stack-protector   stack protection needs support code from the C
#                          library, which we don't have
gcc -m32 -std=gnu99 -ffreestanding -O2 -Wall -Wextra -fno-pie -fno-stack-protector -c kernel.c

# Step 3: link everything into the final kernel image.
#   -no-pie             produce a normal fixed-address executable
#   -T linker.ld        use our own linker script instead of the default one
#   -nostdlib           do not link the C library or the normal program startup
#                       code; boot.s provides our startup code (_start)
#   -Wl,-z,noexecstack  mark the stack non-executable (avoids a linker warning
#                       on distros whose gcc does not pass this by default)
#   -o kernel.bin       name of the output file
gcc -m32 -no-pie -T linker.ld -ffreestanding -nostdlib -Wl,-z,noexecstack -o kernel.bin boot.o kernel.o

# Clean up the intermediate object files.
rm -f boot.o kernel.o
