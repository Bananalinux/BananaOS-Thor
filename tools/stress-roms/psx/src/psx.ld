/* psxstress - PS-X EXE layout: loaded at 0x80010000; two overlays share OVL_BASE (0x801C0000), their load
   images sit after .data in the EXE. GPL-3.0. */
ENTRY(__start)
SECTIONS
{
	. = 0x80010000;
	.text : { *(.text.start) *(.text .text.*) }
	.rodata : { *(.rodata .rodata.*) }
	.data : { *(.data .data.*) *(.sdata .sdata.*) }
	.got : { *(.got) }
	OVERLAY 0x801C0000 : AT(LOADADDR(.got) + SIZEOF(.got))
	{
		.ovla { *(.ovla.hdr) *(.ovla.text) }
		.ovlb { *(.ovlb.hdr) *(.ovlb.text) }
	}
	__ovla_load = LOADADDR(.ovla);
	__ovla_size = SIZEOF(.ovla);
	__ovlb_load = LOADADDR(.ovlb);
	__ovlb_size = SIZEOF(.ovlb);
	__image_end = ALIGN(LOADADDR(.ovlb) + SIZEOF(.ovlb), 16);
	.bss __image_end (NOLOAD) : { __bss_start = .; *(.bss .bss.*) *(.sbss .sbss.*) *(COMMON) . = ALIGN(4); __bss_end = .; }
	ASSERT(__bss_end <= 0x801C0000, "bss runs into the overlay area")
	ASSERT(SIZEOF(.ovla) <= 0x4000 && SIZEOF(.ovlb) <= 0x4000, "overlay too big")
	/DISCARD/ : { *(.MIPS.abiflags) *(.reginfo) *(.pdr) *(.comment) *(.mdebug*) *(.gnu.attributes) *(.MIPS.options) }
}
