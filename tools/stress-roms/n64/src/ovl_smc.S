# n64stress - the self-modified routine in the overlay (own code, GPL-3.0). The main program rewrites the 16-bit
# immediate of the instruction at ovl_smc_site, writes the D-cache line back and invalidates the I-cache line.
	.set noreorder
	.section .ovl.text, "ax"
	.globl ovl_smc
	.globl ovl_smc_site
ovl_smc:
ovl_smc_site:
	addiu $v0, $a0, 1
	jr    $ra
	xor   $v0, $v0, $a0
