; pspstress - VFPU kernels (source of the .words in vfpu.S). GPL-3.0, own code. Assemble: armips -sym vfpu.sym vfpu.asm
.psp
.create "vfpu.bin",0
; void vfpu_xform4(const float m[16] (a0), const float *in (a1), float *out (a2), int n (a3))
vfpu_xform4:
  lv.q C000, 0(a0)
  lv.q C010, 16(a0)
  lv.q C020, 32(a0)
  lv.q C030, 48(a0)
@@loop:
  lv.q C100, 0(a1)
  vtfm4.q C110, E000, C100
  sv.q C110, 0(a2)
  addiu a1, a1, 16
  addiu a3, a3, -1
  bnez a3, @@loop
  addiu a2, a2, 16
  jr ra
  nop
; void vfpu_matmul4(float out[16] (a0), const float a[16] (a1), const float b[16] (a2))  out = a*b, column-major
vfpu_matmul4:
  lv.q C000, 0(a1)
  lv.q C010, 16(a1)
  lv.q C020, 32(a1)
  lv.q C030, 48(a1)
  lv.q C100, 0(a2)
  lv.q C110, 16(a2)
  lv.q C120, 32(a2)
  lv.q C130, 48(a2)
  vmmul.q M200, M000, M100
  sv.q C200, 0(a0)
  sv.q C210, 16(a0)
  sv.q C220, 32(a0)
  sv.q C230, 48(a0)
  jr ra
  nop
; void vfpu_scale_add(float *dst (a0), const float *src (a1), int n4 (a2), const float k4[4] (a3)) dst += src*k4 (k4 replicated)
vfpu_scale_add:
  lv.q C300, 0(a3)
@@l2:
  lv.q C310, 0(a0)
  lv.q C320, 0(a1)
  vmul.q C330, C320, C300
  vadd.q C310, C310, C330
  sv.q C310, 0(a0)
  addiu a0, a0, 16
  addiu a2, a2, -1
  bnez a2, @@l2
  addiu a1, a1, 16
  jr ra
  nop
.close
