@The program of the sound processor (ARM7): starts channel 1, then counts
	.text
	.arm
	b	start			@Reset
	b	.			@The other vectors aren't used
	b	.
	b	.
	b	.
	b	.
	b	.
	b	.
start:
	ldr	r0, =0x00800080		@Registers of channel 1
	ldr	r1, =0x40C8		@Address of the wave: after the 100 samples of channel 0
	str	r1, [r0, #0x04]
	mov	r1, #0
	str	r1, [r0, #0x08]
	mov	r1, #50
	str	r1, [r0, #0x0C]
	mov	r1, #0x1F
	str	r1, [r0, #0x10]
	str	r1, [r0, #0x14]
	mov	r1, #0
	str	r1, [r0, #0x18]
	str	r1, [r0, #0x1C]
	str	r1, [r0, #0x20]
	ldr	r1, =0x0F0F
	str	r1, [r0, #0x24]
	mov	r1, #0x24
	str	r1, [r0, #0x28]
	ldr	r1, =0xC200
	str	r1, [r0]
	mov	r2, #0x3000
	mov	r3, #0
loop:
	add	r3, r3, #1
	str	r3, [r2]
	b	loop
	.ltorg
