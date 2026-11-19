# n64stress - the mixer's inner loop (own code, GPL-3.0). Hand-written like the hot loops of real audio code:
# linear-interpolating resampler + L/R gain into an interleaved 32-bit accumulator buffer.
# u32 mix_run(const s16 *d, u32 pos, u32 step, s32 *lr, u32 n, s32 vl, s32 vr)   (n32 ABI: a0..a6 = $4..$10)
	.set noreorder
	.text
	.globl mix_run
mix_run:
	beqz  $8, 2f
	move  $2, $5
1:	srl   $12, $2, 16            # sample index
	sll   $12, $12, 1
	addu  $12, $4, $12
	lh    $13, 0($12)            # a = d[i]
	lh    $14, 2($12)            # b = d[i + 1]
	srl   $15, $2, 1
	andi  $15, $15, 0x7FFF       # 15-bit fraction
	subu  $14, $14, $13
	mult  $14, $15
	mflo  $14
	sra   $14, $14, 15
	addu  $13, $13, $14          # s = a + (b - a) * frac
	mult  $13, $9
	mflo  $14
	lw    $15, 0($7)
	addu  $15, $15, $14
	sw    $15, 0($7)             # L += s * vl
	mult  $13, $10
	mflo  $14
	lw    $15, 4($7)
	addu  $15, $15, $14
	sw    $15, 4($7)             # R += s * vr
	addiu $8, $8, -1
	addiu $7, $7, 8
	bnez  $8, 1b
	addu  $2, $2, $6             # pos += step (delay slot)
2:	jr    $ra
	nop
