# SimpleOS
	Code from http://wiki.osdev.org/Bare_Bones

## Prerequisites

- `gcc` (x86/x86_64 Linux)
- `qemu-system-i386` (e.g. `qemu-system-x86` package on Ubuntu/Debian)

## How to build the source

```sh
./build.sh
```

# How to run the binary

```sh
qemu-system-i386 -kernel kernel.bin
```

## Platforms
        Tested on Ubuntu 14.10 64bit
