/* pspstress - VFPU kernels. clang has no Allegrex target, so the VFPU instructions are emitted as .word.
 * The words were assembled from src/vfpu.asm with armips (PPSSPP ext/armips) and are listed next to the
 * source line they encode; regenerate with: armips -sym vfpu.sym vfpu.asm (see README). GPL-3.0, own code. */
	.set noreorder
	.set noat
	.text

/* void vfpu_xform4(const float m[16] a0, const float *in a1, float *out a2, int n a3) - out[i] = M * in[i] */
	.globl vfpu_xform4
	.type vfpu_xform4,@function
	.align 2
vfpu_xform4:
	.word 0xd8800000   /* lv.q C000, 0(a0)  */
	.word 0xd8810010   /* lv.q C010, 16(a0) */
	.word 0xd8820020   /* lv.q C020, 32(a0) */
	.word 0xd8830030   /* lv.q C030, 48(a0) */
1:	.word 0xd8a40000   /* lv.q C100, 0(a1)  */
	.word 0xf184a085   /* vtfm4.q C110, E000, C100 (E = transposed: M * v with column-major M) */
	.word 0xf8c50000   /* sv.q C110, 0(a2)  */
	addiu $a1, $a1, 16
	addiu $a3, $a3, -1
	bnez  $a3, 1b
	addiu $a2, $a2, 16
	jr    $ra
	nop
	.size vfpu_xform4, .-vfpu_xform4

/* void vfpu_matmul4(float out[16] a0, const float a[16] a1, const float b[16] a2) - out = a * b (column-major) */
	.globl vfpu_matmul4
	.type vfpu_matmul4,@function
	.align 2
vfpu_matmul4:
	.word 0xd8a00000   /* lv.q C000, 0(a1)  */
	.word 0xd8a10010   /* lv.q C010, 16(a1) */
	.word 0xd8a20020   /* lv.q C020, 32(a1) */
	.word 0xd8a30030   /* lv.q C030, 48(a1) */
	.word 0xd8c40000   /* lv.q C100, 0(a2)  */
	.word 0xd8c50010   /* lv.q C110, 16(a2) */
	.word 0xd8c60020   /* lv.q C120, 32(a2) */
	.word 0xd8c70030   /* lv.q C130, 48(a2) */
	.word 0xf004a088   /* vmmul.q M200, M000, M100 */
	.word 0xf8880000   /* sv.q C200, 0(a0)  */
	.word 0xf8890010   /* sv.q C210, 16(a0) */
	.word 0xf88a0020   /* sv.q C220, 32(a0) */
	.word 0xf88b0030   /* sv.q C230, 48(a0) */
	jr    $ra
	nop
	.size vfpu_matmul4, .-vfpu_matmul4

/* void vfpu_scale_add(float *dst a0, const float *src a1, int n4 a2, const float k4[4] a3) - dst += src * k4 */
	.globl vfpu_scale_add
	.type vfpu_scale_add,@function
	.align 2
vfpu_scale_add:
	.word 0xd8ec0000   /* lv.q C300, 0(a3)  */
2:	.word 0xd88d0000   /* lv.q C310, 0(a0)  */
	.word 0xd8ae0000   /* lv.q C320, 0(a1)  */
	.word 0x640c8e8f   /* vmul.q C330, C320, C300 */
	.word 0x600f8d8d   /* vadd.q C310, C310, C330 */
	.word 0xf88d0000   /* sv.q C310, 0(a0)  */
	addiu $a0, $a0, 16
	addiu $a2, $a2, -1
	bnez  $a2, 2b
	addiu $a1, $a1, 16
	jr    $ra
	nop
	.size vfpu_scale_add, .-vfpu_scale_add
