# How a Computer Boots: Linkers, Loaders and Real Hardware

This guide explains how a program, such as the SimpleOS kernel or Linux
itself, gets from a file on disk to running on the CPU. It covers:

1. [Linker vs. loader](#1-linker-vs-loader)
2. [The boot chain on real hardware (BIOS)](#2-the-boot-chain-on-real-hardware-bios)
3. [Modern PCs: UEFI](#3-modern-pcs-uefi)
4. [Linux uses the same chain](#4-linux-uses-the-same-chain)
5. [Booting SimpleOS through real GRUB](#5-booting-simpleos-through-real-grub)

See the [README](README.md) for how to build and run SimpleOS and for the
kernel's internals.

---

## 1. Linker vs. loader

The **linker** builds the program file before it runs. The **loader** puts
that file into memory and starts it. Both handle memory addresses, but at
different times.

| | **Linker** | **Loader** |
|---|---|---|
| **When** | Build time, once | Every time the program runs |
| **Input** | Object files (`.o`) and libraries | The finished executable |
| **Output** | One executable file | The program in RAM, with the CPU running it |
| **Main jobs** | • Combines the sections of all `.o` files (all `.text` together, all `.data` together…)<br/>• **Resolves symbols**: `boot.o` calls `kernel_main`, which is defined in `kernel.o`; the linker fills in its real address<br/>• Assigns the final memory address of every section | • Reads the executable's headers<br/>• Copies each section into memory at the right address<br/>• Sets up what the program needs (stack, zeroed `.bss`, arguments)<br/>• Jumps to the entry point |
| **Who does it** | `ld` (run by `gcc`) | For Linux programs: the kernel (`execve`) plus `ld-linux.so`<br/>For an OS kernel: the bootloader |

### In SimpleOS

```mermaid
flowchart LR
    subgraph BUILD["Build time (your Linux machine)"]
        B["boot.o"] --> L{{"LINKER<br/>ld + linker.ld"}}
        K["kernel.o"] --> L
        L --> BIN["kernel.bin"]
    end
    subgraph RUN["Run time (QEMU or a real PC)"]
        LD{{"LOADER<br/>Multiboot bootloader"}} --> MEM["Sections copied<br/>to 0x8000…"]
        MEM --> START["Jump to _start"]
    end
    BIN ==> LD
```

What the **linker** does for SimpleOS:

- Joins the `.text`, `.rodata`, `.data` and `.bss` sections of `boot.o` and
  `kernel.o`.
- Fills in the address of `kernel_main` in the `call kernel_main`
  instruction in `boot.s`.
- Places `.text` at `0x8000` (`. = 0x7E00` plus 4 KiB alignment in
  `linker.ld`) and records `_start` as the entry point (`ENTRY(_start)`).

What the **loader** (the bootloader) does:

- Finds the Multiboot header in `kernel.bin`.
- Copies each section to the address the linker wrote into the file.
- Jumps to `_start`.

`linker.ld` is the linker's instruction sheet, and the bootloader follows the
addresses the linker wrote into `kernel.bin`.

### Normal Linux programs

When you run `./hello`, the kernel's `execve()` system call acts as the
loader. It maps the program into memory, then starts the **dynamic loader**
(`ld-linux.so`). That loads shared libraries like `libc.so` and connects your
`printf` call to the real `printf` inside libc. This is a last bit of linking
that happens at run time, which is why it is called **dynamic linking**.

Try it:

```sh
ldd /bin/ls                       # shared libraries the loader will load
readelf -l /bin/ls | grep interp  # which dynamic loader the program asks for
readelf -h /bin/ls | grep Entry   # the entry point address the linker recorded
```

SimpleOS has no shared libraries and no OS underneath it. Everything is
linked statically, so the bootloader only has to copy and jump.

---

## 2. The boot chain on real hardware (BIOS)

At power-on the CPU knows almost nothing: there is no disk driver, no file
system, and the CPU runs in 16-bit mode. So loading is split across a chain
of small programs. Each one loads the next, bigger one.

```mermaid
flowchart TD
    P(["Power button"]) --> R
    R["① CPU reset<br/>16-bit real mode<br/>jumps to 0xFFFFFFF0 (firmware chip)"] --> BIOS
    BIOS["② BIOS firmware<br/>POST: test RAM, find disks, keyboard, video<br/>copy first 512 bytes of disk (MBR) to 0x7C00"] --> S1
    S1["③ Bootloader stage 1 (GRUB boot.img)<br/>446 bytes of code in the MBR<br/>loads stage 2 from fixed disk sectors"] --> S2
    S2["④ Bootloader stage 2 (GRUB core.img)<br/>disk + file system drivers (ext4, FAT…)<br/>reads /boot/grub/grub.cfg, shows menu"] --> MB
    MB["⑤ GRUB's Multiboot loader<br/>finds magic 0x1BADB002 in kernel.bin<br/>copies sections to their linked addresses<br/>switches CPU to 32-bit protected mode<br/>jumps to _start"] --> K
    K["⑥ boot.s → kernel_main()<br/>writes to 0xB8000"] --> SCREEN(["Text on the monitor"])
```

### ① CPU reset

When power is stable, the CPU resets itself into **real mode**, the 16-bit
mode of the original 1981 IBM PC: only 1 MiB of memory can be addressed and
there is no memory protection. The CPU is hard-wired to fetch its first
instruction from address `0xFFFFFFF0`, which the motherboard maps to its
firmware flash chip.

### ② BIOS

The **BIOS** is code stored in that flash chip. It is the only "loading" done
by hardware itself: everything after this is software loading software.

The BIOS:

- runs the **POST** (Power-On Self-Test): checks RAM and finds disks, the
  keyboard and the video card;
- puts the video card in 80 × 25 text mode (the screen SimpleOS writes to);
- reads the **first 512 bytes** of the boot disk (the **MBR**, Master Boot
  Record), copies them to RAM at `0x7C00` and jumps there.

The BIOS checks that the last two bytes of the sector are `0x55 0xAA`, the
"boot signature". This is why `0x7C00` appears in the
[SimpleOS memory map](README.md#3-memory-layout).

### ③ and ④ Bootloader stages

512 bytes is far too small for a program that understands file systems, so
bootloaders come in **stages**:

- **Stage 1** (GRUB's `boot.img`) is a tiny program whose only job is to load
  a bigger one from fixed sectors on the disk.
- **Stage 2** (GRUB's `core.img` plus modules) has real disk and file system
  drivers. It reads `/boot/grub/grub.cfg` and shows the boot menu.

This "small program loads a bigger program" trick is called
**bootstrapping**, from "pulling yourself up by your bootstraps". It is where
the word *boot* comes from.

### ⑤ The Multiboot loader

When you choose an entry like `multiboot /boot/kernel.bin`, GRUB acts as the
**loader** from section 1:

1. Opens `kernel.bin` and searches its first 8 KiB for the magic number
   `0x1BADB002`, then checks that magic + flags + checksum add up to 0.
2. Reads the ELF headers and copies each section to the address the linker
   chose (SimpleOS's `.text` goes to `0x8000`).
3. Switches the CPU from 16-bit real mode to **32-bit protected mode**: it
   sets up a descriptor table (the GDT), enables the A20 address line so
   memory above 1 MiB works, and sets the PE bit in control register `CR0`.
4. Puts `0x2BADB002` in register `EAX` and a pointer to boot information
   (such as the memory map) in `EBX`.
5. Jumps to the entry point, `_start`.

The kernel does not have to deal with 16-bit mode, disks or file systems.
That is the point of the Multiboot standard.

### ⑥ The kernel runs

`boot.s` sets up the stack and calls `kernel_main()`, which writes to
`0xB8000`.

`0xB8000` is **real hardware**: the video card claims that address range on
the memory bus. A write there goes to the card's memory instead of RAM, and
the card draws those characters on the monitor many times per second. This
is **memory-mapped I/O**.

---

## 3. Modern PCs: UEFI

Newer machines use **UEFI** instead of BIOS. The idea is the same, but UEFI
skips the tiny stages:

```mermaid
flowchart LR
    F["UEFI firmware<br/>understands FAT,<br/>starts CPU in 32/64-bit mode"] --> ESP["EFI System Partition<br/>(FAT)"]
    ESP --> G["\EFI\BOOT\BOOTX64.EFI<br/>(GRUB as a normal program file)"]
    G --> KK["Kernel"]
```

| | Legacy BIOS | UEFI |
|---|---|---|
| Finds the bootloader by | First 512-byte sector (MBR) | A `.EFI` file on a FAT partition |
| Bootloader size limit | 446 bytes for stage 1 | None, it is a normal file |
| CPU mode when bootloader starts | 16-bit real mode | 32- or 64-bit mode |
| Disk layout | MBR partition table | GPT partition table |
| Extra features | | Secure Boot, boot menu in firmware settings |

> ⚠️ **For SimpleOS:** many UEFI-only PCs have **no VGA text mode**, so
> writing to `0xB8000` shows nothing. SimpleOS prints correctly only with
> legacy BIOS, or with UEFI's **CSM / Legacy boot** option turned on.

---

## 4. Linux uses the same chain

```mermaid
flowchart LR
    FW["BIOS / UEFI"] --> GR["GRUB"] --> VM["vmlinuz<br/>(Linux kernel)<br/>+ initramfs"] --> SD["systemd<br/>(PID 1)"] --> LOGIN["Login prompt /<br/>desktop"]
```

| Step | SimpleOS | Linux |
|---|---|---|
| Firmware | BIOS | BIOS or UEFI |
| Bootloader | QEMU's loader or GRUB (Multiboot) | GRUB (Linux boot protocol) |
| Kernel file | `kernel.bin` | `/boot/vmlinuz-*` |
| Early files | none | `/boot/initrd.img-*` (initramfs: drivers needed to mount the root disk) |
| After the kernel starts | Prints one line, halts | Sets up memory, drivers and processes, then starts `systemd` as process 1 |

See it on any Linux machine:

```sh
ls /boot                          # vmlinuz-*, initrd.img-*, grub/
cat /boot/grub/grub.cfg           # the menu GRUB reads (look for "linux /boot/vmlinuz...")
[ -d /sys/firmware/efi ] && echo UEFI || echo BIOS   # how this machine booted
sudo dmesg | head                 # the kernel's first messages after GRUB handed over
ps -p 1                           # process 1: the first user program (systemd)
systemd-analyze                   # how long firmware, loader, kernel and user space took
```

---

## 5. Booting SimpleOS through real GRUB

`qemu-system-i386 -kernel kernel.bin` uses QEMU's built-in loader and skips
steps ③ and ④. To go through the full real-hardware chain
(BIOS → GRUB → SimpleOS), build a bootable ISO with GRUB:

```sh
sudo apt install grub-pc-bin xorriso mtools

mkdir -p iso/boot/grub
cp kernel.bin iso/boot/
cat > iso/boot/grub/grub.cfg <<'EOF'
menuentry "SimpleOS" {
    multiboot /boot/kernel.bin
}
EOF
grub-mkrescue -o simpleos.iso iso

qemu-system-i386 -cdrom simpleos.iso    # BIOS → GRUB menu → SimpleOS
```

To check first that GRUB accepts the kernel as Multiboot (prints `OK` if it does):

```sh
grub-file --is-x86-multiboot kernel.bin && echo OK
```

To boot a **real old PC** in legacy BIOS mode, write the ISO to a USB stick.
`/dev/sdX` must be the USB stick: `dd` erases the device you name, so check
with `lsblk` first.

```sh
sudo dd if=simpleos.iso of=/dev/sdX bs=4M status=progress && sync
```

> **Note:** the ISO steps have not been tested yet. SimpleOS is linked to
> load at `0x8000`, lower than the usual 1 MiB, and some GRUB versions may
> refuse it or clash with their own use of low memory. If GRUB reports an
> error, change `. = 0x7E00;` to `. = 1M;` in `linker.ld`, as in the
> original OSDev tutorial. That is the standard choice for kernels on real
> hardware.

---

## Key words

| Term | Meaning |
|---|---|
| **Firmware** | Software stored in a chip on the motherboard (BIOS or UEFI) |
| **POST** | Power-On Self-Test: the firmware's hardware check |
| **MBR** | Master Boot Record: the first 512-byte sector of a BIOS boot disk |
| **Bootloader** | Program that loads the OS kernel (GRUB, systemd-boot…) |
| **Bootstrapping** | A small program loading a bigger one, step by step |
| **Real mode** | The CPU's 16-bit startup mode, 1 MiB of memory, no protection |
| **Protected mode** | 32-bit mode with memory protection; SimpleOS runs here |
| **Multiboot** | A standard that lets any compliant bootloader start any compliant kernel |
| **Linker** | Combines object files into one executable and assigns addresses |
| **Loader** | Copies an executable into memory and starts it |
| **Entry point** | Address of the first instruction to run (`_start` in SimpleOS) |
| **Memory-mapped I/O** | Hardware that appears at memory addresses, like VGA at `0xB8000` |
