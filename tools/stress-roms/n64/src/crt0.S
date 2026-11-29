# n64stress start-up + exception handler (own code, GPL-3.0)
	.set noreorder
	.set noat
	.section .text.start, "ax"
	.globl _start
_start:
	li    $t0, 0x34000000        # CU1|CU0, FR=1 (n32: 32 64-bit FPRs), kernel mode, interrupts off
	mtc0  $t0, $12
	nop
	li    $t0, 0x01000000        # FCSR: flush denormals to zero
	ctc1  $t0, $31
	li    $sp, 0x800FFFF0
	# clear .bss
	la    $t0, __bss_start
	la    $t1, __bss_end
1:	sltu  $t2, $t0, $t1
	beqz  $t2, 2f
	nop
	sw    $zero, 0($t0)
	b     1b
	addiu $t0, $t0, 4
2:	# install the vectors: 0x000 TLB refill, 0x080 XTLB, 0x100 cache error, 0x180 general
	# (only registers named the same in o32 and n32: v0/v1, a0-a3, t0-t3)
	la    $t0, _vec_stub
	lw    $a0, 0($t0)
	lw    $a1, 4($t0)
	lw    $a2, 8($t0)
	lw    $a3, 12($t0)
	li    $t1, 0x80000000
	li    $t2, 4
3:	sw    $a0, 0($t1)
	sw    $a1, 4($t1)
	sw    $a2, 8($t1)
	sw    $a3, 12($t1)
	cache 0x19, 0($t1)           # write back D
	cache 0x10, 0($t1)           # invalidate I
	addiu $t2, $t2, -1
	bnez  $t2, 3b
	addiu $t1, $t1, 0x80
	jal   main
	nop
	b     .
	nop

# 4 instructions copied to each vector
_vec_stub:
	lui   $k0, %hi(_exception)
	addiu $k0, $k0, %lo(_exception)
	jr    $k0
	nop

	.text
	.globl _exception
# Only interrupts are expected. Uses k0/k1 only (the kernel registers), acks each RCP source and counts it.
_exception:
	mfc0  $k0, $13               # Cause
	andi  $k0, $k0, 0x7C
	bnez  $k0, _fatal
	nop
	lui   $k0, 0xA430
	lw    $k1, 8($k0)            # MI_INTR
	andi  $k1, $k1, 0x08
	beqz  $k1, 1f
	nop
	lui   $k0, 0xA440            # VI: ack by writing V_CURRENT
	sw    $zero, 0x10($k0)
	lui   $k0, %hi(g_vi_count)
	lw    $k1, %lo(g_vi_count)($k0)
	addiu $k1, $k1, 1
	sw    $k1, %lo(g_vi_count)($k0)
1:	lui   $k0, 0xA430
	lw    $k1, 8($k0)
	andi  $k1, $k1, 0x20
	beqz  $k1, 2f
	nop
	li    $k1, 0x800             # DP: MI_MODE clear-DP-interrupt
	sw    $k1, 0($k0)
	lui   $k0, %hi(g_dp_count)
	lw    $k1, %lo(g_dp_count)($k0)
	addiu $k1, $k1, 1
	sw    $k1, %lo(g_dp_count)($k0)
2:	lui   $k0, 0xA430
	lw    $k1, 8($k0)
	andi  $k1, $k1, 0x04
	beqz  $k1, 3f
	nop
	lui   $k0, 0xA450            # AI: write AI_STATUS
	sw    $zero, 0x0C($k0)
	lui   $k0, %hi(g_ai_count)
	lw    $k1, %lo(g_ai_count)($k0)
	addiu $k1, $k1, 1
	sw    $k1, %lo(g_ai_count)($k0)
3:	lui   $k0, 0xA430
	lw    $k1, 8($k0)
	andi  $k1, $k1, 0x10
	beqz  $k1, 4f
	nop
	lui   $k0, 0xA460            # PI: PI_STATUS bit 1
	li    $k1, 2
	sw    $k1, 0x10($k0)
	lui   $k0, %hi(g_pi_count)
	lw    $k1, %lo(g_pi_count)($k0)
	addiu $k1, $k1, 1
	sw    $k1, %lo(g_pi_count)($k0)
4:	lui   $k0, 0xA430
	lw    $k1, 8($k0)
	andi  $k1, $k1, 0x02
	beqz  $k1, 5f
	nop
	lui   $k0, 0xA480            # SI: write SI_STATUS
	sw    $zero, 0x18($k0)
5:	lui   $k0, 0xA430
	lw    $k1, 8($k0)
	andi  $k1, $k1, 0x01
	beqz  $k1, 6f
	nop
	lui   $k0, 0xA404            # SP: SP_STATUS clear-interrupt
	li    $k1, 0x08
	sw    $k1, 0x10($k0)
6:	eret

# anything else: record Cause/EPC/BadVAddr in the report block (0x80000420 + 0x1C..) and stop
_fatal:
	mfc0  $k0, $13
	lui   $k1, 0x8000
	sw    $k0, 0x43C($k1)        # g_report.exc_cause
	mfc0  $k0, $14
	sw    $k0, 0x438($k1)        # EPC
	mfc0  $k0, $8
	sw    $k0, 0x434($k1)        # BadVAddr
	b     .
	nop
