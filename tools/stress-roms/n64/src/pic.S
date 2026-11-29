# n64stress - a position-independent leaf routine that the main program copies into a RAM buffer and runs from
# there (code loaded into RAM = dynarec invalidation). u32 pic_sum(const u32 *p, u32 n, u32 seed)  (GPL-3.0)
	.set noreorder
	.text
	.globl pic_sum
	.globl pic_sum_end
pic_sum:
	move  $v0, $a2
	beqz  $a1, 2f
	nop
1:	lw    $t0, 0($a0)
	addiu $a0, $a0, 4
	addiu $a1, $a1, -1
	xor   $v0, $v0, $t0
	sll   $t1, $v0, 5
	srl   $t2, $v0, 27
	or    $v0, $t1, $t2
	bnez  $a1, 1b
	addu  $v0, $v0, $t0
2:	jr    $ra
	nop
pic_sum_end:
