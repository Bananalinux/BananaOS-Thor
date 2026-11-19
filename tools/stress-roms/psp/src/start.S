/* pspstress - entry point + module info. GPL-3.0, own code (no pspsdk).
 * The kernel (PPSSPP's HLE loader) starts _start on a small root thread with gp from the module info;
 * like pspsdk's crt0 we clear .bss and hand over to a real main thread (created in crt_main, main.c). */
	.set noreorder
	.set noat

	.section .text.start,"ax",@progbits
	.globl _start
	.type _start,@function
_start:
	lui   $gp, %hi(_gp)
	addiu $gp, $gp, %lo(_gp)
	lui   $t0, %hi(__bss_start)
	addiu $t0, $t0, %lo(__bss_start)
	lui   $t1, %hi(__bss_end)
	addiu $t1, $t1, %lo(__bss_end)
1:	sltu  $t2, $t0, $t1
	beqz  $t2, 2f
	nop
	sw    $zero, 0($t0)
	b     1b
	addiu $t0, $t0, 4
2:	j     crt_main            /* crt_main(argc a0, argp a1) never returns */
	nop
	.size _start, .-_start

/* PspModuleInfo (PPSSPP Core/HLE/sceKernelModule.h): attrs, version, name[28], gp, libent, libentend,
 * libstub, libstubend. User mode (attr 0). */
	.section .rodata.sceModuleInfo,"a",@progbits
	.align 4
	.globl module_info
module_info:
	.hword 0x0000, 0x0101
	.ascii "pspstress"
	.space 28 - 9
	.word _gp
	.word __lib_ent_top, __lib_ent_bottom
	.word __lib_stub_top, __lib_stub_bottom

/* Export table: the "syslib" entry every PSP module carries, exporting module_info (NID 0xF01D73A7) and
 * module_sdk_version (0x11B97506), as pspsdk's PSP_MODULE_INFO does. */
	.section .rodata.sceResident,"a",@progbits
	.align 2
syslib_nids:
	.word 0xF01D73A7, 0x11B97506
	.word module_info, sdk_version
sdk_version:
	.word 0x06060010

	.section .lib.ent,"a",@progbits
	.align 2
	.word 0                 /* name 0 = syslib */
	.hword 0x0000, 0x8000   /* version, attr */
	.byte 4, 2              /* entry size (words), variable count */
	.hword 0                /* function count */
	.word syslib_nids
