# Atteint depuis la fin de la fonction d'init 0x8010e27c, détournée en 0x8010e306.
# On installe le crochet, puis on exécute la fin de fonction remplacée.
	.set	mips16
	.set	noreorder
	.section .entree, "ax"
	.align	2
	.globl	entree
	.ent	entree
entree:
	addiu	$sp, -24
	lw	$2, 1f
	jalr	$2
	nop
	addiu	$sp, 24
	lw	$7, 36($sp)
	lw	$17, 32($sp)
	lw	$16, 28($sp)
	jr	$7
	addiu	$sp, 40
	.align	2
1:	.word	installer
	.end	entree
