# psxstress - start-up and the instruction cache flush. Own code, GPL-3.0. No BIOS calls.
	.set noreorder
	.set noat

	.section .text.start, "ax", @progbits
	.globl __start
__start:
	lui $sp, 0x801F
	ori $sp, $sp, 0xFB00          # stack below the results block (0x801FFC00)
	lui $t0, 0x4000               # SR: COP2 (GTE) usable, interrupts off, kernel mode
	mtc0 $t0, $12
	nop
	la $t0, __bss_start
	la $t1, __bss_end
1:	beq $t0, $t1, 2f
	nop
	sw $zero, 0($t0)
	b 1b
	addiu $t0, $t0, 4
2:	jal main
	nop
3:	b 3b
	nop

# void flush_icache(void): invalidate the 4 KB I-cache after code was copied/patched in RAM (what the BIOS's
# FlushCache does; done here without the BIOS). Runs uncached from KSEG1 while the cache is isolated.
	.section .text, "ax", @progbits
	.globl flush_icache
flush_icache:
	la $t0, 1f
	lui $t1, 0xA000
	or $t0, $t0, $t1
	jr $t0
	nop
1:	mfc0 $t2, $12                 # save SR
	nop
	mtc0 $zero, $12
	nop
	lui $t3, 0xFFFE
	lw $t4, 0x130($t3)            # cache control
	li $t5, 0x804                 # I-cache enable + tag test mode
	sw $t5, 0x130($t3)
	nop
	lui $t6, 0x0001               # SR.IsC: isolate cache
	mtc0 $t6, $12
	nop
	nop
	li $t7, 0
	li $t8, 0x1000
2:	sw $zero, 0($t7)              # writes go to the cache tags: invalidate each 16-byte line
	addiu $t7, $t7, 16
	bne $t7, $t8, 2b
	nop
	mtc0 $zero, $12
	nop
	nop
	sw $t4, 0x130($t3)
	nop
	mtc0 $t2, $12
	nop
	jr $ra
	nop

# overlay "tunable" functions: their first instruction is rewritten at run time (code patched in RAM after it
# was loaded, like an overlay's fix-ups/stubs), followed by an I-cache flush.
	.section .ovla.text, "ax", @progbits
	.globl ovla_tunable
ovla_tunable:
	addiu $v0, $zero, 3
	jr $ra
	nop

	.section .ovlb.text, "ax", @progbits
	.globl ovlb_tunable
ovlb_tunable:
	addiu $v0, $zero, 5
	jr $ra
	nop
