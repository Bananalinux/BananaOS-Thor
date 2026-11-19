# n64stress boot stub (own code, GPL-3.0). Placed at ROM 0x40; the PIF (or the emulator's HLE of it) copies ROM
# 0x40..0xFFF into SP DMEM and runs it at 0xA4000040. This is NOT Nintendo's IPL3: it does no CIC handshake, no
# RDRAM init (emulators bring RDRAM up themselves) and no checksum. It PI-DMAs the program image from ROM 0x1000
# to RDRAM 0x1000 (KSEG0 0x80001000) and jumps there.
	.set noreorder
	.set noat
	.text
	.globl _boot
_boot:
	lui   $t0, 0xA460            # PI
1:	lw    $t1, 0x10($t0)         # PI_STATUS: wait DMA/IO idle
	andi  $t1, $t1, 3
	bnez  $t1, 1b
	nop
	li    $t1, 0x00001000        # RDRAM destination (physical)
	sw    $t1, 0x00($t0)
	li    $t1, 0x10001000        # cart ROM 0x1000
	sw    $t1, 0x04($t0)
	li    $t1, (PROG_SIZE - 1)
	sw    $t1, 0x0C($t0)         # PI_WR_LEN: cart -> RDRAM, starts the DMA
2:	lw    $t1, 0x10($t0)
	andi  $t1, $t1, 3
	bnez  $t1, 2b
	nop
	li    $t1, 2                 # clear the PI interrupt
	sw    $t1, 0x10($t0)
	li    $sp, 0x800FFFF0
	li    $t3, 0x80001000
	jr    $t3
	nop
