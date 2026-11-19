/* n64stress main image: KSEG0 0x80001000 (loaded by the boot stub from ROM 0x1000); overlay at 0x7F000000 */
OUTPUT_ARCH(mips)
ENTRY(_start)
SECTIONS
{
	. = 0x80001000;
	.text : {
		KEEP(*(.text.start))
		*(EXCLUDE_FILE(*ovl.o *ovl_smc.o) .text .text.*)
	}
	.rodata : { *(EXCLUDE_FILE(*ovl.o *ovl_smc.o) .rodata .rodata.*) }
	.data : { *(EXCLUDE_FILE(*ovl.o *ovl_smc.o) .data .data.* .sdata .sdata.*) }
	. = ALIGN(8);
	__image_end = .;
	.bss (NOLOAD) : {
		__bss_start = .;
		*(EXCLUDE_FILE(*ovl.o *ovl_smc.o) .bss .bss.* .sbss .sbss.* COMMON)
		. = ALIGN(8);
		__bss_end = .;
	}
	ASSERT(__bss_end < 0x800F0000, "main image + bss too big (stack lives below 0x80100000)")

	.ovl 0x7F000000 : AT(0x90000000) {
		KEEP(*(.ovl.head))
		*ovl_smc.o(.ovl.text)
		*ovl.o(.text .text.* .rodata .rodata.* .data .data.* .sdata .sdata.* .bss .bss.* .sbss .sbss.* COMMON)
		. = ALIGN(16);
	}
	__ovl_size = SIZEOF(.ovl);
	/DISCARD/ : { *(.MIPS.abiflags) *(.reginfo) *(.pdr) *(.comment) *(.gnu.attributes) *(.mdebug*) }
}
