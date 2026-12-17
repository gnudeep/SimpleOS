/*
 * kernel.c - The C part of our tiny operating system kernel.
 *
 * HOW WE GOT HERE
 * ---------------
 *   1. The PC powers on and runs the firmware (BIOS).
 *   2. A bootloader (here, QEMU's built-in Multiboot loader via `-kernel`)
 *      loads kernel.bin into memory.
 *   3. The bootloader jumps to `_start` in boot.s.
 *   4. boot.s sets up a stack and calls kernel_main() below.
 *
 * WHAT IS DIFFERENT FROM A NORMAL C PROGRAM?
 * ------------------------------------------
 *   - There is NO operating system underneath us: we ARE the operating system.
 *   - So there is no C standard library: no printf(), no malloc(), no files.
 *     If we need a function (even strlen), we must write it ourselves.
 *   - We talk to hardware directly by reading and writing memory addresses.
 *   - The CPU runs in "kernel mode" (ring 0): no protection, no safety net.
 *     A bug here does not print "Segmentation fault"; the machine just hangs
 *     or reboots.
 *
 * WHAT THIS KERNEL DOES
 * ---------------------
 *   It clears the screen and prints "Hello, kernel World!" by writing
 *   straight into the video card's text memory.
 */

/*
 * These headers are safe to use even without a C library because the
 * COMPILER itself provides them (they contain only types and macros, no
 * functions). This is what the `-ffreestanding` flag in build.sh means:
 * "assume there is no standard library, only these basic headers".
 */
#if !defined(__cplusplus)
#include <stdbool.h> /* C doesn't have booleans by default. */
#endif
#include <stddef.h>  /* size_t, NULL */
#include <stdint.h>  /* fixed-size integers: uint8_t (8 bits), uint16_t (16 bits) */

/*
 * The two checks below come from the original OSDev tutorial. They are
 * commented out so students can build with the normal Linux gcc instead of
 * having to build a dedicated cross-compiler. For real OS work a
 * cross-compiler (e.g. i686-elf-gcc) is strongly recommended.
 */

/* Check if the compiler thinks we are targeting the wrong operating system. */
/*#if defined(__linux__)
#error "You are not using a cross-compiler, you will most certainly run into trouble"
#endif*/

/* This tutorial will only work for the 32-bit ix86 targets. */
/*#if !defined(__i386__)
#error "This tutorial needs to be compiled with a ix86-elf compiler"
#endif*/

/*
 * Hardware text mode color constants.
 *
 * In VGA text mode the screen can show 16 colors. Each color is a number
 * from 0 to 15, so it fits in 4 bits. These numbers are fixed by the
 * hardware; we just give them readable names.
 */
enum vga_color {
	COLOR_BLACK = 0,
	COLOR_BLUE = 1,
	COLOR_GREEN = 2,
	COLOR_CYAN = 3,
	COLOR_RED = 4,
	COLOR_MAGENTA = 5,
	COLOR_BROWN = 6,
	COLOR_LIGHT_GREY = 7,
	COLOR_DARK_GREY = 8,
	COLOR_LIGHT_BLUE = 9,
	COLOR_LIGHT_GREEN = 10,
	COLOR_LIGHT_CYAN = 11,
	COLOR_LIGHT_RED = 12,
	COLOR_LIGHT_MAGENTA = 13,
	COLOR_LIGHT_BROWN = 14,
	COLOR_WHITE = 15,
};

/*
 * Pack a foreground (text) color and a background color into one byte.
 *
 *     bit:   7 6 5 4   3 2 1 0
 *          +---------+---------+
 *          |   bg    |   fg    |
 *          +---------+---------+
 *
 * `bg << 4` shifts the background into the upper 4 bits, and `|` (bitwise OR)
 * combines it with the foreground in the lower 4 bits.
 * Example: fg = LIGHT_GREY (7), bg = BLACK (0)  ->  0x07
 */
uint8_t make_color(enum vga_color fg, enum vga_color bg) {
	return fg | bg << 4;
}

/*
 * Build one screen cell ("VGA entry"). Every character on screen takes
 * 2 bytes (16 bits) in video memory:
 *
 *     bit:  15 ........ 8   7 ......... 0
 *          +--------------+--------------+
 *          | color byte   | ASCII char   |
 *          +--------------+--------------+
 *
 * Example: 'A' (0x41) in light grey on black (0x07)  ->  0x0741
 */
uint16_t make_vgaentry(char c, uint8_t color) {
	uint16_t c16 = (unsigned char) c;
	uint16_t color16 = color;
	return c16 | color16 << 8;
}

/*
 * Our own strlen(): count characters until the terminating 0 byte.
 * C strings end with '\0', so "Hi" is stored as 'H', 'i', 0.
 * We have to write this ourselves because there is no C library in the kernel.
 */
size_t strlen(const char* str) {
	size_t ret = 0;
	while ( str[ret] != 0 )
		ret++;
	return ret;
}

/* The standard VGA text screen is 80 columns wide and 25 rows tall. */
static const size_t VGA_WIDTH = 80;
static const size_t VGA_HEIGHT = 25;

/*
 * Global state of our very simple "terminal" (text console).
 * There is no OS to keep this information for us, so we keep it ourselves.
 */
size_t terminal_row;         /* current cursor row    (0 .. 24) */
size_t terminal_column;      /* current cursor column (0 .. 79) */
uint8_t terminal_color;      /* color used for new characters   */
volatile uint16_t* terminal_buffer; /* pointer to the video memory     */

/*
 * Prepare the screen: reset the cursor, pick a default color and clear
 * every cell.
 */
void terminal_initialize() {
	terminal_row = 0;
	terminal_column = 0;
	terminal_color = make_color(COLOR_LIGHT_GREY, COLOR_BLACK);

	/*
	 * 0xB8000 is the physical memory address where the VGA card's text
	 * buffer lives. This is called MEMORY-MAPPED I/O: writing to these
	 * addresses does not store data in normal RAM, it changes what
	 * appears on the screen immediately.
	 *
	 * In a normal Linux program, touching this address would crash with
	 * a segmentation fault, because user programs are not allowed to
	 * access hardware directly. Only the kernel can do this.
	 */
	terminal_buffer = (volatile uint16_t*) 0xB8000;

	/*
	 * The screen is a 2D grid, but memory is a 1D list of cells stored
	 * row after row. So the cell at column x, row y is at
	 *     index = y * VGA_WIDTH + x
	 * Fill every cell with a space character to clear the screen.
	 */
	for (size_t y = 0; y < VGA_HEIGHT; y++) {
		for (size_t x = 0; x < VGA_WIDTH; x++) {
			const size_t index = y * VGA_WIDTH + x;
			terminal_buffer[index] = make_vgaentry(' ', terminal_color);
		}
	}
}

/* Change the color used for characters printed from now on. */
void terminal_setcolor(uint8_t color) {
	terminal_color = color;
}

/* Put one character, with a given color, at screen position (x, y). */
void terminal_putentryat(char c, uint8_t color, size_t x, size_t y) {
	const size_t index = y * VGA_WIDTH + x;
	terminal_buffer[index] = make_vgaentry(c, color);
}

/*
 * Print one character at the cursor position and move the cursor forward.
 * This is the kernel's equivalent of putchar().
 */
void terminal_putchar(char c) {
        /*
         * The VGA hardware does not understand '\n'; it would just draw a
         * strange symbol. So we handle newline in software: move the cursor
         * to the start of the next line and print nothing.
         */
        if (c == '\n') {
                terminal_column = 0;
                if (++terminal_row == VGA_HEIGHT)
                        terminal_row = 0;
                return;
        }
        terminal_putentryat(c, terminal_color, terminal_column, terminal_row);

        /*
         * Move right. At the end of a line, go to the next line.
         * At the bottom of the screen we wrap back to the top row and
         * overwrite old text. (A real terminal would SCROLL instead:
         * move every line up by one. Implementing that is a good exercise!)
         */
        if (++terminal_column == VGA_WIDTH) {
                terminal_column = 0;
                if (++terminal_row == VGA_HEIGHT) {
                        terminal_row = 0;
                }
        }
}

/* Print a whole string, one character at a time. */
void terminal_writestring(const char* data) {
	size_t datalen = strlen(data);
	for (size_t i = 0; i < datalen; i++)
		terminal_putchar(data[i]);
}

/*
 * kernel_main() - the entry point of our C code.
 *
 * It plays the same role as main() in a normal program, but nobody passes
 * it argc/argv and there is nobody to return to. It is called from boot.s;
 * if it ever returns, boot.s halts the CPU.
 *
 * (`extern "C"` only matters if this file is compiled as C++: it keeps the
 * function name exactly "kernel_main" so boot.s can find it.)
 */
#if defined(__cplusplus)
extern "C" /* Use C linkage for kernel_main. */
#endif
void kernel_main() {
	/* Initialize terminal interface */
	terminal_initialize();

        /* We can now output strings with newlines. */
        terminal_writestring("Hello, kernel World!\n");
}
