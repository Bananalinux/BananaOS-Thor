/* pspstress - linker script for a plain (non-relocatable) PSP ELF, loaded by PPSSPP at 0x08804000 like
 * pspsdk's static ELF homebrew. One RWX PT_LOAD; the module info and import tables are found by PPSSPP
 * through the section named .rodata.sceModuleInfo. GPL-3.0, own code. */
OUTPUT_FORMAT("elf32-tradlittlemips")
OUTPUT_ARCH(mips)
ENTRY(_start)

PHDRS { all PT_LOAD FLAGS(7); }

SECTIONS
{
  . = 0x08804000;
  .text : {
    KEEP(*(.text.start))
    . = ALIGN(16);
    __ovl_start = .;            /* code copied into RAM at run time (overlays, see ovl.c) */
    KEEP(*(.ovl))
    __ovl_end = .;
    *(.text .text.*)
  } :all
  .sceStub.text : { KEEP(*(.sceStub.text)) } :all
  .rodata.sceModuleInfo : { KEEP(*(.rodata.sceModuleInfo)) } :all
  .lib.ent : { __lib_ent_top = .; KEEP(*(.lib.ent)) __lib_ent_bottom = .; } :all
  .lib.stub : { __lib_stub_top = .; KEEP(*(.lib.stub)) __lib_stub_bottom = .; } :all
  .rodata.sceNid : { KEEP(*(.rodata.sceNid)) } :all
  .rodata : { *(.rodata .rodata.*) } :all
  .data : { *(.data .data.*) } :all
  . = ALIGN(16);
  _gp = . + 0x7ff0;
  .sdata : { *(.sdata .sdata.*) } :all
  .bss (NOLOAD) : {
    __bss_start = .;
    *(.sbss .sbss.*) *(.bss .bss.*) *(COMMON)
    . = ALIGN(16);
    __bss_end = .;
  } :all
  /DISCARD/ : { *(.MIPS.abiflags) *(.reginfo) *(.comment) *(.pdr) *(.gnu.attributes) *(.mdebug.*) *(.note.*) }
}
