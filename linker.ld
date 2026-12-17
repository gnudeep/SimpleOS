/* linker.ld - Linker script for SimpleOS.

   A compiler turns each source file into an object file (.o) containing
   several SECTIONS:
     .text    the machine code (instructions)
     .rodata  read-only data, e.g. the string "Hello, kernel World!"
     .data    global variables that have a starting value
     .bss     global variables that start as zero (takes no space in the file)

   For a normal Linux program the system decides where these go in memory.
   A kernel has no OS beneath it, so this script tells the linker exactly
   which memory address each section must be placed at. */

/* The bootloader will look at this image and start execution at the symbol
   designated as the entry point. */
ENTRY(_start)

/* Describe where the sections of the object files (boot.o, kernel.o) are
   placed in the final kernel image. */
SECTIONS
{
	/* '.' is the "location counter": the memory address where the next
	   section will be placed.

	   The original OSDev tutorial starts at 1 MiB (. = 1M), the usual place
	   for kernels. This version uses 0x7E00 instead, the address just after
	   the 512-byte boot sector that the BIOS loads at 0x7C00. The BLOCK(4K)
	   alignment below then moves the first section up to 0x8000. */

	. = 0x7E00;

	/* BLOCK(4K) : ALIGN(4K) makes each section start on a 4 KiB boundary
	   (4 KiB is the size of a memory "page" on x86).

	   First put the multiboot header, as it is required to be put very
	   early in the image or the bootloader won't recognize the file format.
	   Next we'll put the .text section. */
	.text BLOCK(4K) : ALIGN(4K)
	{
		*(.multiboot)

		*(.text*)
	}

	/* Read-only data. */
	.rodata BLOCK(4K) : ALIGN(4K)
	{
		*(.rodata*)
	}

	/* Read-write data (initialized) */
	.data BLOCK(4K) : ALIGN(4K)
	{
		*(.data*)
	}

	/* Read-write data (uninitialized) and stack. Our 16 KiB stack from
	   boot.s goes here too. */
	.bss BLOCK(4K) : ALIGN(4K)
	{
		*(COMMON)
		*(.bss*)
		*(.bootstrap_stack)
	}

	/* The compiler may produce other sections too. Any section not listed
	   here is still kept: the linker places it in an output section with the
	   same name. Add more entries here if you need to control them. */
}
