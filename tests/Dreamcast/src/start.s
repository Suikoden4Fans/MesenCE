!Start of the test programs: the stack, then main()
	.section .text.start
	.globl	_start
_start:
	mov.l	stack, r15
	!FPU: single precision, no exceptions
	mov.l	fpumode, r0
	lds	r0, fpscr
	mov.l	mainaddr, r0
	jsr	@r0
	nop
1:	bra	1b
	nop
	.align	2
stack:	.long	0x8CFF0000
fpumode:	.long	0x00040001
mainaddr:	.long	_main
