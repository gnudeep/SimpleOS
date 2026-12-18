# SimpleOS

A tiny x86 operating system kernel that boots and prints a message on the
screen. It is used in a Linux basics class to show what happens **below**
Linux: how a computer goes from power-on to running kernel code, and what a
kernel has to do with no operating system underneath it.

Based on the [OSDev Bare Bones](http://wiki.osdev.org/Bare_Bones) tutorial.

```
Hello, kernel World!
```

## Prerequisites

- `gcc` (x86/x86_64 Linux)
  - On a non-x86 host (e.g. Ubuntu on ARM / Apple Silicon), install an x86
    cross-compiler instead; `build.sh` picks it up automatically:
    `sudo apt install gcc-i686-linux-gnu binutils-i686-linux-gnu`
- `qemu-system-i386` (e.g. `qemu-system-x86` package on Ubuntu/Debian)

## How to build the source

```sh
./build.sh
```

## How to run the binary

```sh
qemu-system-i386 -kernel kernel.bin
```

QEMU opens a window that shows `Hello, kernel World!` in the top-left corner.
Close the window to stop the OS.

## Platforms

Tested on Ubuntu 14.10 64bit

---

## How SimpleOS works

> For linkers vs. loaders, and how booting works on real hardware
> (BIOS, GRUB, UEFI), see **[BOOTING.md](BOOTING.md)**.

### The source files

| File        | Language   | What it does                                                         |
|-------------|------------|----------------------------------------------------------------------|
| `boot.s`    | Assembly   | Multiboot header, sets up the stack, calls `kernel_main()`           |
| `kernel.c`  | C          | The kernel: clears the screen and prints text through VGA memory     |
| `linker.ld` | Linker script | Decides at which memory address each part of the kernel is placed |
| `build.sh`  | Shell      | Assembles, compiles and links everything into `kernel.bin`           |

### 1. Building: from source code to `kernel.bin`

```mermaid
flowchart LR
    A["boot.s<br/>(assembly)"] -->|"gcc -m32 -c"| B["boot.o"]
    C["kernel.c<br/>(C code)"] -->|"gcc -m32 -ffreestanding -c"| D["kernel.o"]
    B --> L{{"linker<br/>gcc -T linker.ld -nostdlib"}}
    D --> L
    S["linker.ld<br/>(memory layout)"] -.-> L
    L --> K["kernel.bin<br/>(bootable ELF kernel)"]
```

Two flags make this different from building a normal Linux program:

- `-ffreestanding`: there is no C library, so no `printf()`, `malloc()` or files.
- `-nostdlib`: do not link the C library or the normal program startup code.
  `boot.s` provides our own startup code instead.

### 2. Booting: from power-on to "Hello, kernel World!"

```mermaid
sequenceDiagram
    autonumber
    participant CPU as CPU
    participant BIOS as BIOS (firmware)
    participant BL as Bootloader<br/>(QEMU Multiboot loader)
    participant Boot as boot.s<br/>(_start)
    participant Kernel as kernel.c<br/>(kernel_main)
    participant VGA as VGA text memory<br/>0xB8000

    CPU->>BIOS: Power on: run firmware
    BIOS->>BIOS: Self-test (POST), set up basic hardware
    BIOS->>BL: Hand over control
    BL->>BL: Search kernel.bin for the Multiboot header<br/>(magic 0x1BADB002 + flags + checksum)
    BL->>BL: Load kernel sections into memory<br/>at the addresses set in linker.ld
    BL->>Boot: Switch CPU to 32-bit protected mode, jump to _start
    Boot->>Boot: esp = stack_top (16 KiB stack)
    Boot->>Kernel: call kernel_main()
    Kernel->>VGA: terminal_initialize(): fill 80x25 cells with spaces
    Kernel->>VGA: terminal_writestring("Hello, kernel World!\n")
    Kernel-->>Boot: return
    Boot->>CPU: cli, hlt, loop forever
```

Step by step:

1. **Firmware.** When the computer powers on, the CPU runs the BIOS, which
   tests and sets up the basic hardware.
2. **Bootloader.** A bootloader finds and loads the kernel. In this class we
   use QEMU's built-in bootloader (`-kernel kernel.bin`). On a real PC this is
   usually GRUB. Both follow the **Multiboot standard**: the kernel marks
   itself with a magic number (`0x1BADB002`) near the start of the file, so
   the bootloader knows it is a kernel it can start.
3. **`boot.s`.** The CPU now runs our first instruction at `_start`. At this
   point there is no stack, and C code cannot run without one, so the first
   job is to point the stack register `esp` at 16 KiB of reserved memory.
4. **`kernel.c`.** `kernel_main()` is our "main". It writes text straight
   into video memory.
5. **Halt.** There is nothing to return to (no OS, no shell), so if
   `kernel_main()` returns, `boot.s` disables interrupts (`cli`) and stops
   the CPU (`hlt`) forever.

> **Compare with Linux:** the boot chain is the same idea: firmware
> (BIOS/UEFI) → bootloader (GRUB) → kernel (`vmlinuz`). Linux then goes on
> to set up memory management, drivers and processes, and starts the first
> user program (`init` / `systemd`). SimpleOS stops after printing one line.

### 3. Memory layout

`linker.ld` decides where each part of the kernel lives in memory. Every
section starts on a 4 KiB boundary (the size of one memory page on x86).

```
  Physical memory (addresses grow downwards in this picture)

  0x00000000  +--------------------------------------+
              |  BIOS data, interrupt table          |
  0x00007C00  +--------------------------------------+
              |  Boot sector area                    |
  0x00007E00  +--------------------------------------+  <- linker.ld: ". = 0x7E00"
              |  (padding up to the next 4 KiB)      |
  0x00008000  +======================================+  <- kernel.bin starts here
              |  .text                               |
              |    Multiboot header  (must be first) |
              |    _start            (boot.s)        |
              |    kernel_main() ... (kernel.c)      |
              +--------------------------------------+  (next 4 KiB boundary)
              |  .rodata  "Hello, kernel World!"     |
              +--------------------------------------+
              |  .data    initialized globals        |
              +--------------------------------------+
              |  .bss     zeroed globals             |
              |           terminal_row, ...          |
              |           16 KiB stack               |
              |             stack_top     <- esp     |
              |             (grows downwards) ↓      |
              |             stack_bottom             |
              +======================================+  <- kernel ends
              |  ...                                 |
  0x000B8000  +--------------------------------------+
              |  VGA text buffer  (80 x 25 cells)    |  <- writing here changes the screen
              +--------------------------------------+
```

### 4. Printing without `printf`: VGA text mode

There is no driver and no `printf()`. Instead, the kernel writes directly to
the video card's memory at address `0xB8000`. This is called **memory-mapped
I/O**: these addresses are connected to the screen, not to normal RAM.

The screen is a grid of 80 × 25 characters. Each character cell uses
**2 bytes**:

```
           high byte (color)              low byte (character)
   +---------------------+---------------------+---------------------+
   |  background (4 bit) |  foreground (4 bit) |  ASCII code (8 bit) |
   +---------------------+---------------------+---------------------+
    bit 15            12   11                8   7                   0

   Example: 'H' in light grey on black  =  0x07 << 8 | 0x48  =  0x0748
```

The grid is stored in memory row by row, so the cell at column `x`, row `y`
is at index `y * 80 + x`:

```
  index:     0     1     2     3     4         79
  row 0:  [ 'H' | 'e' | 'l' | 'l' | 'o' | ... |    ]    0xB8000 + 2 * index
  row 1:  [ 80  | 81  | 82  | ...             | 159]
  ...
  row 24: [1920 | ...                         |1999]
```

How a string reaches the screen in `kernel.c`:

```mermaid
flowchart TD
    A["kernel_main()"] --> B["terminal_initialize()<br/>cursor = 0,0 · color = grey on black<br/>clear all 2000 cells"]
    A --> C["terminal_writestring(text)"]
    C -->|"for each character"| D["terminal_putchar(c)"]
    D -->|"c == '\n'"| E["move cursor to start of next row"]
    D -->|"other character"| F["terminal_putentryat(c, color, x, y)"]
    F --> G["make_vgaentry(c, color)<br/>build the 16-bit cell"]
    G --> H[("VGA memory<br/>0xB8000 + 2 × (y × 80 + x)")]
    H --> I["Character appears on screen"]
```

### Kernel mode vs. user mode

| | A normal Linux program (user mode) | SimpleOS (kernel mode) |
|---|---|---|
| Starts at | `main()`, called by the C library | `_start` in `boot.s`, jumped to by the bootloader |
| Printing | `printf()` → system call → Linux kernel → driver | Write bytes directly to `0xB8000` |
| C library | Yes (`libc`) | None: we write our own `strlen()` |
| Touching `0xB8000` | Crash: *Segmentation fault* | Allowed: it is how we print |
| When `main` returns | Back to the shell | Nothing to go back to: halt the CPU |

## Ideas for exercises

1. Print your name in a different color using `terminal_setcolor()` and
   `make_color()`.
2. Make the screen **scroll** when text reaches the bottom row, instead of
   wrapping back to the top (see `terminal_putchar()` in `kernel.c`).
3. Write a function that prints a number, e.g. `terminal_writeint(42)`.
4. Draw a colored border around the screen.
