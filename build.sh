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

# Pick a compiler that can produce 32-bit x86 code.
#   - On an x86/x86_64 host, the normal gcc can do it (with -m32).
#   - On any other host (e.g. Ubuntu on ARM / Apple Silicon), gcc only knows
#     that machine's own CPU, so we need an x86 cross-compiler instead:
#       sudo apt install gcc-i686-linux-gnu binutils-i686-linux-gnu
#   You can also force one yourself:  CC=my-gcc ./build.sh
#
# We check what CPU the compiler *targets* (gcc -dumpmachine), not just the
# host, so a CC=gcc left over in your environment on an ARM machine does not
# silently pick the wrong compiler.
targets_x86() {
    case "$("$1" -dumpmachine 2>/dev/null)" in
        x86_64-*|i?86-*) return 0 ;;
        *)               return 1 ;;
    esac
}

if [ -z "$CC" ] || ! targets_x86 "$CC"; then
    if [ -n "$CC" ]; then
        echo "note: CC='$CC' does not target x86, ignoring it." >&2
    fi
    if targets_x86 gcc; then
        CC=gcc
    else
        CC=i686-linux-gnu-gcc
    fi
fi

if ! command -v "$CC" >/dev/null 2>&1; then
    echo "error: no compiler for 32-bit x86 found (gcc on this machine targets" >&2
    echo "'$(gcc -dumpmachine 2>/dev/null)'). Install the x86 cross-compiler:" >&2
    echo "  sudo apt install gcc-i686-linux-gnu binutils-i686-linux-gnu" >&2
    exit 1
fi
echo "Using compiler: $CC ($("$CC" -dumpmachine))"

# Step 1: assemble the boot code.
#   -m32  produce 32-bit x86 code (the CPU starts our kernel in 32-bit mode)
#   -c    only compile/assemble, do not link yet
$CC -m32 -c boot.s

# Step 2: compile the C kernel.
#   -std=gnu99             use the C99 language standard (with GNU extensions)
#   -ffreestanding         there is no OS or C library: don't assume printf etc. exist
#   -O2                    optimize the code
#   -Wall -Wextra          show helpful warnings
#   -fno-pie               don't make position-independent code; our kernel is
#                          loaded at one fixed address
#   -fno-stack-protector   stack protection needs support code from the C
#                          library, which we don't have
$CC -m32 -std=gnu99 -ffreestanding -O2 -Wall -Wextra -fno-pie -fno-stack-protector -c kernel.c

# Step 3: link everything into the final kernel image.
#   -no-pie             produce a normal fixed-address executable
#   -T linker.ld        use our own linker script instead of the default one
#   -nostdlib           do not link the C library or the normal program startup
#                       code; boot.s provides our startup code (_start)
#   -Wl,-z,noexecstack  mark the stack non-executable (avoids a linker warning
#                       on distros whose gcc does not pass this by default)
#   -o kernel.bin       name of the output file
$CC -m32 -no-pie -T linker.ld -ffreestanding -nostdlib -Wl,-z,noexecstack -o kernel.bin boot.o kernel.o

# Clean up the intermediate object files.
rm -f boot.o kernel.o
