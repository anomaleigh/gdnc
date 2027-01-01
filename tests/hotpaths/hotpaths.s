== hot_untyped_add (86 instructions)
	stp	d9, d8, [sp, #-0x40]!
	stp	x22, x21, [sp, #0x10]
	stp	x20, x19, [sp, #0x20]
	stp	x29, x30, [sp, #0x30]
	add	x29, sp, #0x30
	mov	x19, x2
	mov	x20, x1
	mov	x21, x0
	adrp	x8, hot_untyped_add::place@PAGE21
	ldr	w9, [x8] ; hot_untyped_add::place@PAGEOFF12
	ldr	w8, [x0]
	cbz	w9, L2
	ldr	w9, [x20]
	cmp	w8, #0x2
	ccmp	w9, #0x2, #0x0, eq
	b.eq	L5
	and	w10, w8, #0xfffffffe
	and	w11, w9, #0xfffffffe
	cmp	w10, #0x2
	ccmp	w11, #0x2, #0x0, eq
	b.ne	L3
	ldr	x10, [x21, #0x8]
	scvtf	d0, x10
	fmov	d1, x10
	cmp	w8, #0x2
	fcsel	d0, d0, d1, eq
	ldr	x8, [x20, #0x8]
	scvtf	d1, x8
	fmov	d2, x8
	cmp	w9, #0x2
	fcsel	d1, d1, d2, eq
	fadd	d8, d0, d1
	ldr	w8, [x19]
	mov	w9, #0x1
	lsl	x8, x9, x8
	mov	w9, #0xf7ef
	movk	w9, #0x90, lsl #16
	tst	x8, x9
	b.ne	L1
	mov	x0, x19
	bl	gdnc::release_counted(godot::Variant&)@BRANCH26
L1:
	mov	w8, #0x3
	str	w8, [x19]
	str	d8, [x19, #0x8]
	b	L7
L2:
	ldr	w9, [x20]
	orr	w8, w8, w9
	cbnz	w8, L4
L3:
	mov	w0, #0x6
	mov	x1, x21
	mov	x2, x20
	mov	x3, x19
	bl	gdnc::evaluate_engine(godot::Variant::Operator, godot::Variant const&, godot::Variant const&, godot::Variant&)@BRANCH26
	tbnz	w0, #0x0, L7
L4:
	adrp	x4, hot_untyped_add::place@PAGE21
	add	x4, x4, #0x0 ; hot_untyped_add::place@PAGEOFF12
	mov	w0, #0x6
	mov	x1, x21
	mov	x2, x20
	mov	x3, x19
	ldp	x29, x30, [sp, #0x30]
	ldp	x20, x19, [sp, #0x20]
	ldp	x22, x21, [sp, #0x10]
	ldp	d9, d8, [sp], #0x40
	b	gdnc::evaluate_at_place(godot::Variant::Operator, godot::Variant const&, godot::Variant const&, godot::Variant&, std::__1::atomic<unsigned int>&)@BRANCH26
L5:
	ldr	x8, [x21, #0x8]
	ldr	w9, [x19]
	ldr	x10, [x20, #0x8]
	add	x20, x10, x8
	mov	w8, #0x1
	lsl	x8, x8, x9
	mov	w9, #0xf7ef
	movk	w9, #0x90, lsl #16
	tst	x8, x9
	b.ne	L6
	mov	x0, x19
	bl	gdnc::release_counted(godot::Variant&)@BRANCH26
L6:
	mov	w8, #0x2
	str	w8, [x19]
	str	x20, [x19, #0x8]
L7:
	mov	w0, #0x1
	ldp	x29, x30, [sp, #0x30]
	ldp	x20, x19, [sp, #0x20]
	ldp	x22, x21, [sp, #0x10]
	ldp	d9, d8, [sp], #0x40
	ret

== hot_untyped_subtract (86 instructions)
	stp	d9, d8, [sp, #-0x40]!
	stp	x22, x21, [sp, #0x10]
	stp	x20, x19, [sp, #0x20]
	stp	x29, x30, [sp, #0x30]
	add	x29, sp, #0x30
	mov	x19, x2
	mov	x20, x1
	mov	x21, x0
	adrp	x8, hot_untyped_subtract::place@PAGE21
	ldr	w9, [x8] ; hot_untyped_subtract::place@PAGEOFF12
	ldr	w8, [x0]
	cbz	w9, L2
	ldr	w9, [x20]
	cmp	w8, #0x2
	ccmp	w9, #0x2, #0x0, eq
	b.eq	L5
	and	w10, w8, #0xfffffffe
	and	w11, w9, #0xfffffffe
	cmp	w10, #0x2
	ccmp	w11, #0x2, #0x0, eq
	b.ne	L3
	ldr	x10, [x21, #0x8]
	scvtf	d0, x10
	fmov	d1, x10
	cmp	w8, #0x2
	fcsel	d0, d0, d1, eq
	ldr	x8, [x20, #0x8]
	scvtf	d1, x8
	fmov	d2, x8
	cmp	w9, #0x2
	fcsel	d1, d1, d2, eq
	fsub	d8, d0, d1
	ldr	w8, [x19]
	mov	w9, #0x1
	lsl	x8, x9, x8
	mov	w9, #0xf7ef
	movk	w9, #0x90, lsl #16
	tst	x8, x9
	b.ne	L1
	mov	x0, x19
	bl	gdnc::release_counted(godot::Variant&)@BRANCH26
L1:
	mov	w8, #0x3
	str	w8, [x19]
	str	d8, [x19, #0x8]
	b	L7
L2:
	ldr	w9, [x20]
	orr	w8, w8, w9
	cbnz	w8, L4
L3:
	mov	w0, #0x7
	mov	x1, x21
	mov	x2, x20
	mov	x3, x19
	bl	gdnc::evaluate_engine(godot::Variant::Operator, godot::Variant const&, godot::Variant const&, godot::Variant&)@BRANCH26
	tbnz	w0, #0x0, L7
L4:
	adrp	x4, hot_untyped_subtract::place@PAGE21
	add	x4, x4, #0x0 ; hot_untyped_subtract::place@PAGEOFF12
	mov	w0, #0x7
	mov	x1, x21
	mov	x2, x20
	mov	x3, x19
	ldp	x29, x30, [sp, #0x30]
	ldp	x20, x19, [sp, #0x20]
	ldp	x22, x21, [sp, #0x10]
	ldp	d9, d8, [sp], #0x40
	b	gdnc::evaluate_at_place(godot::Variant::Operator, godot::Variant const&, godot::Variant const&, godot::Variant&, std::__1::atomic<unsigned int>&)@BRANCH26
L5:
	ldr	x8, [x21, #0x8]
	ldr	w9, [x19]
	ldr	x10, [x20, #0x8]
	sub	x20, x8, x10
	mov	w8, #0x1
	lsl	x8, x8, x9
	mov	w9, #0xf7ef
	movk	w9, #0x90, lsl #16
	tst	x8, x9
	b.ne	L6
	mov	x0, x19
	bl	gdnc::release_counted(godot::Variant&)@BRANCH26
L6:
	mov	w8, #0x2
	str	w8, [x19]
	str	x20, [x19, #0x8]
L7:
	mov	w0, #0x1
	ldp	x29, x30, [sp, #0x30]
	ldp	x20, x19, [sp, #0x20]
	ldp	x22, x21, [sp, #0x10]
	ldp	d9, d8, [sp], #0x40
	ret

== hot_untyped_multiply (86 instructions)
	stp	d9, d8, [sp, #-0x40]!
	stp	x22, x21, [sp, #0x10]
	stp	x20, x19, [sp, #0x20]
	stp	x29, x30, [sp, #0x30]
	add	x29, sp, #0x30
	mov	x19, x2
	mov	x20, x1
	mov	x21, x0
	adrp	x8, hot_untyped_multiply::place@PAGE21
	ldr	w9, [x8] ; hot_untyped_multiply::place@PAGEOFF12
	ldr	w8, [x0]
	cbz	w9, L2
	ldr	w9, [x20]
	cmp	w8, #0x2
	ccmp	w9, #0x2, #0x0, eq
	b.eq	L5
	and	w10, w8, #0xfffffffe
	and	w11, w9, #0xfffffffe
	cmp	w10, #0x2
	ccmp	w11, #0x2, #0x0, eq
	b.ne	L3
	ldr	x10, [x21, #0x8]
	scvtf	d0, x10
	fmov	d1, x10
	cmp	w8, #0x2
	fcsel	d0, d0, d1, eq
	ldr	x8, [x20, #0x8]
	scvtf	d1, x8
	fmov	d2, x8
	cmp	w9, #0x2
	fcsel	d1, d1, d2, eq
	fmul	d8, d0, d1
	ldr	w8, [x19]
	mov	w9, #0x1
	lsl	x8, x9, x8
	mov	w9, #0xf7ef
	movk	w9, #0x90, lsl #16
	tst	x8, x9
	b.ne	L1
	mov	x0, x19
	bl	gdnc::release_counted(godot::Variant&)@BRANCH26
L1:
	mov	w8, #0x3
	str	w8, [x19]
	str	d8, [x19, #0x8]
	b	L7
L2:
	ldr	w9, [x20]
	orr	w8, w8, w9
	cbnz	w8, L4
L3:
	mov	w0, #0x8
	mov	x1, x21
	mov	x2, x20
	mov	x3, x19
	bl	gdnc::evaluate_engine(godot::Variant::Operator, godot::Variant const&, godot::Variant const&, godot::Variant&)@BRANCH26
	tbnz	w0, #0x0, L7
L4:
	adrp	x4, hot_untyped_multiply::place@PAGE21
	add	x4, x4, #0x0 ; hot_untyped_multiply::place@PAGEOFF12
	mov	w0, #0x8
	mov	x1, x21
	mov	x2, x20
	mov	x3, x19
	ldp	x29, x30, [sp, #0x30]
	ldp	x20, x19, [sp, #0x20]
	ldp	x22, x21, [sp, #0x10]
	ldp	d9, d8, [sp], #0x40
	b	gdnc::evaluate_at_place(godot::Variant::Operator, godot::Variant const&, godot::Variant const&, godot::Variant&, std::__1::atomic<unsigned int>&)@BRANCH26
L5:
	ldr	x8, [x21, #0x8]
	ldr	w9, [x19]
	ldr	x10, [x20, #0x8]
	mul	x20, x10, x8
	mov	w8, #0x1
	lsl	x8, x8, x9
	mov	w9, #0xf7ef
	movk	w9, #0x90, lsl #16
	tst	x8, x9
	b.ne	L6
	mov	x0, x19
	bl	gdnc::release_counted(godot::Variant&)@BRANCH26
L6:
	mov	w8, #0x2
	str	w8, [x19]
	str	x20, [x19, #0x8]
L7:
	mov	w0, #0x1
	ldp	x29, x30, [sp, #0x30]
	ldp	x20, x19, [sp, #0x20]
	ldp	x22, x21, [sp, #0x10]
	ldp	d9, d8, [sp], #0x40
	ret

== hot_untyped_less (84 instructions)
	stp	d9, d8, [sp, #-0x40]!
	stp	x22, x21, [sp, #0x10]
	stp	x20, x19, [sp, #0x20]
	stp	x29, x30, [sp, #0x30]
	add	x29, sp, #0x30
	mov	x19, x2
	mov	x20, x1
	mov	x21, x0
	adrp	x8, hot_untyped_less::place@PAGE21
	ldr	w9, [x8] ; hot_untyped_less::place@PAGEOFF12
	ldr	w8, [x0]
	cbz	w9, L2
	ldr	w9, [x20]
	cmp	w8, #0x2
	ccmp	w9, #0x2, #0x0, eq
	b.eq	L5
	and	w10, w8, #0xfffffffe
	and	w11, w9, #0xfffffffe
	cmp	w10, #0x2
	ccmp	w11, #0x2, #0x0, eq
	b.ne	L3
	ldr	x10, [x21, #0x8]
	scvtf	d0, x10
	fmov	d1, x10
	cmp	w8, #0x2
	fcsel	d8, d0, d1, eq
	ldr	x8, [x20, #0x8]
	scvtf	d0, x8
	fmov	d1, x8
	cmp	w9, #0x2
	fcsel	d9, d0, d1, eq
	ldr	w8, [x19]
	mov	w20, #0x1
	lsl	x8, x20, x8
	mov	w9, #0xf7ef
	movk	w9, #0x90, lsl #16
	tst	x8, x9
	b.ne	L1
	mov	x0, x19
	bl	gdnc::release_counted(godot::Variant&)@BRANCH26
L1:
	fcmp	d8, d9
	cset	w8, mi
	b	L7
L2:
	ldr	w9, [x20]
	orr	w8, w8, w9
	cbnz	w8, L4
L3:
	mov	w0, #0x2
	mov	x1, x21
	mov	x2, x20
	mov	x3, x19
	bl	gdnc::evaluate_engine(godot::Variant::Operator, godot::Variant const&, godot::Variant const&, godot::Variant&)@BRANCH26
	tbnz	w0, #0x0, L8
L4:
	adrp	x4, hot_untyped_less::place@PAGE21
	add	x4, x4, #0x0 ; hot_untyped_less::place@PAGEOFF12
	mov	w0, #0x2
	mov	x1, x21
	mov	x2, x20
	mov	x3, x19
	ldp	x29, x30, [sp, #0x30]
	ldp	x20, x19, [sp, #0x20]
	ldp	x22, x21, [sp, #0x10]
	ldp	d9, d8, [sp], #0x40
	b	gdnc::evaluate_at_place(godot::Variant::Operator, godot::Variant const&, godot::Variant const&, godot::Variant&, std::__1::atomic<unsigned int>&)@BRANCH26
L5:
	ldr	x21, [x21, #0x8]
	ldr	w8, [x19]
	ldr	x22, [x20, #0x8]
	mov	w20, #0x1
	lsl	x8, x20, x8
	mov	w9, #0xf7ef
	movk	w9, #0x90, lsl #16
	tst	x8, x9
	b.ne	L6
	mov	x0, x19
	bl	gdnc::release_counted(godot::Variant&)@BRANCH26
L6:
	cmp	x21, x22
	cset	w8, lt
L7:
	str	w20, [x19]
	strb	w8, [x19, #0x8]
L8:
	mov	w0, #0x1
	ldp	x29, x30, [sp, #0x30]
	ldp	x20, x19, [sp, #0x20]
	ldp	x22, x21, [sp, #0x10]
	ldp	d9, d8, [sp], #0x40
	ret

== hot_untyped_equal (102 instructions)
	stp	d9, d8, [sp, #-0x40]!
	stp	x22, x21, [sp, #0x10]
	stp	x20, x19, [sp, #0x20]
	stp	x29, x30, [sp, #0x30]
	add	x29, sp, #0x30
	mov	x19, x2
	mov	x20, x1
	mov	x21, x0
	adrp	x8, hot_untyped_equal::place@PAGE21
	ldr	w9, [x8] ; hot_untyped_equal::place@PAGEOFF12
	ldr	w8, [x0]
	cbz	w9, L2
	ldr	w9, [x20]
	cmp	w8, #0x2
	ccmp	w9, #0x2, #0x0, eq
	b.eq	L5
	and	w10, w8, #0xfffffffe
	and	w11, w9, #0xfffffffe
	cmp	w10, #0x2
	ccmp	w11, #0x2, #0x0, eq
	b.eq	L7
	cmp	w8, #0x1
	ccmp	w9, #0x1, #0x0, eq
	b.ne	L3
	ldrb	w8, [x21, #0x8]
	ldr	w9, [x19]
	ldrb	w10, [x20, #0x8]
	eor	w8, w10, w8
	eor	w20, w8, #0x1
	mov	w21, #0x1
	lsl	x8, x21, x9
	mov	w9, #0xf7ef
	movk	w9, #0x90, lsl #16
	tst	x8, x9
	b.ne	L1
	mov	x0, x19
	bl	gdnc::release_counted(godot::Variant&)@BRANCH26
L1:
	and	w8, w20, #0x1
	str	w21, [x19]
	b	L10
L2:
	ldr	w9, [x20]
	orr	w8, w8, w9
	cbnz	w8, L4
L3:
	mov	w0, #0x0
	mov	x1, x21
	mov	x2, x20
	mov	x3, x19
	bl	gdnc::evaluate_engine(godot::Variant::Operator, godot::Variant const&, godot::Variant const&, godot::Variant&)@BRANCH26
	tbnz	w0, #0x0, L11
L4:
	adrp	x4, hot_untyped_equal::place@PAGE21
	add	x4, x4, #0x0 ; hot_untyped_equal::place@PAGEOFF12
	mov	w0, #0x0
	mov	x1, x21
	mov	x2, x20
	mov	x3, x19
	ldp	x29, x30, [sp, #0x30]
	ldp	x20, x19, [sp, #0x20]
	ldp	x22, x21, [sp, #0x10]
	ldp	d9, d8, [sp], #0x40
	b	gdnc::evaluate_at_place(godot::Variant::Operator, godot::Variant const&, godot::Variant const&, godot::Variant&, std::__1::atomic<unsigned int>&)@BRANCH26
L5:
	ldr	x21, [x21, #0x8]
	ldr	w8, [x19]
	ldr	x22, [x20, #0x8]
	mov	w20, #0x1
	lsl	x8, x20, x8
	mov	w9, #0xf7ef
	movk	w9, #0x90, lsl #16
	tst	x8, x9
	b.ne	L6
	mov	x0, x19
	bl	gdnc::release_counted(godot::Variant&)@BRANCH26
L6:
	cmp	x21, x22
	b	L9
L7:
	ldr	x10, [x21, #0x8]
	scvtf	d0, x10
	fmov	d1, x10
	cmp	w8, #0x2
	fcsel	d8, d0, d1, eq
	ldr	x8, [x20, #0x8]
	scvtf	d0, x8
	fmov	d1, x8
	cmp	w9, #0x2
	fcsel	d9, d0, d1, eq
	ldr	w8, [x19]
	mov	w20, #0x1
	lsl	x8, x20, x8
	mov	w9, #0xf7ef
	movk	w9, #0x90, lsl #16
	tst	x8, x9
	b.ne	L8
	mov	x0, x19
	bl	gdnc::release_counted(godot::Variant&)@BRANCH26
L8:
	fcmp	d8, d9
L9:
	cset	w8, eq
	str	w20, [x19]
L10:
	strb	w8, [x19, #0x8]
L11:
	mov	w0, #0x1
	ldp	x29, x30, [sp, #0x30]
	ldp	x20, x19, [sp, #0x20]
	ldp	x22, x21, [sp, #0x10]
	ldp	d9, d8, [sp], #0x40
	ret

== hot_untyped_divide (79 instructions)
	stp	d9, d8, [sp, #-0x30]!
	stp	x20, x19, [sp, #0x10]
	stp	x29, x30, [sp, #0x20]
	add	x29, sp, #0x20
	mov	x19, x2
	mov	x2, x1
	mov	x1, x0
	ldr	w9, [x0]
	ldr	w8, [x2]
	adrp	x10, hot_untyped_divide::place@PAGE21
	ldr	w10, [x10] ; hot_untyped_divide::place@PAGEOFF12
	orr	w11, w8, w9, lsl #8
	cmp	w8, #0x2
	ccmp	w9, #0x2, #0x0, eq
	ccmp	w10, w11, #0x0, eq
	b.eq	L2
	and	w12, w9, #0xfffffffe
	and	w13, w8, #0xfffffffe
	cmp	w10, w11
	ccmp	w12, #0x2, #0x0, eq
	ccmp	w13, #0x2, #0x0, eq
	b.ne	L3
	ldr	x10, [x1, #0x8]
	scvtf	d0, x10
	fmov	d1, x10
	cmp	w9, #0x2
	fcsel	d0, d0, d1, eq
	ldr	x9, [x2, #0x8]
	scvtf	d1, x9
	fmov	d2, x9
	cmp	w8, #0x2
	fcsel	d1, d1, d2, eq
	fdiv	d8, d0, d1
	ldr	w8, [x19]
	mov	w9, #0x1
	lsl	x8, x9, x8
	mov	w9, #0xf7ef
	movk	w9, #0x90, lsl #16
	tst	x8, x9
	b.ne	L1
	mov	x0, x19
	bl	gdnc::release_counted(godot::Variant&)@BRANCH26
L1:
	mov	w8, #0x3
	str	w8, [x19]
	str	d8, [x19, #0x8]
	b	L7
L2:
	ldr	x8, [x2, #0x8]
	cbz	x8, L3
	ldr	x9, [x1, #0x8]
	cmn	x8, #0x1
	b.ne	L4
	neg	x20, x9
	b	L5
L3:
	adrp	x4, hot_untyped_divide::place@PAGE21
	add	x4, x4, #0x0 ; hot_untyped_divide::place@PAGEOFF12
	mov	w0, #0x9
	mov	x3, x19
	ldp	x29, x30, [sp, #0x20]
	ldp	x20, x19, [sp, #0x10]
	ldp	d9, d8, [sp], #0x30
	b	gdnc::evaluate_at_place(godot::Variant::Operator, godot::Variant const&, godot::Variant const&, godot::Variant&, std::__1::atomic<unsigned int>&)@BRANCH26
L4:
	sdiv	x20, x9, x8
L5:
	ldr	w8, [x19]
	mov	w9, #0x1
	lsl	x8, x9, x8
	mov	w9, #0xf7ef
	movk	w9, #0x90, lsl #16
	tst	x8, x9
	b.ne	L6
	mov	x0, x19
	bl	gdnc::release_counted(godot::Variant&)@BRANCH26
L6:
	mov	w8, #0x2
	str	w8, [x19]
	str	x20, [x19, #0x8]
L7:
	mov	w0, #0x1
	ldp	x29, x30, [sp, #0x20]
	ldp	x20, x19, [sp, #0x10]
	ldp	d9, d8, [sp], #0x30
	ret

== hot_untyped_modulo (47 instructions)
	stp	x20, x19, [sp, #-0x20]!
	stp	x29, x30, [sp, #0x10]
	add	x29, sp, #0x10
	mov	x19, x2
	mov	x2, x1
	mov	x1, x0
	ldr	w8, [x0]
	ldr	w9, [x2]
	adrp	x10, hot_untyped_modulo::place@PAGE21
	ldr	w10, [x10] ; hot_untyped_modulo::place@PAGEOFF12
	orr	w11, w9, w8, lsl #8
	cmp	w9, #0x2
	ccmp	w8, #0x2, #0x0, eq
	ccmp	w10, w11, #0x0, eq
	b.ne	L1
	ldr	x8, [x2, #0x8]
	cmn	x8, #0x1
	b.eq	L2
	cbnz	x8, L3
L1:
	adrp	x4, hot_untyped_modulo::place@PAGE21
	add	x4, x4, #0x0 ; hot_untyped_modulo::place@PAGEOFF12
	mov	w0, #0xc
	mov	x3, x19
	ldp	x29, x30, [sp, #0x10]
	ldp	x20, x19, [sp], #0x20
	b	gdnc::evaluate_at_place(godot::Variant::Operator, godot::Variant const&, godot::Variant const&, godot::Variant&, std::__1::atomic<unsigned int>&)@BRANCH26
L2:
	mov	x20, #0x0
	b	L4
L3:
	ldr	x9, [x1, #0x8]
	sdiv	x10, x9, x8
	msub	x20, x10, x8, x9
L4:
	ldr	w8, [x19]
	mov	w9, #0x1
	lsl	x8, x9, x8
	mov	w9, #0xf7ef
	movk	w9, #0x90, lsl #16
	tst	x8, x9
	b.ne	L5
	mov	x0, x19
	bl	gdnc::release_counted(godot::Variant&)@BRANCH26
L5:
	mov	w8, #0x2
	str	w8, [x19]
	str	x20, [x19, #0x8]
	mov	w0, #0x1
	ldp	x29, x30, [sp, #0x10]
	ldp	x20, x19, [sp], #0x20
	ret

== hot_untyped_shift_left (59 instructions)
	stp	x22, x21, [sp, #-0x30]!
	stp	x20, x19, [sp, #0x10]
	stp	x29, x30, [sp, #0x20]
	add	x29, sp, #0x20
	mov	x19, x2
	mov	x20, x1
	mov	x21, x0
	ldr	w8, [x0]
	ldr	w9, [x1]
	adrp	x10, hot_untyped_shift_left::place@PAGE21
	ldr	w10, [x10] ; hot_untyped_shift_left::place@PAGEOFF12
	orr	w11, w9, w8, lsl #8
	cmp	w10, w11
	b.ne	L1
	cmp	w8, #0x2
	ccmp	w9, #0x2, #0x0, eq
	b.eq	L2
	mov	w0, #0xe
	mov	x1, x21
	mov	x2, x20
	mov	x3, x19
	bl	gdnc::evaluate_engine(godot::Variant::Operator, godot::Variant const&, godot::Variant const&, godot::Variant&)@BRANCH26
	tbnz	w0, #0x0, L5
L1:
	adrp	x4, hot_untyped_shift_left::place@PAGE21
	add	x4, x4, #0x0 ; hot_untyped_shift_left::place@PAGEOFF12
	mov	w0, #0xe
	mov	x1, x21
	mov	x2, x20
	mov	x3, x19
	ldp	x29, x30, [sp, #0x20]
	ldp	x20, x19, [sp, #0x10]
	ldp	x22, x21, [sp], #0x30
	b	gdnc::evaluate_at_place(godot::Variant::Operator, godot::Variant const&, godot::Variant const&, godot::Variant&, std::__1::atomic<unsigned int>&)@BRANCH26
L2:
	ldr	x1, [x21, #0x8]
	ldr	x2, [x20, #0x8]
	cmp	x2, #0x3f
	b.hi	L6
	lsl	x20, x1, x2
L3:
	ldr	w8, [x19]
	mov	w9, #0x1
	lsl	x8, x9, x8
	mov	w9, #0xf7ef
	movk	w9, #0x90, lsl #16
	tst	x8, x9
	b.ne	L4
	mov	x0, x19
	bl	gdnc::release_counted(godot::Variant&)@BRANCH26
L4:
	mov	w8, #0x2
	str	w8, [x19]
	str	x20, [x19, #0x8]
L5:
	mov	w0, #0x1
	ldp	x29, x30, [sp, #0x20]
	ldp	x20, x19, [sp, #0x10]
	ldp	x22, x21, [sp], #0x30
	ret
L6:
	mov	w0, #0xe
	bl	gdnc::shift_engine(godot::Variant::Operator, long long, long long)@BRANCH26
	mov	x20, x0
	b	L3

== hot_untyped_negate (94 instructions)
	stp	d9, d8, [sp, #-0x40]!
	stp	x22, x21, [sp, #0x10]
	stp	x20, x19, [sp, #0x20]
	stp	x29, x30, [sp, #0x30]
	add	x29, sp, #0x30
	mov	x19, x2
	mov	x21, x1
	mov	x20, x0
	adrp	x8, hot_untyped_negate::place@PAGE21
	ldr	w9, [x8] ; hot_untyped_negate::place@PAGEOFF12
	ldr	w8, [x0]
	cbz	w9, L2
	cmp	w8, #0x3
	b.eq	L3
	cmp	w8, #0x2
	b.ne	L5
	ldr	x8, [x20, #0x8]
	neg	x20, x8
	ldr	w8, [x19]
	mov	w9, #0x1
	lsl	x8, x9, x8
	mov	w9, #0xf7ef
	movk	w9, #0x90, lsl #16
	tst	x8, x9
	b.ne	L1
	mov	x0, x19
	bl	gdnc::release_counted(godot::Variant&)@BRANCH26
L1:
	mov	w8, #0x2
	str	w8, [x19]
	str	x20, [x19, #0x8]
	b	L7
L2:
	ldr	w9, [x21]
	orr	w8, w8, w9
	cbz	w8, L6
	b	L8
L3:
	ldr	d0, [x20, #0x8]
	fneg	d8, d0
	ldr	w8, [x19]
	mov	w9, #0x1
	lsl	x8, x9, x8
	mov	w9, #0xf7ef
	movk	w9, #0x90, lsl #16
	tst	x8, x9
	b.ne	L4
	mov	x0, x19
	bl	gdnc::release_counted(godot::Variant&)@BRANCH26
L4:
	mov	w8, #0x3
	str	w8, [x19]
	str	d8, [x19, #0x8]
	b	L7
L5:
	ldr	w22, [x21]
	and	w8, w8, #0xfffffffe
	and	w9, w22, #0xfffffffe
	cmp	w8, #0x2
	ccmp	w9, #0x2, #0x0, eq
	b.eq	L9
L6:
	mov	w0, #0xa
	mov	x1, x20
	mov	x2, x21
	mov	x3, x19
	bl	gdnc::evaluate_engine(godot::Variant::Operator, godot::Variant const&, godot::Variant const&, godot::Variant&)@BRANCH26
	tbz	w0, #0x0, L8
L7:
	mov	w0, #0x1
	ldp	x29, x30, [sp, #0x30]
	ldp	x20, x19, [sp, #0x20]
	ldp	x22, x21, [sp, #0x10]
	ldp	d9, d8, [sp], #0x40
	ret
L8:
	adrp	x4, hot_untyped_negate::place@PAGE21
	add	x4, x4, #0x0 ; hot_untyped_negate::place@PAGEOFF12
	mov	w0, #0xa
	mov	x1, x20
	mov	x2, x21
	mov	x3, x19
	ldp	x29, x30, [sp, #0x30]
	ldp	x20, x19, [sp, #0x20]
	ldp	x22, x21, [sp, #0x10]
	ldp	d9, d8, [sp], #0x40
	b	gdnc::evaluate_at_place(godot::Variant::Operator, godot::Variant const&, godot::Variant const&, godot::Variant&, std::__1::atomic<unsigned int>&)@BRANCH26
L9:
	mov	x0, x20
	bl	godot::Variant::operator double() const@BRANCH26
	ldr	w8, [x21]
	cmp	w22, #0x2
	b.ne	L10
	cmp	w8, #0x2
	b.eq	L6
	mov	x0, x21
	bl	godot::Variant::operator long long() const@BRANCH26
	b	L6
L10:
	cmp	w8, #0x3
	b.eq	L6
	mov	x0, x21
	bl	godot::Variant::operator double() const@BRANCH26
	b	L6

== hot_int_add (2 instructions)
	add	x0, x1, x0
	ret

== hot_int_multiply (2 instructions)
	mul	x0, x1, x0
	ret

== hot_int_divide (6 instructions)
	cmn	x1, #0x1
	b.eq	L1
	sdiv	x0, x0, x1
	ret
L1:
	neg	x0, x0
	ret

== hot_int_modulo (7 instructions)
	cmn	x1, #0x1
	b.eq	L1
	sdiv	x8, x0, x1
	msub	x0, x8, x1, x0
	ret
L1:
	mov	x0, #0x0
	ret

== hot_assign_variant (16 instructions)
	mov	w8, #0xf7ef
	movk	w8, #0x90, lsl #16
	ldr	w9, [x0]
	mov	w10, #0x1
	lsl	x9, x10, x9
	tst	x9, x8
	b.eq	L1
	ldr	w9, [x1]
	lsr	x8, x8, x9
	tbz	w8, #0x0, L1
	ldr	q0, [x1]
	ldr	x8, [x1, #0x10]
	str	x8, [x0, #0x10]
	str	q0, [x0]
	ret
L1:
	b	gdnc::assign_counted(godot::Variant&, godot::Variant const&)@BRANCH26

== hot_assign_int (20 instructions)
	stp	x20, x19, [sp, #-0x20]!
	stp	x29, x30, [sp, #0x10]
	add	x29, sp, #0x10
	mov	x19, x1
	mov	x20, x0
	ldr	w8, [x0]
	mov	w9, #0x1
	lsl	x8, x9, x8
	mov	w9, #0xf7ef
	movk	w9, #0x90, lsl #16
	tst	x8, x9
	b.ne	L1
	mov	x0, x20
	bl	gdnc::release_counted(godot::Variant&)@BRANCH26
L1:
	mov	w8, #0x2
	str	w8, [x20]
	str	x19, [x20, #0x8]
	ldp	x29, x30, [sp, #0x10]
	ldp	x20, x19, [sp], #0x20
	ret

== hot_assign_float (22 instructions)
	stp	d9, d8, [sp, #-0x30]!
	stp	x20, x19, [sp, #0x10]
	stp	x29, x30, [sp, #0x20]
	add	x29, sp, #0x20
	mov.16b	v8, v0
	mov	x19, x0
	ldr	w8, [x0]
	mov	w9, #0x1
	lsl	x8, x9, x8
	mov	w9, #0xf7ef
	movk	w9, #0x90, lsl #16
	tst	x8, x9
	b.ne	L1
	mov	x0, x19
	bl	gdnc::release_counted(godot::Variant&)@BRANCH26
L1:
	mov	w8, #0x3
	str	w8, [x19]
	str	d8, [x19, #0x8]
	ldp	x29, x30, [sp, #0x20]
	ldp	x20, x19, [sp, #0x10]
	ldp	d9, d8, [sp], #0x30
	ret

== hot_assign_typed (17 instructions)
	sub	sp, sp, #0x20
	ldr	w8, [x1]
	cmp	w8, #0x4
	b.ne	L1
	ldr	x8, [x0, #0x10]
	ldr	q0, [x0]
	ldr	x9, [x1, #0x10]
	ldr	q1, [x1]
	str	q1, [x0]
	str	x9, [x0, #0x10]
	str	q0, [x1]
	str	x8, [x1, #0x10]
	add	sp, sp, #0x20
	ret
L1:
	mov	w2, #0x4
	add	sp, sp, #0x20
	b	gdnc::assign_constructed(godot::Variant&, godot::Variant const&, godot::Variant::Type)@BRANCH26

== hot_clear (94 instructions)
	stp	x20, x19, [sp, #-0x20]!
	stp	x29, x30, [sp, #0x10]
	add	x29, sp, #0x10
	mov	x19, x0
	ldr	w8, [x0]
	cmp	w8, #0x18
	b.ne	L5
	ldr	x9, [x19, #0x8]
	tbz	x9, #0x3f, L9
	adrp	x9, gdnc::refcount_offset@PAGE21
	ldr	w9, [x9] ; gdnc::refcount_offset@PAGEOFF12
	tbnz	w9, #0x1f, L8
	ldr	x10, [x19, #0x10]
	add	x11, x10, x9
	ldapr	w12, [x11]
	cmp	w12, #0x3
	b.lo	L2
	mov	x11, x12
L1:
	sub	w13, w12, #0x1
	add	x14, x10, x9
	casal	w11, w13, [x14]
	cmp	w11, w12
	b.eq	L9
	mov	x12, x11
	cmp	w11, #0x2
	b.hi	L1
L2:
	adrp	x11, gdnc::instance_lookup@GOT_LOAD_PAGE21
	ldr	x11, [x11] ; gdnc::instance_lookup@GOT_LOAD_PAGEOFF12
	add	x12, x11, #0x20
	ldaprb	w12, [x12]
	cmp	w12, #0x1
	b.ne	L8
	ldpsw	x12, x13, [x11, #0x18]
	ldr	x12, [x10, x12]
	ldr	x13, [x10, x13]
	orr	x12, x12, x13
	cbnz	x12, L8
	ldr	w12, [x11]
	ldr	x12, [x10, w12, sxtw]
	cbz	x12, L3
	ldrsw	x13, [x11, #0x4]
	ldr	x12, [x12, x13]
	ldr	x11, [x11, #0x10]
	cmp	x12, x11
	b.ne	L8
L3:
	add	x11, x10, x9
	ldapr	w12, [x11]
	cmp	w12, #0x2
	b.lo	L8
	mov	x11, x12
L4:
	sub	w13, w12, #0x1
	add	x14, x10, x9
	casal	w11, w13, [x14]
	cmp	w11, w12
	b.eq	L9
	mov	x12, x11
	cmp	w11, #0x2
	b.hs	L4
	b	L8
L5:
	sub	w9, w8, #0x1b
	cmp	w9, #0x1
	b.hi	L7
	adrp	x9, gdnc::container_refcount_native@PAGE21
	ldrb	w9, [x9] ; gdnc::container_refcount_native@PAGEOFF12
	cmp	w9, #0x1
	b.ne	L8
	ldr	x9, [x19, #0x8]
	ldapr	w11, [x9]
	cmp	w11, #0x2
	b.lo	L8
	mov	x10, x11
L6:
	sub	w12, w11, #0x1
	casal	w10, w12, [x9]
	cmp	w10, w11
	b.eq	L9
	mov	x11, x10
	cmp	w10, #0x2
	b.hs	L6
	b	L8
L7:
	mov	w9, #0x1
	lsl	x9, x9, x8
	mov	w10, #0xf7ef
	movk	w10, #0x90, lsl #16
	tst	x9, x10
	b.ne	L9
L8:
	adrp	x9, gdnc::destroy_variant@PAGE21
	add	x9, x9, #0x0 ; gdnc::destroy_variant@PAGEOFF12
	ldr	x8, [x9, x8, lsl #3]
	mov	x0, x19
	blr	x8
L9:
	str	wzr, [x19]
	ldp	x29, x30, [sp, #0x10]
	ldp	x20, x19, [sp], #0x20
	ret

== hot_local_variant_end (5 instructions)
	ldr	w8, [x0]
	cmp	w8, #0x4
	b.lo	L1
	b	gdnc::release_counted(godot::Variant&)@BRANCH26
L1:
	ret

== hot_to_int (6 instructions)
	ldr	w8, [x0]
	cmp	w8, #0x2
	b.ne	L1
	ldr	x0, [x0, #0x8]
	ret
L1:
	b	godot::Variant::operator long long() const@BRANCH26

== hot_to_bool (7 instructions)
	ldr	w8, [x0]
	cmp	w8, #0x1
	b.ne	L1
	ldrb	w8, [x0, #0x8]
	and	w0, w8, #0x1
	ret
L1:
	b	godot::Variant::operator bool() const@BRANCH26

== hot_booleanize (38 instructions)
	ldr	w8, [x0]
	cmp	w8, #0x1
	b.le	L1
	cmp	w8, #0x2
	b.eq	L2
	cmp	w8, #0x3
	b.eq	L3
	cmp	w8, #0x18
	b.ne	L4
	ldr	x8, [x0, #0x8]
	tbnz	x8, #0x3f, L5
	stp	x29, x30, [sp, #-0x10]!
	mov	x29, sp
	adrp	x9, _object_get_instance_from_id@GOT_LOAD_PAGE21
	ldr	x9, [x9] ; _object_get_instance_from_id@GOT_LOAD_PAGEOFF12
	ldr	x9, [x9]
	mov	x0, x8
	blr	x9
	ldp	x29, x30, [sp], #0x10
	b	L6
L1:
	cbz	w8, L8
	cmp	w8, #0x1
	b.ne	L4
	ldrb	w8, [x0, #0x8]
	and	w0, w8, #0x1
	ret
L2:
	ldr	x8, [x0, #0x8]
	cmp	x8, #0x0
	b	L7
L3:
	ldr	d0, [x0, #0x8]
	fcmp	d0, #0.0
	b	L7
L4:
	b	godot::Variant::booleanize() const@BRANCH26
L5:
	ldr	x0, [x0, #0x10]
L6:
	cmp	x0, #0x0
L7:
	cset	w8, ne
L8:
	and	w0, w8, #0x1
	ret

== hot_is_null (23 instructions)
	ldr	w8, [x0]
	cbz	w8, L1
	cmp	w8, #0x18
	b.ne	L2
	ldr	x8, [x0, #0x8]
	tbnz	x8, #0x3f, L3
	stp	x29, x30, [sp, #-0x10]!
	mov	x29, sp
	adrp	x9, _object_get_instance_from_id@GOT_LOAD_PAGE21
	ldr	x9, [x9] ; _object_get_instance_from_id@GOT_LOAD_PAGEOFF12
	ldr	x9, [x9]
	mov	x0, x8
	blr	x9
	ldp	x29, x30, [sp], #0x10
	b	L4
L1:
	mov	w0, #0x1
	ret
L2:
	mov	w0, #0x0
	ret
L3:
	ldr	x0, [x0, #0x10]
L4:
	cmp	x0, #0x0
	cset	w0, eq
	ret

== hot_is_int (7 instructions)
	ldr	w0, [x0]
	cmp	w0, #0x2
	b.ne	L1
	mov	w0, #0x1
	ret
L1:
	mov	w1, #0x2
	b	godot::Variant::can_convert_strict(godot::Variant::Type, godot::Variant::Type)@BRANCH26

== hot_validated_object (10 instructions)
	ldr	w8, [x0]
	cmp	w8, #0x18
	b.ne	L1
	ldr	x0, [x0, #0x8]
	adrp	x8, _object_get_instance_from_id@GOT_LOAD_PAGE21
	ldr	x8, [x8] ; _object_get_instance_from_id@GOT_LOAD_PAGEOFF12
	ldr	x1, [x8]
	br	x1
L1:
	mov	x0, #0x0
	ret

== hot_assign_name_text (25 instructions)
	adrp	x8, gdnc::name_string_offset@PAGE21
	ldr	w8, [x8] ; gdnc::name_string_offset@PAGEOFF12
	tbnz	w8, #0x1f, L3
	adrp	x9, gdnc::string_refcount_offset@PAGE21
	ldr	w9, [x9] ; gdnc::string_refcount_offset@PAGEOFF12
	cbz	w9, L3
	sub	sp, sp, #0x30
	stp	x29, x30, [sp, #0x20]
	add	x29, sp, #0x20
	stp	xzr, xzr, [sp, #0x8]
	str	xzr, [sp, #0x18]
	mov	w9, #0x4
	str	w9, [sp, #0x8]
	ldr	x9, [x1, #0x8]
	cbz	x9, L1
	ldr	x8, [x9, x8]
	b	L2
L1:
	mov	x8, #0x0
L2:
	str	x8, [sp, #0x10]
	add	x1, sp, #0x8
	bl	gdnc::assign_counted(godot::Variant&, godot::Variant const&)@BRANCH26
	ldp	x29, x30, [sp, #0x20]
	add	sp, sp, #0x30
	ret
L3:
	b	gdnc::assign_name_text_engine(godot::Variant&, godot::Variant const&)@BRANCH26

== hot_array_get (72 instructions)
	sub	sp, sp, #0x40
	stp	x22, x21, [sp, #0x10]
	stp	x20, x19, [sp, #0x20]
	stp	x29, x30, [sp, #0x30]
	add	x29, sp, #0x30
	adrp	x8, gdnc::array_data_offset@PAGE21
	ldr	w8, [x8] ; gdnc::array_data_offset@PAGEOFF12
	ldr	w9, [x0]
	tbnz	w8, #0x1f, L1
	cmp	w9, #0x1c
	b.ne	L1
	ldr	x9, [x0, #0x8]
	ldr	x8, [x9, x8]
	cbz	x8, L2
	adrp	x9, gdnc::array_size_offset@PAGE21
	ldrsw	x9, [x9] ; gdnc::array_size_offset@PAGEOFF12
	ldr	x9, [x8, x9]
	b	L3
L1:
	cmp	w9, #0x1b
	b.ne	L7
	mov	x19, x2
	add	x4, sp, #0x8
	mov	x20, x0
	mov	x2, x1
	mov	w1, #0x2
	mov	x21, x2
	mov	x3, #0x0
	bl	gdnc::DictionaryFind gdnc::dictionary_element<false>(godot::Variant const&, godot::Variant::Type, long long, unsigned char const*, unsigned char const*&)@BRANCH26
	cbz	w0, L8
	cmp	w0, #0x1
	b.ne	L6
	ldr	x8, [sp, #0x8]
	add	x1, x8, #0x28
	mov	x0, x19
	b	L5
L2:
	mov	x9, #0x0
L3:
	and	x10, x9, x1, asr #63
	adds	x10, x10, x1
	b.mi	L7
	cmp	x10, x9
	b.ge	L7
	mov	w9, #0xf7ef
	movk	w9, #0x90, lsl #16
	mov	w11, #0x18
	madd	x1, x10, x11, x8
	ldr	w8, [x2]
	mov	w10, #0x1
	lsl	x8, x10, x8
	tst	x8, x9
	b.eq	L4
	ldr	w8, [x1]
	lsr	x8, x9, x8
	tbz	w8, #0x0, L4
	ldr	q0, [x1]
	ldr	x8, [x1, #0x10]
	str	x8, [x2, #0x10]
	str	q0, [x2]
	mov	w0, #0x1
	b	L8
L4:
	mov	x0, x2
L5:
	bl	gdnc::assign_counted(godot::Variant&, godot::Variant const&)@BRANCH26
	mov	w0, #0x1
	b	L8
L6:
	mov	x2, x19
	mov	x1, x21
	mov	x0, x20
L7:
	bl	gdnc::get_indexed_engine(godot::Variant const&, long long, godot::Variant&)@BRANCH26
L8:
	ldp	x29, x30, [sp, #0x30]
	ldp	x20, x19, [sp, #0x20]
	ldp	x22, x21, [sp, #0x10]
	add	sp, sp, #0x40
	ret

== hot_array_get_int (39 instructions)
	adrp	x8, gdnc::array_data_offset@PAGE21
	ldr	w8, [x8] ; gdnc::array_data_offset@PAGEOFF12
	tbnz	w8, #0x1f, L5
	ldr	w9, [x0]
	cmp	w9, #0x1c
	b.ne	L5
	ldr	x9, [x0, #0x8]
	ldr	x8, [x9, x8]
	cbz	x8, L1
	adrp	x9, gdnc::array_size_offset@PAGE21
	ldrsw	x9, [x9] ; gdnc::array_size_offset@PAGEOFF12
	ldr	x10, [x8, x9]
	b	L2
L1:
	mov	x10, #0x0
L2:
	and	x9, x10, x1, asr #63
	adds	x9, x9, x1
	b.mi	L5
	cmp	x9, x10
	b.ge	L5
	cbz	x8, L5
	mov	w10, #0x18
	madd	x0, x9, x10, x8
	ldr	w8, [x0]
	cmp	w8, #0x2
	b.ne	L3
	ldr	x0, [x0, #0x8]
	b	L4
L3:
	stp	x20, x19, [sp, #-0x20]!
	stp	x29, x30, [sp, #0x10]
	add	x29, sp, #0x10
	mov	x19, x2
	bl	godot::Variant::operator long long() const@BRANCH26
	mov	x2, x19
	ldp	x29, x30, [sp, #0x10]
	ldp	x20, x19, [sp], #0x20
L4:
	str	x0, [x2]
	mov	w0, #0x1
	ret
L5:
	b	bool gdnc::array_get_other<long long>(godot::Variant const&, long long, long long&)@BRANCH26

== hot_array_get_vector2 (39 instructions)
	adrp	x8, gdnc::array_data_offset@PAGE21
	ldr	w8, [x8] ; gdnc::array_data_offset@PAGEOFF12
	tbnz	w8, #0x1f, L5
	ldr	w9, [x0]
	cmp	w9, #0x1c
	b.ne	L5
	ldr	x9, [x0, #0x8]
	ldr	x8, [x9, x8]
	cbz	x8, L1
	adrp	x9, gdnc::array_size_offset@PAGE21
	ldrsw	x9, [x9] ; gdnc::array_size_offset@PAGEOFF12
	ldr	x10, [x8, x9]
	b	L2
L1:
	mov	x10, #0x0
L2:
	and	x9, x10, x1, asr #63
	adds	x9, x9, x1
	b.mi	L5
	cmp	x9, x10
	b.ge	L5
	cbz	x8, L5
	mov	w10, #0x18
	madd	x0, x9, x10, x8
	ldr	w8, [x0]
	cmp	w8, #0x5
	b.ne	L3
	ldp	s0, s1, [x0, #0x8]
	b	L4
L3:
	stp	x20, x19, [sp, #-0x20]!
	stp	x29, x30, [sp, #0x10]
	add	x29, sp, #0x10
	mov	x19, x2
	bl	godot::Variant::operator godot::Vector2() const@BRANCH26
	mov	x2, x19
	ldp	x29, x30, [sp, #0x10]
	ldp	x20, x19, [sp], #0x20
L4:
	stp	s0, s1, [x2]
	mov	w0, #0x1
	ret
L5:
	b	bool gdnc::array_get_other<godot::Vector2>(godot::Variant const&, long long, godot::Vector2&)@BRANCH26

== hot_array_set (98 instructions)
	stp	x24, x23, [sp, #-0x40]!
	stp	x22, x21, [sp, #0x10]
	stp	x20, x19, [sp, #0x20]
	stp	x29, x30, [sp, #0x30]
	add	x29, sp, #0x30
	adrp	x8, gdnc::array_read_only_offset@PAGE21
	ldr	w9, [x8] ; gdnc::array_read_only_offset@PAGEOFF12
	tbnz	w9, #0x1f, L1
	ldr	w8, [x0]
	cmp	w8, #0x1c
	b.ne	L1
	mov	x20, x0
	ldr	x8, [x20, #0x8]!
	ldr	x9, [x8, x9]
	cbz	x9, L2
L1:
	ldp	x29, x30, [sp, #0x30]
	ldp	x20, x19, [sp, #0x20]
	ldp	x22, x21, [sp, #0x10]
	ldp	x24, x23, [sp], #0x40
	b	gdnc::set_indexed_engine(godot::Variant&, long long, godot::Variant const&)@BRANCH26
L2:
	adrp	x9, gdnc::array_typed_offset@PAGE21
	ldrsw	x9, [x9] ; gdnc::array_typed_offset@PAGEOFF12
	ldr	w9, [x8, x9]
	cbz	w9, L3
	ldr	w10, [x2]
	cmp	w9, w10
	ccmp	w10, #0x18, #0x4, eq
	b.eq	L1
L3:
	adrp	x21, gdnc::array_data_offset@PAGE21
	ldr	w9, [x21] ; gdnc::array_data_offset@PAGEOFF12
	tbnz	w9, #0x1f, L4
	ldr	x8, [x8, x9]
	cbz	x8, L6
	adrp	x9, gdnc::array_size_offset@PAGE21
	ldrsw	x9, [x9] ; gdnc::array_size_offset@PAGEOFF12
	ldr	x9, [x8, x9]
	b	L7
L4:
	mov	x19, x0
	mov	x22, x1
	mov	x23, x2
	adrp	x8, gdnc::internal_inline_native@PAGE21
	ldrb	w8, [x8] ; gdnc::internal_inline_native@PAGEOFF12
	mov	x0, x20
	tbz	w8, #0x0, L11
L5:
	bl	godot::Array::size() const@BRANCH26
	mov	x9, x0
	mov	x2, x23
	mov	x1, x22
	mov	x0, x19
	b	L7
L6:
	mov	x9, #0x0
L7:
	mov	w8, #0x0
	and	x10, x9, x1, asr #63
	adds	x10, x10, x1
	b.mi	L10
	cmp	x10, x9
	b.ge	L10
	ldr	x8, [x20]
	ldrsw	x9, [x21] ; gdnc::array_data_offset@PAGEOFF12
	ldr	x9, [x8, x9]
	adrp	x8, gdnc::string_refcount_offset@PAGE21
	ldrsw	x8, [x8] ; gdnc::string_refcount_offset@PAGEOFF12
	add	x8, x9, x8
	ldapr	x8, [x8]
	cmp	x8, #0x1
	b.ne	L1
	mov	w8, #0xf7ef
	movk	w8, #0x90, lsl #16
	mov	w11, #0x18
	madd	x0, x10, x11, x9
	ldr	w9, [x0]
	mov	w10, #0x1
	lsl	x9, x10, x9
	tst	x9, x8
	b.eq	L8
	ldr	w9, [x2]
	lsr	x8, x8, x9
	tbz	w8, #0x0, L8
	ldr	q0, [x2]
	ldr	x8, [x2, #0x10]
	str	x8, [x0, #0x10]
	str	q0, [x0]
	b	L9
L8:
	mov	x1, x2
	bl	gdnc::assign_counted(godot::Variant&, godot::Variant const&)@BRANCH26
L9:
	mov	w8, #0x1
L10:
	mov	x0, x8
	ldp	x29, x30, [sp, #0x30]
	ldp	x20, x19, [sp, #0x20]
	ldp	x22, x21, [sp, #0x10]
	ldp	x24, x23, [sp], #0x40
	ret
L11:
	adrp	x8, godot::VariantInternal::get_internal_func@GOT_LOAD_PAGE21
	ldr	x8, [x8] ; godot::VariantInternal::get_internal_func@GOT_LOAD_PAGEOFF12
	ldr	x8, [x8, #0xe0]
	mov	x0, x19
	blr	x8
	b	L5

== hot_array_size (49 instructions)
	adrp	x8, gdnc::array_data_offset@PAGE21
	ldr	w8, [x8] ; gdnc::array_data_offset@PAGEOFF12
	tbnz	w8, #0x1f, L1
	ldr	x9, [x0, #0x8]
	ldr	x8, [x9, x8]
	cbz	x8, L4
	adrp	x9, gdnc::array_size_offset@PAGE21
	ldrsw	x9, [x9] ; gdnc::array_size_offset@PAGEOFF12
	ldr	x0, [x8, x9]
	ret
L1:
	sub	sp, sp, #0x40
	stp	x29, x30, [sp, #0x30]
	add	x29, sp, #0x30
	ldr	w1, [x0]
	cmp	w1, #0x1c
	b.ne	L5
L2:
	adrp	x8, gdnc::internal_inline_native@PAGE21
	ldrb	w8, [x8] ; gdnc::internal_inline_native@PAGEOFF12
	cmp	w8, #0x1
	b.ne	L6
	add	x0, x0, #0x8
L3:
	bl	godot::Array::size() const@BRANCH26
	ldp	x29, x30, [sp, #0x30]
	add	sp, sp, #0x40
	ret
L4:
	mov	x0, #0x0
	ret
L5:
	str	x0, [sp, #0x8]
	mov	w0, #0x1c
	bl	gdnc::report_mistyped_variable(godot::Variant::Type, godot::Variant::Type)@BRANCH26
	add	x0, sp, #0x10
	bl	godot::Array::Array()@BRANCH26
	add	x0, sp, #0x18
	add	x1, sp, #0x10
	bl	godot::Variant::Variant(godot::Array const&)@BRANCH26
	add	x1, sp, #0x18
	ldr	x0, [sp, #0x8]
	bl	godot::Variant::operator=(godot::Variant&&)@BRANCH26
	add	x0, sp, #0x18
	bl	godot::Variant::~Variant()@BRANCH26
	add	x0, sp, #0x10
	bl	godot::Array::~Array()@BRANCH26
	ldr	x0, [sp, #0x8]
	b	L2
L6:
	adrp	x8, godot::VariantInternal::get_internal_func@GOT_LOAD_PAGE21
	ldr	x8, [x8] ; godot::VariantInternal::get_internal_func@GOT_LOAD_PAGEOFF12
	ldr	x8, [x8, #0xe0]
	blr	x8
	b	L3

== hot_iter_get_into (159 instructions)
	sub	sp, sp, #0x80
	stp	x24, x23, [sp, #0x40]
	stp	x22, x21, [sp, #0x50]
	stp	x20, x19, [sp, #0x60]
	stp	x29, x30, [sp, #0x70]
	add	x29, sp, #0x70
	ldr	w8, [x0]
	cmp	w8, #0x1b
	b.eq	L11
	cmp	w8, #0x1c
	b.ne	L7
	ldr	w8, [x1]
	cmp	w8, #0x2
	b.ne	L1
	ldr	x19, [x1, #0x8]
	tbz	w19, #0x1f, L2
	b	L7
L1:
	mov	x20, x0
	mov	x0, x1
	mov	x19, x2
	mov	x22, x3
	mov	x21, x1
	bl	godot::Variant::operator long long() const@BRANCH26
	mov	x1, x21
	mov	x3, x22
	mov	x2, x19
	mov	x19, x0
	mov	x0, x20
	tbnz	w19, #0x1f, L7
L2:
	adrp	x20, gdnc::array_data_offset@PAGE21
	ldr	w8, [x20] ; gdnc::array_data_offset@PAGEOFF12
	tbnz	w8, #0x1f, L3
	ldr	x9, [x0, #0x8]
	ldr	x8, [x9, x8]
	cbz	x8, L7
	adrp	x9, gdnc::array_size_offset@PAGE21
	ldrsw	x9, [x9] ; gdnc::array_size_offset@PAGEOFF12
	ldr	x8, [x8, x9]
	b	L6
L3:
	ldr	w8, [x0]
	cmp	w8, #0x1c
	b.ne	L14
L4:
	adrp	x8, gdnc::internal_inline_native@PAGE21
	ldrb	w8, [x8] ; gdnc::internal_inline_native@PAGEOFF12
	mov	x21, x1
	mov	x22, x3
	mov	x23, x2
	cmp	w8, #0x1
	b.ne	L15
	mov	x24, x0
	add	x0, x0, #0x8
L5:
	bl	godot::Array::size() const@BRANCH26
	mov	x8, x0
	mov	x2, x23
	mov	x3, x22
	mov	x0, x24
	mov	x1, x21
L6:
	and	x19, x19, #0x7fffffff
	cmp	x19, x8
	b.ge	L7
	ldr	w8, [x20] ; gdnc::array_data_offset@PAGEOFF12
	tbnz	w8, #0x1f, L8
	ldr	x9, [x0, #0x8]
	ldr	x8, [x9, x8]
	cbz	x8, L7
	mov	w9, #0x18
	umaddl	x1, w19, w9, x8
	b	L11
L7:
	bl	gdnc::iter_get_other_into(godot::Variant const&, godot::Variant const&, godot::Variant&, bool&)@BRANCH26
	b	L13
L8:
	ldr	w1, [x0]
	cmp	w1, #0x1c
	b.ne	L16
L9:
	adrp	x8, gdnc::internal_inline_native@PAGE21
	ldrb	w8, [x8] ; gdnc::internal_inline_native@PAGEOFF12
	mov	x20, x3
	mov	x21, x2
	cmp	w8, #0x1
	b.ne	L17
	add	x0, x0, #0x8
L10:
	mov	x1, x19
	bl	godot::Array::operator[](long long) const@BRANCH26
	mov	x1, x0
	mov	x2, x21
	mov	x3, x20
L11:
	mov	w8, #0xf7ef
	movk	w8, #0x90, lsl #16
	mov	w9, #0x1
	strb	w9, [x3]
	ldr	w10, [x2]
	lsl	x9, x9, x10
	tst	x9, x8
	b.eq	L12
	ldr	w9, [x1]
	lsr	x8, x8, x9
	tbz	w8, #0x0, L12
	ldr	q0, [x1]
	ldr	x8, [x1, #0x10]
	str	x8, [x2, #0x10]
	str	q0, [x2]
	b	L13
L12:
	mov	x0, x2
	bl	gdnc::assign_counted(godot::Variant&, godot::Variant const&)@BRANCH26
L13:
	ldp	x29, x30, [sp, #0x70]
	ldp	x20, x19, [sp, #0x60]
	ldp	x22, x21, [sp, #0x50]
	ldp	x24, x23, [sp, #0x40]
	add	sp, sp, #0x80
	ret
L14:
	stp	x2, x0, [sp, #0x10]
	mov	w0, #0x1c
	stp	x3, x1, [sp]
	mov	x1, x8
	bl	gdnc::report_mistyped_variable(godot::Variant::Type, godot::Variant::Type)@BRANCH26
	add	x0, sp, #0x20
	bl	godot::Array::Array()@BRANCH26
	add	x0, sp, #0x28
	add	x1, sp, #0x20
	bl	godot::Variant::Variant(godot::Array const&)@BRANCH26
	add	x1, sp, #0x28
	ldr	x0, [sp, #0x18]
	bl	godot::Variant::operator=(godot::Variant&&)@BRANCH26
	add	x0, sp, #0x28
	bl	godot::Variant::~Variant()@BRANCH26
	add	x0, sp, #0x20
	bl	godot::Array::~Array()@BRANCH26
	ldp	x3, x1, [sp]
	ldp	x2, x0, [sp, #0x10]
	b	L4
L15:
	adrp	x8, godot::VariantInternal::get_internal_func@GOT_LOAD_PAGE21
	ldr	x8, [x8] ; godot::VariantInternal::get_internal_func@GOT_LOAD_PAGEOFF12
	ldr	x8, [x8, #0xe0]
	mov	x24, x0
	blr	x8
	b	L5
L16:
	stp	x2, x0, [sp, #0x10]
	mov	w0, #0x1c
	mov	x20, x3
	bl	gdnc::report_mistyped_variable(godot::Variant::Type, godot::Variant::Type)@BRANCH26
	add	x0, sp, #0x20
	bl	godot::Array::Array()@BRANCH26
	add	x0, sp, #0x28
	add	x1, sp, #0x20
	bl	godot::Variant::Variant(godot::Array const&)@BRANCH26
	add	x1, sp, #0x28
	ldr	x0, [sp, #0x18]
	bl	godot::Variant::operator=(godot::Variant&&)@BRANCH26
	add	x0, sp, #0x28
	bl	godot::Variant::~Variant()@BRANCH26
	add	x0, sp, #0x20
	bl	godot::Array::~Array()@BRANCH26
	ldp	x2, x0, [sp, #0x10]
	mov	x3, x20
	b	L9
L17:
	adrp	x8, godot::VariantInternal::get_internal_func@GOT_LOAD_PAGE21
	ldr	x8, [x8] ; godot::VariantInternal::get_internal_func@GOT_LOAD_PAGEOFF12
	ldr	x8, [x8, #0xe0]
	blr	x8
	b	L10

== hot_packed_loop_get (12 instructions)
	ldr	x8, [x0, #0x8]
	cmp	x2, x8
	b.hs	L1
	ldr	x8, [x0]
	ldr	d0, [x8, x2, lsl #3]
	str	d0, [x3]
	mov	w0, #0x1
	ret
L1:
	mov	x0, x1
	mov	x1, x2
	mov	x2, x3
	b	bool gdnc::packed_get<godot::PackedFloat64Array, double>(godot::Variant const&, long long, double&)@BRANCH26

== hot_packed_loop_set (89 instructions)
	sub	sp, sp, #0x50
	stp	d9, d8, [sp, #0x20]
	stp	x20, x19, [sp, #0x30]
	stp	x29, x30, [sp, #0x40]
	add	x29, sp, #0x40
	ldr	x8, [x0, #0x8]
	cmp	x2, x8
	b.hs	L3
	ldr	x8, [x0]
	str	d0, [x8, x2, lsl #3]
L1:
	mov	w0, #0x1
L2:
	ldp	x29, x30, [sp, #0x40]
	ldp	x20, x19, [sp, #0x30]
	ldp	d9, d8, [sp, #0x20]
	add	sp, sp, #0x50
	ret
L3:
	adrp	x10, gdnc::packed_data_offset@PAGE21
	ldr	w9, [x10] ; gdnc::packed_data_offset@PAGEOFF12
	adrp	x8, gdnc::packed_array_offset@PAGE21
	tbnz	w9, #0x1f, L8
	ldr	w11, [x8] ; gdnc::packed_array_offset@PAGEOFF12
	tbnz	w11, #0x1f, L5
	ldr	x10, [x1, #0x8]
	add	x0, x10, x11
	ldr	x9, [x0, w9, sxtw]
	cbz	x9, L6
L4:
	adrp	x10, gdnc::array_size_offset@PAGE21
	ldrsw	x10, [x10] ; gdnc::array_size_offset@PAGEOFF12
	ldr	x10, [x9, x10]
	b	L7
L5:
	adrp	x8, godot::VariantInternal::get_internal_func@GOT_LOAD_PAGE21
	ldr	x8, [x8] ; godot::VariantInternal::get_internal_func@GOT_LOAD_PAGEOFF12
	ldr	x8, [x8, #0x108]
	mov	x0, x1
	str	d0, [sp, #0x10]
	str	x2, [sp, #0x18]
	str	x1, [sp, #0x8]
	mov	x19, x10
	blr	x8
	adrp	x8, gdnc::packed_array_offset@PAGE21
	ldr	x1, [sp, #0x8]
	ldr	x2, [sp, #0x18]
	ldr	d0, [sp, #0x10]
	ldr	w9, [x19] ; gdnc::packed_data_offset@PAGEOFF12
	ldr	x9, [x0, w9, sxtw]
	cbnz	x9, L4
L6:
	mov	x10, #0x0
L7:
	mov	w0, #0x0
	and	x11, x10, x2, asr #63
	adds	x2, x11, x2
	b.mi	L2
	cmp	x2, x10
	b.ge	L2
	adrp	x10, gdnc::string_refcount_offset@PAGE21
	ldrsw	x10, [x10] ; gdnc::string_refcount_offset@PAGEOFF12
	add	x10, x9, x10
	ldapr	x10, [x10]
	cmp	x10, #0x1
	b.ne	L8
	str	d0, [x9, x2, lsl #3]
	b	L1
L8:
	ldr	w8, [x8] ; gdnc::packed_array_offset@PAGEOFF12
	str	d0, [sp, #0x10]
	str	x2, [sp, #0x18]
	tbnz	w8, #0x1f, L10
	ldr	x9, [x1, #0x8]
	add	x0, x9, x8
L9:
	str	x0, [sp, #0x8]
	bl	godot::PackedFloat64Array::size() const@BRANCH26
	mov	x8, x0
	mov	w0, #0x0
	ldr	x9, [sp, #0x18]
	and	x10, x8, x9, asr #63
	adds	x1, x10, x9
	b.mi	L2
	cmp	x1, x8
	ldr	d0, [sp, #0x10]
	b.ge	L2
	ldr	x0, [sp, #0x8]
	mov.16b	v8, v0
	bl	godot::PackedFloat64Array::operator[](long long)@BRANCH26
	str	d8, [x0]
	b	L1
L10:
	adrp	x8, godot::VariantInternal::get_internal_func@GOT_LOAD_PAGE21
	ldr	x8, [x8] ; godot::VariantInternal::get_internal_func@GOT_LOAD_PAGEOFF12
	ldr	x8, [x8, #0x108]
	mov	x0, x1
	blr	x8
	b	L9

== hot_packed_float64_get (68 instructions)
	stp	x22, x21, [sp, #-0x30]!
	stp	x20, x19, [sp, #0x10]
	stp	x29, x30, [sp, #0x20]
	add	x29, sp, #0x20
	adrp	x19, gdnc::packed_data_offset@PAGE21
	ldr	w8, [x19] ; gdnc::packed_data_offset@PAGEOFF12
	adrp	x9, gdnc::packed_array_offset@PAGE21
	ldr	w9, [x9] ; gdnc::packed_array_offset@PAGEOFF12
	tbnz	w8, #0x1f, L2
	tbnz	w9, #0x1f, L4
	ldr	x10, [x0, #0x8]
	add	x0, x10, x9
	ldr	x8, [x0, w8, sxtw]
	cbz	x8, L5
L1:
	adrp	x9, gdnc::array_size_offset@PAGE21
	ldrsw	x9, [x9] ; gdnc::array_size_offset@PAGEOFF12
	ldr	x9, [x8, x9]
	b	L6
L2:
	mov	x21, x1
	mov	x20, x2
	tbnz	w9, #0x1f, L9
	ldr	x8, [x0, #0x8]
	add	x19, x8, x9
L3:
	mov	x0, x19
	bl	godot::PackedFloat64Array::size() const@BRANCH26
	mov	x8, x0
	mov	w0, #0x0
	and	x9, x8, x21, asr #63
	adds	x1, x9, x21
	b.mi	L8
	cmp	x1, x8
	b.ge	L8
	mov	x0, x19
	bl	godot::PackedFloat64Array::operator[](long long) const@BRANCH26
	mov	x2, x20
	b	L7
L4:
	adrp	x8, godot::VariantInternal::get_internal_func@GOT_LOAD_PAGE21
	ldr	x8, [x8] ; godot::VariantInternal::get_internal_func@GOT_LOAD_PAGEOFF12
	ldr	x8, [x8, #0x108]
	mov	x20, x2
	mov	x21, x1
	blr	x8
	mov	x1, x21
	mov	x2, x20
	ldr	w8, [x19] ; gdnc::packed_data_offset@PAGEOFF12
	ldr	x8, [x0, w8, sxtw]
	cbnz	x8, L1
L5:
	mov	x9, #0x0
L6:
	mov	w0, #0x0
	and	x10, x9, x1, asr #63
	adds	x10, x10, x1
	b.mi	L8
	cmp	x10, x9
	b.ge	L8
	add	x0, x8, x10, lsl #3
L7:
	ldr	d0, [x0]
	str	d0, [x2]
	mov	w0, #0x1
L8:
	ldp	x29, x30, [sp, #0x20]
	ldp	x20, x19, [sp, #0x10]
	ldp	x22, x21, [sp], #0x30
	ret
L9:
	adrp	x8, godot::VariantInternal::get_internal_func@GOT_LOAD_PAGE21
	ldr	x8, [x8] ; godot::VariantInternal::get_internal_func@GOT_LOAD_PAGEOFF12
	ldr	x8, [x8, #0x108]
	blr	x8
	mov	x19, x0
	b	L3

== bool gdnc::packed_get<godot::PackedFloat64Array, double>(godot::Variant const&, long long, double&) (68 instructions)
	stp	x22, x21, [sp, #-0x30]!
	stp	x20, x19, [sp, #0x10]
	stp	x29, x30, [sp, #0x20]
	add	x29, sp, #0x20
	adrp	x19, gdnc::packed_data_offset@PAGE21
	ldr	w8, [x19] ; gdnc::packed_data_offset@PAGEOFF12
	adrp	x9, gdnc::packed_array_offset@PAGE21
	ldr	w9, [x9] ; gdnc::packed_array_offset@PAGEOFF12
	tbnz	w8, #0x1f, L2
	tbnz	w9, #0x1f, L4
	ldr	x10, [x0, #0x8]
	add	x0, x10, x9
	ldr	x8, [x0, w8, sxtw]
	cbz	x8, L5
L1:
	adrp	x9, gdnc::array_size_offset@PAGE21
	ldrsw	x9, [x9] ; gdnc::array_size_offset@PAGEOFF12
	ldr	x9, [x8, x9]
	b	L6
L2:
	mov	x21, x1
	mov	x20, x2
	tbnz	w9, #0x1f, L9
	ldr	x8, [x0, #0x8]
	add	x19, x8, x9
L3:
	mov	x0, x19
	bl	godot::PackedFloat64Array::size() const@BRANCH26
	mov	x8, x0
	mov	w0, #0x0
	and	x9, x8, x21, asr #63
	adds	x1, x9, x21
	b.mi	L8
	cmp	x1, x8
	b.ge	L8
	mov	x0, x19
	bl	godot::PackedFloat64Array::operator[](long long) const@BRANCH26
	mov	x2, x20
	b	L7
L4:
	adrp	x8, godot::VariantInternal::get_internal_func@GOT_LOAD_PAGE21
	ldr	x8, [x8] ; godot::VariantInternal::get_internal_func@GOT_LOAD_PAGEOFF12
	ldr	x8, [x8, #0x108]
	mov	x20, x2
	mov	x21, x1
	blr	x8
	mov	x1, x21
	mov	x2, x20
	ldr	w8, [x19] ; gdnc::packed_data_offset@PAGEOFF12
	ldr	x8, [x0, w8, sxtw]
	cbnz	x8, L1
L5:
	mov	x9, #0x0
L6:
	mov	w0, #0x0
	and	x10, x9, x1, asr #63
	adds	x10, x10, x1
	b.mi	L8
	cmp	x10, x9
	b.ge	L8
	add	x0, x8, x10, lsl #3
L7:
	ldr	d0, [x0]
	str	d0, [x2]
	mov	w0, #0x1
L8:
	ldp	x29, x30, [sp, #0x20]
	ldp	x20, x19, [sp, #0x10]
	ldp	x22, x21, [sp], #0x30
	ret
L9:
	adrp	x8, godot::VariantInternal::get_internal_func@GOT_LOAD_PAGE21
	ldr	x8, [x8] ; godot::VariantInternal::get_internal_func@GOT_LOAD_PAGEOFF12
	ldr	x8, [x8, #0x108]
	blr	x8
	mov	x19, x0
	b	L3

== hot_packed_float64_set (79 instructions)
	stp	d9, d8, [sp, #-0x40]!
	stp	x22, x21, [sp, #0x10]
	stp	x20, x19, [sp, #0x20]
	stp	x29, x30, [sp, #0x30]
	add	x29, sp, #0x30
	adrp	x21, gdnc::packed_data_offset@PAGE21
	ldr	w9, [x21] ; gdnc::packed_data_offset@PAGEOFF12
	adrp	x20, gdnc::packed_array_offset@PAGE21
	tbnz	w9, #0x1f, L5
	ldr	w8, [x20] ; gdnc::packed_array_offset@PAGEOFF12
	tbnz	w8, #0x1f, L2
	ldr	x10, [x0, #0x8]
	add	x8, x10, x8
	ldr	x9, [x8, w9, sxtw]
	cbz	x9, L3
L1:
	adrp	x8, gdnc::array_size_offset@PAGE21
	ldrsw	x8, [x8] ; gdnc::array_size_offset@PAGEOFF12
	ldr	x10, [x9, x8]
	b	L4
L2:
	adrp	x8, godot::VariantInternal::get_internal_func@GOT_LOAD_PAGE21
	ldr	x8, [x8] ; godot::VariantInternal::get_internal_func@GOT_LOAD_PAGEOFF12
	ldr	x8, [x8, #0x108]
	mov	x19, x0
	mov.16b	v8, v0
	mov	x22, x1
	blr	x8
	mov	x1, x22
	mov.16b	v0, v8
	mov	x8, x0
	mov	x0, x19
	ldr	w9, [x21] ; gdnc::packed_data_offset@PAGEOFF12
	ldr	x9, [x8, w9, sxtw]
	cbnz	x9, L1
L3:
	mov	x10, #0x0
L4:
	mov	w8, #0x0
	and	x11, x10, x1, asr #63
	adds	x1, x11, x1
	b.mi	L7
	cmp	x1, x10
	b.ge	L7
	adrp	x8, gdnc::string_refcount_offset@PAGE21
	ldrsw	x8, [x8] ; gdnc::string_refcount_offset@PAGEOFF12
	add	x8, x9, x8
	ldapr	x8, [x8]
	cmp	x8, #0x1
	b.ne	L5
	str	d0, [x9, x1, lsl #3]
	b	L7
L5:
	mov	x21, x1
	ldr	w8, [x20] ; gdnc::packed_array_offset@PAGEOFF12
	tbnz	w8, #0x1f, L8
	mov.16b	v8, v0
	ldr	x9, [x0, #0x8]
	add	x19, x9, x8
L6:
	mov	x0, x19
	bl	godot::PackedFloat64Array::size() const@BRANCH26
	mov	w8, #0x0
	and	x9, x0, x21, asr #63
	adds	x1, x9, x21
	b.mi	L7
	cmp	x1, x0
	b.ge	L7
	mov	x0, x19
	bl	godot::PackedFloat64Array::operator[](long long)@BRANCH26
	str	d8, [x0]
	mov	w8, #0x1
L7:
	mov	x0, x8
	ldp	x29, x30, [sp, #0x30]
	ldp	x20, x19, [sp, #0x20]
	ldp	x22, x21, [sp, #0x10]
	ldp	d9, d8, [sp], #0x40
	ret
L8:
	mov.16b	v8, v0
	adrp	x8, godot::VariantInternal::get_internal_func@GOT_LOAD_PAGE21
	ldr	x8, [x8] ; godot::VariantInternal::get_internal_func@GOT_LOAD_PAGEOFF12
	ldr	x8, [x8, #0x108]
	blr	x8
	mov	x19, x0
	b	L6

== hot_native_array_get (13 instructions)
	ldr	x8, [x0, #0x8]
	and	x9, x8, x1, asr #63
	add	x9, x9, x1
	cmn	x9, #0x1
	ccmp	x9, x8, #0x0, gt
	cset	w8, lt
	cmp	w8, #0x1
	b.ne	L1
	ldr	x10, [x0]
	ldrb	w9, [x10, x9]
	strb	w9, [x2]
L1:
	mov	x0, x8
	ret

== hot_native_array_set (12 instructions)
	ldr	x8, [x0, #0x8]
	and	x9, x8, x1, asr #63
	add	x9, x9, x1
	cmn	x9, #0x1
	ccmp	x9, x8, #0x0, gt
	cset	w8, lt
	cmp	w8, #0x1
	b.ne	L1
	ldr	x10, [x0]
	str	x2, [x10, x9, lsl #3]
L1:
	mov	x0, x8
	ret

== hot_native_array_get_vector2i (13 instructions)
	ldr	x8, [x0, #0x8]
	and	x9, x8, x1, asr #63
	add	x9, x9, x1
	cmn	x9, #0x1
	ccmp	x9, x8, #0x0, gt
	cset	w8, lt
	cmp	w8, #0x1
	b.ne	L1
	ldr	x10, [x0]
	ldr	x9, [x10, x9, lsl #3]
	str	x9, [x2]
L1:
	mov	x0, x8
	ret

== hot_native_array_set_vector2i (12 instructions)
	ldr	x8, [x0, #0x8]
	and	x9, x8, x1, asr #63
	add	x9, x9, x1
	cmn	x9, #0x1
	ccmp	x9, x8, #0x0, gt
	cset	w8, lt
	cmp	w8, #0x1
	b.ne	L1
	ldr	x10, [x0]
	str	x2, [x10, x9, lsl #3]
L1:
	mov	x0, x8
	ret

== hot_native_array_fill_range (27 instructions)
	subs	x9, x2, x1
	b.le	L4
	cmn	x2, x3
	cset	w10, vs
	ldp	x8, x11, [x0]
	sub	x12, x11, x1
	cmp	x9, x12
	cset	w9, ls
	cmp	x11, x1
	csel	w9, wzr, w9, lo
	tst	w10, #0x1
	csel	w9, wzr, w9, ne
	b	L3
L1:
	str	xzr, [x8, x10, lsl #3]
L2:
	add	x1, x1, x3
	cmp	x1, x2
	b.ge	L4
L3:
	mov	x10, x1
	tbnz	w9, #0x0, L1
	ldr	x11, [x0, #0x8]
	and	x10, x11, x1, asr #63
	adds	x10, x10, x1
	b.mi	L2
	cmp	x10, x11
	b.lt	L1
	b	L2
L4:
	ret

== hot_dictionary_get (312 instructions)
	sub	sp, sp, #0x70
	stp	x20, x19, [sp, #0x50]
	stp	x29, x30, [sp, #0x60]
	add	x29, sp, #0x60
	ldr	w8, [x1]
	cmp	w8, #0x15
	b.eq	L4
	cmp	w8, #0x4
	b.eq	L2
	cmp	w8, #0x2
	b.ne	L15
	adrp	x9, gdnc::dictionary_layout@GOT_LOAD_PAGE21
	ldr	x9, [x9] ; gdnc::dictionary_layout@GOT_LOAD_PAGEOFF12
	ldrb	w8, [x9]
	cmp	w8, #0x1
	b.ne	L15
	ldr	x19, [x1, #0x8]
	adrp	x8, gdnc::internal_inline_native@PAGE21
	ldrb	w8, [x8] ; gdnc::internal_inline_native@PAGEOFF12
	cmp	w8, #0x1
	b.ne	L30
	add	x0, x0, #0x8
L1:
	ldr	x10, [x0]
	ldrsw	x8, [x9, #0x8]
	ldr	w8, [x10, x8]
	tst	w8, #0xfffffffd
	b.ne	L15
	mvn	x8, x19
	add	x8, x8, x19, lsl #18
	eor	x8, x8, x8, lsr #31
	mov	w11, #0x15
	mul	x8, x8, x11
	eor	x8, x8, x8, lsr #11
	add	x8, x8, x8, lsl #6
	lsr	x11, x8, #22
	eor	w8, w11, w8
	cmp	w8, #0x1
	csinc	w8, w8, wzr, hi
	ldrsw	x9, [x9, #0x4]
	add	x10, x10, x9
	ldr	x9, [x10]
	ldr	w11, [x10, #0x24]
	cmp	x9, #0x0
	ccmp	w11, #0x0, #0x4, ne
	b.eq	L7
	ldr	w11, [x10, #0x20]
	cmp	w11, #0x1c
	b.hi	L15
	ldr	x10, [x10, #0x8]
	adrp	x12, godot::hash_table_size_primes@PAGE21
	add	x12, x12, #0x0 ; godot::hash_table_size_primes@PAGEOFF12
	ldr	w11, [x12, x11, lsl #2]
	udiv	w12, w8, w11
	msub	w12, w12, w11, w8
	add	w13, w12, #0x1
	cmp	w13, w11
	csinc	w13, wzr, w12, eq
	ldr	w14, [x10, w12, uxtw #2]
	cbz	w14, L7
	cmp	w14, w8
	b.ne	L12
	ldr	x14, [x9, x12, lsl #3]
	ldr	w15, [x14, #0x10]
	cmp	w15, #0x2
	b.ne	L12
	ldr	x15, [x14, #0x18]
	cmp	x15, x19
	b.ne	L12
	b	L27
L2:
	mov	x19, x2
	sub	x2, x29, #0x18
	mov	x20, x3
	bl	gdnc::dictionary_string_element(godot::Variant const&, godot::Variant const&, unsigned char const*&)@BRANCH26
	mov	x2, x19
	mov	x3, x20
	cbz	w0, L7
	cmp	w0, #0x1
	b.ne	L15
	ldur	x14, [x29, #-0x18]
L3:
	mov	w8, #0xf7ef
	movk	w8, #0x90, lsl #16
	ldr	w9, [x3]
	mov	w10, #0x1
	lsl	x9, x10, x9
	tst	x9, x8
	b.eq	L8
	ldur	w9, [x14, #0x28]
	lsr	x8, x8, x9
	tbz	w8, #0x0, L8
	ldur	q0, [x14, #0x28]
	ldur	x8, [x14, #0x38]
	str	x8, [x3, #0x10]
	str	q0, [x3]
	mov	w0, #0x1
	b	L16
L4:
	adrp	x19, gdnc::internal_inline_native@PAGE21
	ldrb	w8, [x19] ; gdnc::internal_inline_native@PAGEOFF12
	cmp	w8, #0x1
	b.ne	L28
	add	x8, x1, #0x8
L5:
	adrp	x10, gdnc::dictionary_layout@GOT_LOAD_PAGE21
	ldr	x10, [x10] ; gdnc::dictionary_layout@GOT_LOAD_PAGEOFF12
	ldrb	w9, [x10]
	cmp	w9, #0x1
	b.ne	L15
	ldr	x8, [x8]
	ldrb	w9, [x19] ; gdnc::internal_inline_native@PAGEOFF12
	cmp	w9, #0x1
	b.ne	L29
	add	x0, x0, #0x8
L6:
	ldr	x11, [x0]
	ldrsw	x9, [x10, #0x8]
	ldr	w9, [x11, x9]
	cmp	w9, #0x15
	ccmp	w9, #0x0, #0x4, ne
	b.ne	L15
	cbz	x8, L15
	ldrsw	x9, [x10, #0xc]
	ldr	w9, [x8, x9]
	cmp	w9, #0x1
	csinc	w9, w9, wzr, hi
	ldrsw	x10, [x10, #0x4]
	add	x11, x11, x10
	ldr	x10, [x11]
	ldr	w12, [x11, #0x24]
	cmp	x10, #0x0
	ccmp	w12, #0x0, #0x4, ne
	b.ne	L14
L7:
	mov	x0, x3
	mov	x1, x2
	b	L9
L8:
	add	x1, x14, #0x28
	mov	x0, x3
L9:
	bl	gdnc::assign_counted(godot::Variant&, godot::Variant const&)@BRANCH26
	mov	w0, #0x1
	b	L16
L10:
	cmp	w12, w14
	ccmp	w13, w14, #0x2, hs
	b.hs	L7
L11:
	add	w14, w13, #0x1
	cmp	w14, w11
	csinc	w13, wzr, w13, eq
L12:
	ldr	w14, [x10, w13, uxtw #2]
	cbz	w14, L7
	cmp	w14, w8
	b.ne	L13
	ldr	x14, [x9, x13, lsl #3]
	ldr	w15, [x14, #0x10]
	cmp	w15, #0x2
	b.ne	L11
	ldr	x15, [x14, #0x18]
	cmp	x15, x19
	b.ne	L11
	b	L27
L13:
	udiv	w15, w14, w11
	msub	w14, w15, w11, w14
	cmp	w13, w12
	b.lo	L10
	cmp	w12, w14
	ccmp	w13, w14, #0x0, lo
	b.lo	L11
	b	L7
L14:
	ldr	w12, [x11, #0x20]
	cmp	w12, #0x1c
	b.ls	L17
L15:
	mov	w0, #0x0
L16:
	ldp	x29, x30, [sp, #0x60]
	ldp	x20, x19, [sp, #0x50]
	add	sp, sp, #0x70
	ret
L17:
	ldr	x11, [x11, #0x8]
	adrp	x13, godot::hash_table_size_primes@PAGE21
	add	x13, x13, #0x0 ; godot::hash_table_size_primes@PAGEOFF12
	ldr	w12, [x13, x12, lsl #2]
	udiv	w13, w9, w12
	msub	w13, w13, w12, w9
	add	w14, w13, #0x1
	cmp	w14, w12
	csinc	w15, wzr, w13, eq
	ldr	w14, [x11, w13, uxtw #2]
	cbz	w14, L7
	cmp	w14, w9
	b.ne	L19
	ldr	x14, [x10, x13, lsl #3]
	mov	x0, x14
	ldr	w16, [x0, #0x10]!
	cmp	w16, #0x4
	b.eq	L15
	cmp	w16, #0x15
	b.ne	L19
	ldrb	w16, [x19] ; gdnc::internal_inline_native@PAGEOFF12
	tbz	w16, #0x0, L31
	add	x0, x14, #0x18
L18:
	ldr	x16, [x0]
	cmp	x16, x8
	b.eq	L27
L19:
	ldr	w14, [x11, w15, uxtw #2]
	cbz	w14, L7
	adrp	x16, godot::VariantInternal::get_internal_func@GOT_LOAD_PAGE21
	ldr	x16, [x16] ; godot::VariantInternal::get_internal_func@GOT_LOAD_PAGEOFF12
	b	L22
L20:
	cmp	w13, w14
	ccmp	w15, w14, #0x0, lo
	b.hs	L7
L21:
	add	w14, w15, #0x1
	cmp	w14, w12
	csinc	w15, wzr, w15, eq
	ldr	w14, [x11, w15, uxtw #2]
	cbz	w14, L7
L22:
	cmp	w14, w9
	b.ne	L23
	ldr	x14, [x10, x15, lsl #3]
	mov	x0, x14
	ldr	w17, [x0, #0x10]!
	cmp	w17, #0x15
	b.eq	L24
	cmp	w17, #0x4
	b.ne	L21
	b	L15
L23:
	udiv	w17, w14, w12
	msub	w14, w17, w12, w14
	cmp	w15, w13
	b.hs	L20
	cmp	w13, w14
	ccmp	w15, w14, #0x2, hs
	b.lo	L21
	b	L7
L24:
	ldrb	w17, [x19] ; gdnc::internal_inline_native@PAGEOFF12
	cmp	w17, #0x1
	b.ne	L26
	add	x0, x14, #0x18
L25:
	ldr	x17, [x0]
	cmp	x17, x8
	b.ne	L21
	b	L27
L26:
	ldr	x16, [x16, #0xa8]
	stp	x8, x3, [x29, #-0x28]
	mov	x20, x2
	str	w9, [sp, #0x1c]
	str	x10, [sp, #0x30]
	stp	x13, x11, [sp, #0x8]
	str	w12, [sp, #0x2c]
	str	x14, [sp, #0x20]
	str	x15, [sp]
	blr	x16
	adrp	x16, godot::VariantInternal::get_internal_func@GOT_LOAD_PAGE21
	ldr	x16, [x16] ; godot::VariantInternal::get_internal_func@GOT_LOAD_PAGEOFF12
	ldp	x15, x13, [sp]
	ldr	x14, [sp, #0x20]
	ldr	w12, [sp, #0x2c]
	ldr	x11, [sp, #0x10]
	ldr	x10, [sp, #0x30]
	ldr	w9, [sp, #0x1c]
	ldp	x8, x3, [x29, #-0x28]
	mov	x2, x20
	b	L25
L27:
	stur	x14, [x29, #-0x18]
	b	L3
L28:
	adrp	x8, godot::VariantInternal::get_internal_func@GOT_LOAD_PAGE21
	ldr	x8, [x8] ; godot::VariantInternal::get_internal_func@GOT_LOAD_PAGEOFF12
	ldr	x8, [x8, #0xa8]
	stp	x0, x3, [x29, #-0x28]
	mov	x0, x1
	mov	x20, x2
	blr	x8
	mov	x2, x20
	mov	x8, x0
	ldp	x0, x3, [x29, #-0x28]
	b	L5
L29:
	adrp	x9, godot::VariantInternal::get_internal_func@GOT_LOAD_PAGE21
	ldr	x9, [x9] ; godot::VariantInternal::get_internal_func@GOT_LOAD_PAGEOFF12
	ldr	x9, [x9, #0xd8]
	stp	x8, x3, [x29, #-0x28]
	mov	x20, x2
	blr	x9
	adrp	x10, gdnc::dictionary_layout@GOT_LOAD_PAGE21
	ldr	x10, [x10] ; gdnc::dictionary_layout@GOT_LOAD_PAGEOFF12
	ldp	x8, x3, [x29, #-0x28]
	mov	x2, x20
	b	L6
L30:
	adrp	x8, godot::VariantInternal::get_internal_func@GOT_LOAD_PAGE21
	ldr	x8, [x8] ; godot::VariantInternal::get_internal_func@GOT_LOAD_PAGEOFF12
	ldr	x8, [x8, #0xd8]
	stur	x3, [x29, #-0x20]
	mov	x20, x2
	blr	x8
	adrp	x9, gdnc::dictionary_layout@GOT_LOAD_PAGE21
	ldr	x9, [x9] ; gdnc::dictionary_layout@GOT_LOAD_PAGEOFF12
	mov	x2, x20
	ldur	x3, [x29, #-0x20]
	b	L1
L31:
	adrp	x16, godot::VariantInternal::get_internal_func@GOT_LOAD_PAGE21
	ldr	x16, [x16] ; godot::VariantInternal::get_internal_func@GOT_LOAD_PAGEOFF12
	ldr	x16, [x16, #0xa8]
	stp	x8, x3, [x29, #-0x28]
	mov	x20, x2
	str	w9, [sp, #0x1c]
	str	x10, [sp, #0x30]
	stp	x13, x11, [sp, #0x8]
	str	w12, [sp, #0x2c]
	str	x14, [sp, #0x20]
	str	x15, [sp]
	blr	x16
	ldp	x15, x13, [sp]
	ldr	x14, [sp, #0x20]
	ldr	w12, [sp, #0x2c]
	ldr	x11, [sp, #0x10]
	ldr	x10, [sp, #0x30]
	ldr	w9, [sp, #0x1c]
	ldp	x8, x3, [x29, #-0x28]
	mov	x2, x20
	b	L18

== hot_packed_loop_try_set (8 instructions)
	ldr	x8, [x0, #0x8]
	cmp	x1, x8
	b.hs	L1
	ldr	x9, [x0]
	str	w2, [x9, x1, lsl #2]
L1:
	cmp	x1, x8
	cset	w0, lo
	ret

== hot_ptrcall (29 instructions)
	mov	x3, x2
	adrp	x8, gdnc::wrong_class_kept@PAGE21
	ldrb	w8, [x8] ; gdnc::wrong_class_kept@PAGEOFF12
	cmp	w8, #0x1
	b.eq	L2
	ldr	w8, [x1]
	ldr	x1, [x1, #0x10]
	cmp	w8, #0x18
	csel	x9, x1, xzr, eq
	ldr	x8, [x0, #0x18]
	cmp	x9, #0x0
	ccmp	x8, #0x0, #0x4, ne
	b.eq	L1
	stp	x29, x30, [sp, #-0x10]!
	mov	x29, sp
	adrp	x9, _object_method_bind_ptrcall@GOT_LOAD_PAGE21
	ldr	x9, [x9] ; _object_method_bind_ptrcall@GOT_LOAD_PAGEOFF12
	ldr	x9, [x9]
	mov	x0, x8
	mov	x2, #0x0
	blr	x9
	mov	w0, #0x1
	ldp	x29, x30, [sp], #0x10
	ret
L1:
	mov	x1, x9
	mov	x2, #0x0
	b	gdnc::ptrcall_method_bind(gdnc::MethodBindCache&, void*, void const**, void*)@BRANCH26
L2:
	mov	x2, #0x0
	b	gdnc::ptrcall_checked(gdnc::MethodBindCache&, godot::Variant const&, void const**, void*)@BRANCH26

== hot_compare_literal (136 instructions)
	stp	x24, x23, [sp, #-0x40]!
	stp	x22, x21, [sp, #0x10]
	stp	x20, x19, [sp, #0x20]
	stp	x29, x30, [sp, #0x30]
	add	x29, sp, #0x30
	mov	x22, x3
	mov	x19, x2
	mov	x20, x1
	mov	x21, x0
	ldr	w8, [x3]
	cbz	w8, L9
	ldr	w8, [x21]
	cmp	w8, #0x15
	b.eq	L5
	cmp	w8, #0x4
	b.ne	L8
	adrp	x22, gdnc::internal_inline_native@PAGE21
	ldrb	w8, [x22] ; gdnc::internal_inline_native@PAGEOFF12
	cmp	w8, #0x1
	b.ne	L18
	add	x0, x21, #0x8
L1:
	add	x1, x20, #0x8
L2:
	adrp	x8, gdnc::string_size_native@PAGE21
	ldrb	w8, [x8] ; gdnc::string_size_native@PAGEOFF12
	tbz	w8, #0x0, L10
	ldr	x0, [x0]
	ldr	x1, [x1]
	cmp	x0, x1
	b.eq	L11
	adrp	x9, gdnc::array_size_offset@PAGE21
	cbz	x0, L12
	ldrsw	x8, [x9] ; gdnc::array_size_offset@PAGEOFF12
	ldr	x8, [x0, x8]
	cmp	x8, #0x1
	csinc	x8, x8, xzr, gt
	cbz	x1, L13
L3:
	ldrsw	x9, [x9] ; gdnc::array_size_offset@PAGEOFF12
	ldr	x9, [x1, x9]
	cmp	x9, #0x1
	csinc	x9, x9, xzr, gt
	cmp	x9, x8
	b.ne	L14
L4:
	sub	x8, x8, #0x1
	cbz	x8, L11
	lsl	x2, x8, #2
	bl	_memcmp@BRANCH26
	cmp	w0, #0x0
	cset	w20, eq
	b	L15
L5:
	adrp	x22, gdnc::internal_inline_native@PAGE21
	ldrb	w8, [x22] ; gdnc::internal_inline_native@PAGEOFF12
	cmp	w8, #0x1
	b.ne	L19
	add	x0, x21, #0x8
L6:
	add	x1, x20, #0x8
L7:
	bl	gdnc::same_name_text(godot::StringName const&, godot::String const&)@BRANCH26
	mov	x20, x0
	b	L15
L8:
	mov	w0, #0x0
	mov	x1, x21
	mov	x2, x20
	mov	x3, x19
	bl	gdnc::evaluate_engine(godot::Variant::Operator, godot::Variant const&, godot::Variant const&, godot::Variant&)@BRANCH26
	tbnz	w0, #0x0, L17
L9:
	mov	w0, #0x0
	mov	x1, x21
	mov	x2, x20
	mov	x3, x19
	mov	x4, x22
	ldp	x29, x30, [sp, #0x30]
	ldp	x20, x19, [sp, #0x20]
	ldp	x22, x21, [sp, #0x10]
	ldp	x24, x23, [sp], #0x40
	b	gdnc::evaluate_at_place(godot::Variant::Operator, godot::Variant const&, godot::Variant const&, godot::Variant&, std::__1::atomic<unsigned int>&)@BRANCH26
L10:
	bl	godot::String::operator==(godot::String const&) const@BRANCH26
	mov	x20, x0
	b	L15
L11:
	mov	w20, #0x1
	b	L15
L12:
	mov	w8, #0x1
	cbnz	x1, L3
L13:
	mov	w9, #0x1
	cmp	x9, x8
	b.eq	L4
L14:
	mov	w20, #0x0
L15:
	ldr	w8, [x19]
	mov	w21, #0x1
	lsl	x8, x21, x8
	mov	w9, #0xf7ef
	movk	w9, #0x90, lsl #16
	tst	x8, x9
	b.ne	L16
	mov	x0, x19
	bl	gdnc::release_counted(godot::Variant&)@BRANCH26
L16:
	str	w21, [x19]
	strb	w20, [x19, #0x8]
L17:
	mov	w0, #0x1
	ldp	x29, x30, [sp, #0x30]
	ldp	x20, x19, [sp, #0x20]
	ldp	x22, x21, [sp, #0x10]
	ldp	x24, x23, [sp], #0x40
	ret
L18:
	adrp	x23, godot::VariantInternal::get_internal_func@GOT_LOAD_PAGE21
	ldr	x23, [x23] ; godot::VariantInternal::get_internal_func@GOT_LOAD_PAGEOFF12
	ldr	x8, [x23, #0x20]
	mov	x0, x21
	blr	x8
	mov	x21, x0
	ldrb	w8, [x22] ; gdnc::internal_inline_native@PAGEOFF12
	cmp	w8, #0x1
	b.eq	L20
	ldr	x8, [x23, #0x20]
	mov	x0, x20
	blr	x8
	mov	x1, x0
	mov	x0, x21
	b	L2
L19:
	adrp	x23, godot::VariantInternal::get_internal_func@GOT_LOAD_PAGE21
	ldr	x23, [x23] ; godot::VariantInternal::get_internal_func@GOT_LOAD_PAGEOFF12
	ldr	x8, [x23, #0xa8]
	mov	x0, x21
	blr	x8
	mov	x21, x0
	ldrb	w8, [x22] ; gdnc::internal_inline_native@PAGEOFF12
	cmp	w8, #0x1
	b.eq	L21
	ldr	x8, [x23, #0x20]
	mov	x0, x20
	blr	x8
	mov	x1, x0
	mov	x0, x21
	b	L7
L20:
	mov	x0, x21
	b	L1
L21:
	mov	x0, x21
	b	L6

== hot_compare_name_literal (110 instructions)
	stp	x24, x23, [sp, #-0x40]!
	stp	x22, x21, [sp, #0x10]
	stp	x20, x19, [sp, #0x20]
	stp	x29, x30, [sp, #0x30]
	add	x29, sp, #0x30
	mov	x22, x3
	mov	x19, x2
	mov	x20, x1
	mov	x21, x0
	ldr	w8, [x3]
	cbz	w8, L10
	ldr	w8, [x21]
	cmp	w8, #0x4
	b.eq	L4
	cmp	w8, #0x15
	b.ne	L8
	adrp	x22, gdnc::internal_inline_native@PAGE21
	ldrb	w8, [x22] ; gdnc::internal_inline_native@PAGEOFF12
	cmp	w8, #0x1
	b.ne	L11
	add	x21, x21, #0x8
L1:
	add	x0, x20, #0x8
L2:
	ldr	x20, [x21]
	ldr	x21, [x0]
	ldr	w8, [x19]
	mov	w22, #0x1
	lsl	x8, x22, x8
	mov	w9, #0xf7ef
	movk	w9, #0x90, lsl #16
	tst	x8, x9
	b.ne	L3
	mov	x0, x19
	bl	gdnc::release_counted(godot::Variant&)@BRANCH26
L3:
	cmp	x20, x21
	cset	w8, eq
	str	w22, [x19]
	strb	w8, [x19, #0x8]
	b	L9
L4:
	adrp	x22, gdnc::internal_inline_native@PAGE21
	ldrb	w8, [x22] ; gdnc::internal_inline_native@PAGEOFF12
	cmp	w8, #0x1
	b.ne	L12
	add	x0, x20, #0x8
L5:
	add	x1, x21, #0x8
L6:
	bl	gdnc::same_name_text(godot::StringName const&, godot::String const&)@BRANCH26
	mov	x20, x0
	ldr	w8, [x19]
	mov	w21, #0x1
	lsl	x8, x21, x8
	mov	w9, #0xf7ef
	movk	w9, #0x90, lsl #16
	tst	x8, x9
	b.ne	L7
	mov	x0, x19
	bl	gdnc::release_counted(godot::Variant&)@BRANCH26
L7:
	str	w21, [x19]
	strb	w20, [x19, #0x8]
	b	L9
L8:
	mov	w0, #0x0
	mov	x1, x21
	mov	x2, x20
	mov	x3, x19
	bl	gdnc::evaluate_engine(godot::Variant::Operator, godot::Variant const&, godot::Variant const&, godot::Variant&)@BRANCH26
	tbz	w0, #0x0, L10
L9:
	mov	w0, #0x1
	ldp	x29, x30, [sp, #0x30]
	ldp	x20, x19, [sp, #0x20]
	ldp	x22, x21, [sp, #0x10]
	ldp	x24, x23, [sp], #0x40
	ret
L10:
	mov	w0, #0x0
	mov	x1, x21
	mov	x2, x20
	mov	x3, x19
	mov	x4, x22
	ldp	x29, x30, [sp, #0x30]
	ldp	x20, x19, [sp, #0x20]
	ldp	x22, x21, [sp, #0x10]
	ldp	x24, x23, [sp], #0x40
	b	gdnc::evaluate_at_place(godot::Variant::Operator, godot::Variant const&, godot::Variant const&, godot::Variant&, std::__1::atomic<unsigned int>&)@BRANCH26
L11:
	adrp	x23, godot::VariantInternal::get_internal_func@GOT_LOAD_PAGE21
	ldr	x23, [x23] ; godot::VariantInternal::get_internal_func@GOT_LOAD_PAGEOFF12
	ldr	x8, [x23, #0xa8]
	mov	x0, x21
	blr	x8
	mov	x21, x0
	ldrb	w8, [x22] ; gdnc::internal_inline_native@PAGEOFF12
	cmp	w8, #0x1
	b.eq	L1
	ldr	x8, [x23, #0xa8]
	mov	x0, x20
	blr	x8
	b	L2
L12:
	adrp	x23, godot::VariantInternal::get_internal_func@GOT_LOAD_PAGE21
	ldr	x23, [x23] ; godot::VariantInternal::get_internal_func@GOT_LOAD_PAGEOFF12
	ldr	x8, [x23, #0xa8]
	mov	x0, x20
	blr	x8
	mov	x20, x0
	ldrb	w8, [x22] ; gdnc::internal_inline_native@PAGEOFF12
	cmp	w8, #0x1
	b.eq	L13
	ldr	x8, [x23, #0x20]
	mov	x0, x21
	blr	x8
	mov	x1, x0
	mov	x0, x20
	b	L6
L13:
	mov	x0, x20
	b	L5

== hot_packed_span_write (86 instructions)
	sub	sp, sp, #0x30
	stp	x20, x19, [sp, #0x10]
	stp	x29, x30, [sp, #0x20]
	add	x29, sp, #0x20
	mov	x8, x0
	mov	x0, #0x0
	adrp	x9, gdnc::packed_data_offset@PAGE21
	ldr	w10, [x9] ; gdnc::packed_data_offset@PAGEOFF12
	tbnz	w10, #0x1f, L4
	adrp	x10, gdnc::packed_refcount_offset@PAGE21
	ldr	w11, [x10] ; gdnc::packed_refcount_offset@PAGEOFF12
	tbnz	w11, #0x1f, L9
	ldr	w12, [x8]
	mov	x10, x0
	cmp	w12, #0x21
	b.ne	L5
	ldr	x10, [x8, #0x8]
	add	x10, x10, x11
	ldapr	w10, [x10]
	cmp	w10, #0x1
	b.ne	L2
	adrp	x10, gdnc::packed_array_offset@PAGE21
	ldr	w10, [x10] ; gdnc::packed_array_offset@PAGEOFF12
	tbnz	w10, #0x1f, L10
	ldr	x11, [x8, #0x8]
	add	x0, x11, x10
L1:
	ldrsw	x9, [x9] ; gdnc::packed_data_offset@PAGEOFF12
	ldr	x0, [x0, x9]
	cbz	x0, L3
	adrp	x9, gdnc::array_size_offset@PAGE21
	ldrsw	x9, [x9] ; gdnc::array_size_offset@PAGEOFF12
	ldr	x9, [x0, x9]
	adrp	x10, gdnc::string_refcount_offset@PAGE21
	ldrsw	x10, [x10] ; gdnc::string_refcount_offset@PAGEOFF12
	add	x10, x0, x10
	ldapr	x11, [x10]
	mov	x10, x9
	cmp	x11, #0x1
	b.eq	L5
	mov	x0, #0x0
	mov	x10, #0x0
	tbnz	x1, #0x3f, L5
	cbz	x2, L5
	movi.2d	v0, #0000000000000000
	subs	x9, x9, x1
	ccmp	x2, x9, #0x2, gt
	b.hi	L8
	mov	x0, x8
	mov	x19, x1
	bl	gdnc::PackedLoop<godot::PackedFloat64Array>::copied_elements(godot::Variant&)@BRANCH26
	movi.2d	v0, #0000000000000000
	mov	x1, x19
	cbnz	x0, L7
	b	L8
L2:
	mov	x0, #0x0
L3:
	mov	x10, #0x0
	movi.2d	v0, #0000000000000000
	tbz	x1, #0x3f, L6
	b	L8
L4:
	mov	x10, x0
L5:
	movi.2d	v0, #0000000000000000
	tbnz	x1, #0x3f, L8
L6:
	subs	x8, x10, x1
	b.le	L8
	cmp	x2, x8
	b.hi	L8
L7:
	ldr	d0, [x0, x1, lsl #3]
L8:
	ldp	x29, x30, [sp, #0x20]
	ldp	x20, x19, [sp, #0x10]
	add	sp, sp, #0x30
	ret
L9:
	mov	x10, x0
	movi.2d	v0, #0000000000000000
	tbz	x1, #0x3f, L6
	b	L8
L10:
	adrp	x9, godot::VariantInternal::get_internal_func@GOT_LOAD_PAGE21
	ldr	x9, [x9] ; godot::VariantInternal::get_internal_func@GOT_LOAD_PAGEOFF12
	ldr	x9, [x9, #0x108]
	stp	x1, x8, [sp]
	mov	x0, x8
	mov	x19, x2
	blr	x9
	adrp	x9, gdnc::packed_data_offset@PAGE21
	mov	x2, x19
	ldp	x1, x8, [sp]
	b	L1

== hot_packed_span_read (53 instructions)
	sub	sp, sp, #0x20
	stp	x29, x30, [sp, #0x10]
	add	x29, sp, #0x10
	mov	x8, #0x0
	adrp	x9, gdnc::packed_data_offset@PAGE21
	ldr	w10, [x9] ; gdnc::packed_data_offset@PAGEOFF12
	tbnz	w10, #0x1f, L4
	adrp	x10, gdnc::packed_refcount_offset@PAGE21
	ldr	w11, [x10] ; gdnc::packed_refcount_offset@PAGEOFF12
	tbnz	w11, #0x1f, L4
	ldr	w12, [x0]
	mov	x10, x8
	cmp	w12, #0x21
	b.ne	L5
	ldr	x8, [x0, #0x8]
	add	x8, x8, x11
	ldapr	w8, [x8]
	cmp	w8, #0x1
	b.ne	L2
	adrp	x8, gdnc::packed_array_offset@PAGE21
	ldr	w8, [x8] ; gdnc::packed_array_offset@PAGEOFF12
	tbnz	w8, #0x1f, L7
	ldr	x10, [x0, #0x8]
	add	x0, x10, x8
L1:
	ldrsw	x8, [x9] ; gdnc::packed_data_offset@PAGEOFF12
	ldr	x8, [x0, x8]
	cbz	x8, L3
	adrp	x9, gdnc::array_size_offset@PAGE21
	ldrsw	x9, [x9] ; gdnc::array_size_offset@PAGEOFF12
	ldr	x10, [x8, x9]
	b	L5
L2:
	mov	x8, #0x0
L3:
	mov	x10, #0x0
	b	L5
L4:
	mov	x10, x8
L5:
	subs	x9, x10, x1
	movi.2d	v0, #0000000000000000
	tbnz	x1, #0x3f, L6
	b.le	L6
	cmp	x2, x9
	b.hi	L6
	ldr	d0, [x8, x1, lsl #3]
L6:
	ldp	x29, x30, [sp, #0x10]
	add	sp, sp, #0x20
	ret
L7:
	adrp	x8, godot::VariantInternal::get_internal_func@GOT_LOAD_PAGE21
	ldr	x8, [x8] ; godot::VariantInternal::get_internal_func@GOT_LOAD_PAGEOFF12
	ldr	x8, [x8, #0x108]
	stp	x2, x1, [sp]
	blr	x8
	adrp	x9, gdnc::packed_data_offset@PAGE21
	ldp	x2, x1, [sp]
	b	L1

== hot_internal_array (38 instructions)
	sub	sp, sp, #0x40
	stp	x20, x19, [sp, #0x20]
	stp	x29, x30, [sp, #0x30]
	add	x29, sp, #0x30
	ldr	w1, [x0]
	cmp	w1, #0x1c
	b.ne	L3
L1:
	adrp	x8, gdnc::internal_inline_native@PAGE21
	ldrb	w8, [x8] ; gdnc::internal_inline_native@PAGEOFF12
	cmp	w8, #0x1
	b.ne	L4
	add	x0, x0, #0x8
L2:
	ldp	x29, x30, [sp, #0x30]
	ldp	x20, x19, [sp, #0x20]
	add	sp, sp, #0x40
	ret
L3:
	mov	x19, x0
	mov	w0, #0x1c
	bl	gdnc::report_mistyped_variable(godot::Variant::Type, godot::Variant::Type)@BRANCH26
	mov	x0, sp
	bl	godot::Array::Array()@BRANCH26
	add	x0, sp, #0x8
	mov	x1, sp
	bl	godot::Variant::Variant(godot::Array const&)@BRANCH26
	add	x1, sp, #0x8
	mov	x0, x19
	bl	godot::Variant::operator=(godot::Variant&&)@BRANCH26
	add	x0, sp, #0x8
	bl	godot::Variant::~Variant()@BRANCH26
	mov	x0, sp
	bl	godot::Array::~Array()@BRANCH26
	mov	x0, x19
	b	L1
L4:
	adrp	x8, godot::VariantInternal::get_internal_func@GOT_LOAD_PAGE21
	ldr	x8, [x8] ; godot::VariantInternal::get_internal_func@GOT_LOAD_PAGEOFF12
	ldr	x8, [x8, #0xe0]
	blr	x8
	b	L2

== hot_internal_packed (38 instructions)
	sub	sp, sp, #0x50
	stp	x20, x19, [sp, #0x30]
	stp	x29, x30, [sp, #0x40]
	add	x29, sp, #0x40
	ldr	w1, [x0]
	cmp	w1, #0x1e
	b.ne	L3
L1:
	adrp	x8, gdnc::packed_array_offset@PAGE21
	ldr	w8, [x8] ; gdnc::packed_array_offset@PAGEOFF12
	tbnz	w8, #0x1f, L4
	ldr	x9, [x0, #0x8]
	add	x0, x9, x8
L2:
	ldp	x29, x30, [sp, #0x40]
	ldp	x20, x19, [sp, #0x30]
	add	sp, sp, #0x50
	ret
L3:
	mov	x19, x0
	mov	w0, #0x1e
	bl	gdnc::report_mistyped_variable(godot::Variant::Type, godot::Variant::Type)@BRANCH26
	add	x0, sp, #0x8
	bl	godot::PackedInt32Array::PackedInt32Array()@BRANCH26
	add	x0, sp, #0x18
	add	x1, sp, #0x8
	bl	godot::Variant::Variant(godot::PackedInt32Array const&)@BRANCH26
	add	x1, sp, #0x18
	mov	x0, x19
	bl	godot::Variant::operator=(godot::Variant&&)@BRANCH26
	add	x0, sp, #0x18
	bl	godot::Variant::~Variant()@BRANCH26
	add	x0, sp, #0x8
	bl	godot::PackedInt32Array::~PackedInt32Array()@BRANCH26
	mov	x0, x19
	b	L1
L4:
	adrp	x8, godot::VariantInternal::get_internal_func@GOT_LOAD_PAGE21
	ldr	x8, [x8] ; godot::VariantInternal::get_internal_func@GOT_LOAD_PAGEOFF12
	ldr	x8, [x8, #0xf0]
	blr	x8
	b	L2

== hot_native_property_get (52 instructions)
	stp	x22, x21, [sp, #-0x30]!
	stp	x20, x19, [sp, #0x10]
	stp	x29, x30, [sp, #0x20]
	add	x29, sp, #0x20
	mov	x19, x2
	mov	x20, x1
	mov	x21, x0
	cbz	x1, L1
	add	x8, x21, #0x38
	ldaprb	w8, [x8]
	cmp	w8, #0x1
	b.ne	L1
	adrp	x8, gdnc::instance_lookup@GOT_LOAD_PAGE21
	ldr	x8, [x8] ; gdnc::instance_lookup@GOT_LOAD_PAGEOFF12
	ldapr	w9, [x8]
	tbnz	w9, #0x1f, L1
	ldr	x9, [x20, w9, uxtw]
	cbz	x9, L4
L1:
	mov	x0, x21
	mov	x1, x20
	mov	w2, #0x0
	bl	gdnc::resolve_property_access(gdnc::PropertyCache&, void*, bool)@BRANCH26
	mov	x8, x0
	mov	w0, #0x0
	cbz	w8, L3
L2:
	adrp	x8, _object_method_bind_ptrcall@GOT_LOAD_PAGE21
	ldr	x8, [x8] ; _object_method_bind_ptrcall@GOT_LOAD_PAGEOFF12
	ldr	x8, [x8]
	ldr	x0, [x21, #0x18]
	mov	x1, x20
	mov	x2, #0x0
	mov	x3, x19
	blr	x8
	mov	w0, #0x1
L3:
	ldp	x29, x30, [sp, #0x20]
	ldp	x20, x19, [sp, #0x10]
	ldp	x22, x21, [sp], #0x30
	ret
L4:
	ldr	w8, [x8, #0x18]
	tbnz	w8, #0x1f, L1
	ldr	x8, [x20, x8]
	cbnz	x8, L1
	mov	x0, x21
	ldr	x1, [x0], #0x28
	ldr	x8, [x20]
	ldr	x9, [x0]
	cmp	x8, x9
	b.eq	L2
	mov	x2, x20
	bl	gdnc::test_class(gdnc::ObjectClass&, char const*, void*)@BRANCH26
	tbz	w0, #0x0, L1
	b	L2

== hot_own_property_get (38 instructions)
	cbz	x1, L4
	stp	x22, x21, [sp, #-0x30]!
	stp	x20, x19, [sp, #0x10]
	stp	x29, x30, [sp, #0x20]
	add	x29, sp, #0x20
	mov	x19, x2
	mov	x20, x1
	mov	x21, x0
	add	x8, x0, #0x38
	ldaprb	w8, [x8]
	cmp	w8, #0x1
	b.ne	L1
	adrp	x8, gdnc::instance_lookup@GOT_LOAD_PAGE21
	ldr	x8, [x8] ; gdnc::instance_lookup@GOT_LOAD_PAGEOFF12
	ldr	w8, [x8, #0x18]
	tbnz	w8, #0x1f, L1
	ldr	x8, [x20, x8]
	cbz	x8, L2
L1:
	mov	x0, x21
	mov	x1, x20
	mov	w2, #0x0
	bl	gdnc::resolve_property_access(gdnc::PropertyCache&, void*, bool)@BRANCH26
	cbz	w0, L3
L2:
	adrp	x8, _object_method_bind_ptrcall@GOT_LOAD_PAGE21
	ldr	x8, [x8] ; _object_method_bind_ptrcall@GOT_LOAD_PAGEOFF12
	ldr	x8, [x8]
	ldr	x0, [x21, #0x18]
	mov	x1, x20
	mov	x2, #0x0
	mov	x3, x19
	blr	x8
	mov	w0, #0x1
L3:
	ldp	x29, x30, [sp, #0x20]
	ldp	x20, x19, [sp, #0x10]
	ldp	x22, x21, [sp], #0x30
	ret
L4:
	mov	w0, #0x0
	ret

== gdnc::DictionaryFind gdnc::dictionary_element<false>(godot::Variant const&, godot::Variant::Type, long long, unsigned char const*, unsigned char const*&) (234 instructions)
	sub	sp, sp, #0x80
	stp	x28, x27, [sp, #0x20]
	stp	x26, x25, [sp, #0x30]
	stp	x24, x23, [sp, #0x40]
	stp	x22, x21, [sp, #0x50]
	stp	x20, x19, [sp, #0x60]
	stp	x29, x30, [sp, #0x70]
	add	x29, sp, #0x70
	adrp	x21, gdnc::dictionary_layout@GOT_LOAD_PAGE21
	ldr	x21, [x21] ; gdnc::dictionary_layout@GOT_LOAD_PAGEOFF12
	ldrb	w8, [x21]
	cmp	w8, #0x1
	b.ne	L7
	adrp	x19, gdnc::internal_inline_native@PAGE21
	ldrb	w8, [x19] ; gdnc::internal_inline_native@PAGEOFF12
	cmp	w8, #0x1
	b.ne	L26
	add	x0, x0, #0x8
L1:
	ldr	x22, [x0]
	ldrsw	x8, [x21, #0x8]
	ldr	w8, [x22, x8]
	cmp	w8, #0x0
	ccmp	w8, w1, #0x4, ne
	b.ne	L7
	cmp	w1, #0x2
	b.ne	L2
	mvn	x8, x2
	add	x8, x8, x2, lsl #18
	eor	x8, x8, x8, lsr #31
	mov	w9, #0x15
	mul	x8, x8, x9
	eor	x8, x8, x8, lsr #11
	add	x8, x8, x8, lsl #6
	lsr	x9, x8, #22
	eor	w0, w9, w8
	b	L4
L2:
	cmp	w1, #0x4
	b.ne	L3
	adrp	x8, gdnc::string_size_native@PAGE21
	ldrb	w8, [x8] ; gdnc::string_size_native@PAGEOFF12
	cmp	w8, #0x1
	b.ne	L7
	mov	x0, x3
	mov	x20, x4
	mov	x24, x3
	mov	x23, x2
	mov	x25, x1
	bl	gdnc::string_hash(unsigned char const*)@BRANCH26
	mov	x1, x25
	mov	x2, x23
	mov	x3, x24
	mov	x4, x20
	b	L4
L3:
	cbz	x3, L7
	ldrsw	x8, [x21, #0xc]
	ldr	w0, [x3, x8]
L4:
	cmp	w0, #0x1
	csinc	w20, w0, wzr, hi
	ldrsw	x8, [x21, #0x4]
	add	x8, x22, x8
	ldr	x21, [x8]
	ldr	w9, [x8, #0x24]
	cmp	x21, #0x0
	ccmp	w9, #0x0, #0x4, ne
	b.ne	L6
L5:
	mov	w0, #0x0
	b	L8
L6:
	ldr	w9, [x8, #0x20]
	cmp	w9, #0x1c
	b.ls	L9
L7:
	mov	w0, #0x2
L8:
	ldp	x29, x30, [sp, #0x70]
	ldp	x20, x19, [sp, #0x60]
	ldp	x22, x21, [sp, #0x50]
	ldp	x24, x23, [sp, #0x40]
	ldp	x26, x25, [sp, #0x30]
	ldp	x28, x27, [sp, #0x20]
	add	sp, sp, #0x80
	ret
L9:
	ldr	x22, [x8, #0x8]
	adrp	x8, godot::hash_table_size_primes@PAGE21
	add	x8, x8, #0x0 ; godot::hash_table_size_primes@PAGEOFF12
	ldr	w23, [x8, x9, lsl #2]
	udiv	w8, w20, w23
	msub	w24, w8, w23, w20
	ldr	w8, [x22, w24, uxtw #2]
	cbz	w8, L5
	add	w9, w24, #0x1
	cmp	w9, w23
	csinc	w25, wzr, w24, eq
	cmp	w8, w20
	b.ne	L16
	ldr	x26, [x21, x24, lsl #3]
	mov	x0, x26
	ldr	w9, [x0, #0x10]!
	cmp	w9, w1
	b.ne	L10
	cmp	w1, #0x2
	b.ne	L11
	ldr	x8, [x26, #0x18]
	cmp	x8, x2
	b.ne	L16
	b	L14
L10:
	cmp	w1, #0x4
	ccmp	w9, #0x15, #0x0, eq
	cset	w8, eq
	cmp	w9, #0x4
	ccmp	w1, #0x15, #0x0, eq
	mov	w0, #0x2
	b.eq	L15
	tbz	w8, #0x0, L16
	b	L15
L11:
	cmp	w1, #0x15
	b.ne	L13
	ldrb	w8, [x19] ; gdnc::internal_inline_native@PAGEOFF12
	tbz	w8, #0x0, L27
	add	x0, x26, #0x18
L12:
	ldr	x8, [x0]
	cmp	x8, x3
	b.ne	L16
	b	L14
L13:
	str	w1, [sp, #0x1c]
	mov	x1, x3
	mov	x28, x4
	mov	x27, x3
	str	x2, [sp, #0x8]
	bl	gdnc::string_key_is(godot::Variant const&, unsigned char const*)@BRANCH26
	ldr	w1, [sp, #0x1c]
	ldr	x2, [sp, #0x8]
	mov	x3, x27
	mov	x4, x28
	tbz	w0, #0x0, L16
L14:
	mov	w0, #0x1
L15:
	str	x26, [x4]
	b	L8
L16:
	ldr	w8, [x22, w25, uxtw #2]
	cbz	w8, L5
	str	w1, [sp, #0x1c]
	str	x4, [sp, #0x10]
	b	L19
L17:
	cmp	w24, w8
	ccmp	w25, w8, #0x0, lo
	b.hs	L5
L18:
	mov	w0, #0x0
	add	w8, w25, #0x1
	cmp	w8, w23
	csinc	w25, wzr, w25, eq
	ldr	w8, [x22, w25, uxtw #2]
	cbz	w8, L8
L19:
	cmp	w8, w20
	b.ne	L20
	ldr	x26, [x21, x25, lsl #3]
	mov	x0, x26
	ldr	w9, [x0, #0x10]!
	cmp	w9, w1
	b.ne	L21
	cmp	w1, #0x2
	b.ne	L22
	ldr	x8, [x26, #0x18]
	cmp	x8, x2
	b.ne	L18
	b	L14
L20:
	udiv	w9, w8, w23
	msub	w8, w9, w23, w8
	cmp	w25, w24
	b.hs	L17
	cmp	w24, w8
	ccmp	w25, w8, #0x2, hs
	b.lo	L18
	b	L5
L21:
	cmp	w1, #0x4
	ccmp	w9, #0x15, #0x0, eq
	cset	w8, eq
	cmp	w9, #0x4
	ccmp	w1, #0x15, #0x0, eq
	mov	w0, #0x2
	b.eq	L15
	tbz	w8, #0x0, L18
	b	L15
L22:
	cmp	w1, #0x15
	b.ne	L24
	ldrb	w8, [x19] ; gdnc::internal_inline_native@PAGEOFF12
	cmp	w8, #0x1
	b.ne	L25
	add	x0, x26, #0x18
L23:
	ldr	x8, [x0]
	cmp	x8, x3
	b.ne	L18
	b	L14
L24:
	mov	x1, x3
	mov	x27, x3
	mov	x28, x2
	bl	gdnc::string_key_is(godot::Variant const&, unsigned char const*)@BRANCH26
	ldr	w1, [sp, #0x1c]
	mov	x2, x28
	mov	x3, x27
	ldr	x4, [sp, #0x10]
	tbz	w0, #0x0, L18
	b	L14
L25:
	adrp	x8, godot::VariantInternal::get_internal_func@GOT_LOAD_PAGE21
	ldr	x8, [x8] ; godot::VariantInternal::get_internal_func@GOT_LOAD_PAGEOFF12
	ldr	x8, [x8, #0xa8]
	mov	x27, x3
	str	x2, [sp, #0x8]
	mov	x28, x1
	blr	x8
	mov	x1, x28
	ldp	x2, x4, [sp, #0x8]
	mov	x3, x27
	b	L23
L26:
	adrp	x8, godot::VariantInternal::get_internal_func@GOT_LOAD_PAGE21
	ldr	x8, [x8] ; godot::VariantInternal::get_internal_func@GOT_LOAD_PAGEOFF12
	ldr	x8, [x8, #0xd8]
	mov	x20, x4
	mov	x23, x3
	mov	x22, x2
	mov	x24, x1
	blr	x8
	mov	x1, x24
	mov	x2, x22
	mov	x3, x23
	mov	x4, x20
	b	L1
L27:
	adrp	x8, godot::VariantInternal::get_internal_func@GOT_LOAD_PAGE21
	ldr	x8, [x8] ; godot::VariantInternal::get_internal_func@GOT_LOAD_PAGEOFF12
	ldr	x8, [x8, #0xa8]
	stp	x2, x4, [sp, #0x8]
	mov	x27, x3
	mov	x28, x1
	blr	x8
	mov	x1, x28
	ldp	x2, x4, [sp, #0x8]
	mov	x3, x27
	b	L12

== gdnc::assign_constructed(godot::Variant&, godot::Variant const&, godot::Variant::Type) (50 instructions)
	sub	sp, sp, #0x60
	stp	x20, x19, [sp, #0x40]
	stp	x29, x30, [sp, #0x50]
	add	x29, sp, #0x50
	mov	x20, x2
	mov	x19, x0
	stp	xzr, xzr, [sp]
	str	xzr, [sp, #0x10]
	mov	x2, sp
	mov	x0, x20
	bl	gdnc::construct(godot::Variant::Type, godot::Variant const&, godot::Variant&)@BRANCH26
	ldr	w8, [x19]
	cbz	w0, L1
	mov	w9, #0xf7ef
	movk	w9, #0x90, lsl #16
	mov	w10, #0x1
	lsl	x8, x10, x8
	tst	x8, x9
	b.eq	L2
	ldr	w8, [sp]
	lsr	x8, x9, x8
	tbz	w8, #0x0, L2
	ldr	q0, [sp]
	str	q0, [x19]
	ldr	x8, [sp, #0x10]
	str	x8, [x19, #0x10]
	b	L3
L1:
	cmp	w8, w20
	b.eq	L3
	mov	x0, x19
	mov	x1, x20
	bl	gdnc::construct_empty(godot::Variant&, godot::Variant::Type)@BRANCH26
	b	L3
L2:
	ldr	x8, [x19, #0x10]
	ldr	q0, [x19]
	ldr	q1, [sp]
	str	q1, [x19]
	ldr	x9, [sp, #0x10]
	str	x9, [x19, #0x10]
	str	q0, [sp]
	str	x8, [sp, #0x10]
L3:
	ldr	w8, [sp]
	cmp	w8, #0x4
	b.lo	L4
	mov	x0, sp
	bl	gdnc::release_counted(godot::Variant&)@BRANCH26
L4:
	ldp	x29, x30, [sp, #0x50]
	ldp	x20, x19, [sp, #0x40]
	add	sp, sp, #0x60
	ret

== gdnc::construct_empty(godot::Variant&, godot::Variant::Type) (106 instructions)
	sub	sp, sp, #0x30
	stp	x20, x19, [sp, #0x10]
	stp	x29, x30, [sp, #0x20]
	add	x29, sp, #0x20
	mov	x20, x1
	mov	x19, x0
	ldr	w8, [x0]
	cmp	w8, #0x18
	b.ne	L5
	ldr	x9, [x19, #0x8]
	tbz	x9, #0x3f, L9
	adrp	x9, gdnc::refcount_offset@PAGE21
	ldr	w9, [x9] ; gdnc::refcount_offset@PAGEOFF12
	tbnz	w9, #0x1f, L8
	ldr	x10, [x19, #0x10]
	add	x11, x10, x9
	ldapr	w12, [x11]
	cmp	w12, #0x3
	b.lo	L2
	mov	x11, x12
L1:
	sub	w13, w12, #0x1
	add	x14, x10, x9
	casal	w11, w13, [x14]
	cmp	w11, w12
	b.eq	L9
	mov	x12, x11
	cmp	w11, #0x2
	b.hi	L1
L2:
	adrp	x11, gdnc::instance_lookup@GOT_LOAD_PAGE21
	ldr	x11, [x11] ; gdnc::instance_lookup@GOT_LOAD_PAGEOFF12
	add	x12, x11, #0x20
	ldaprb	w12, [x12]
	cmp	w12, #0x1
	b.ne	L8
	ldpsw	x12, x13, [x11, #0x18]
	ldr	x12, [x10, x12]
	ldr	x13, [x10, x13]
	orr	x12, x12, x13
	cbnz	x12, L8
	ldr	w12, [x11]
	ldr	x12, [x10, w12, sxtw]
	cbz	x12, L3
	ldrsw	x13, [x11, #0x4]
	ldr	x12, [x12, x13]
	ldr	x11, [x11, #0x10]
	cmp	x12, x11
	b.ne	L8
L3:
	add	x11, x10, x9
	ldapr	w12, [x11]
	cmp	w12, #0x2
	b.lo	L8
	mov	x11, x12
L4:
	sub	w13, w12, #0x1
	add	x14, x10, x9
	casal	w11, w13, [x14]
	cmp	w11, w12
	b.eq	L9
	mov	x12, x11
	cmp	w11, #0x2
	b.hs	L4
	b	L8
L5:
	sub	w9, w8, #0x1b
	cmp	w9, #0x1
	b.hi	L7
	adrp	x9, gdnc::container_refcount_native@PAGE21
	ldrb	w9, [x9] ; gdnc::container_refcount_native@PAGEOFF12
	cmp	w9, #0x1
	b.ne	L8
	ldr	x9, [x19, #0x8]
	ldapr	w11, [x9]
	cmp	w11, #0x2
	b.lo	L8
	mov	x10, x11
L6:
	sub	w12, w11, #0x1
	casal	w10, w12, [x9]
	cmp	w10, w11
	b.eq	L9
	mov	x11, x10
	cmp	w10, #0x2
	b.hs	L6
	b	L8
L7:
	mov	w9, #0x1
	lsl	x9, x9, x8
	mov	w10, #0xf7ef
	movk	w10, #0x90, lsl #16
	tst	x9, x10
	b.ne	L9
L8:
	adrp	x9, gdnc::destroy_variant@PAGE21
	add	x9, x9, #0x0 ; gdnc::destroy_variant@PAGEOFF12
	ldr	x8, [x9, x8, lsl #3]
	mov	x0, x19
	blr	x8
L9:
	str	wzr, [x19]
	adrp	x8, _variant_construct@GOT_LOAD_PAGE21
	ldr	x8, [x8] ; _variant_construct@GOT_LOAD_PAGEOFF12
	ldr	x8, [x8]
	add	x4, sp, #0x4
	mov	x0, x20
	mov	x1, x19
	mov	x2, #0x0
	mov	w3, #0x0
	blr	x8
	ldp	x29, x30, [sp, #0x20]
	ldp	x20, x19, [sp, #0x10]
	add	sp, sp, #0x30
	ret

== bool gdnc::array_get_other<long long>(godot::Variant const&, long long, long long&) (87 instructions)
	sub	sp, sp, #0x50
	stp	x22, x21, [sp, #0x20]
	stp	x20, x19, [sp, #0x30]
	stp	x29, x30, [sp, #0x40]
	add	x29, sp, #0x40
	mov	x19, x2
	mov	x20, x1
	mov	x21, x0
	stp	xzr, xzr, [sp]
	str	xzr, [sp, #0x10]
	adrp	x8, gdnc::array_data_offset@PAGE21
	ldr	w8, [x8] ; gdnc::array_data_offset@PAGEOFF12
	ldr	w9, [x0]
	tbnz	w8, #0x1f, L1
	cmp	w9, #0x1c
	b.ne	L1
	ldr	x9, [x21, #0x8]
	ldr	x8, [x9, x8]
	cbz	x8, L2
	adrp	x9, gdnc::array_size_offset@PAGE21
	ldrsw	x9, [x9] ; gdnc::array_size_offset@PAGEOFF12
	ldr	x9, [x8, x9]
	b	L3
L1:
	cmp	w9, #0x1b
	b.ne	L4
	add	x4, sp, #0x18
	mov	x0, x21
	mov	w1, #0x2
	mov	x2, x20
	mov	x3, #0x0
	bl	gdnc::DictionaryFind gdnc::dictionary_element<false>(godot::Variant const&, godot::Variant::Type, long long, unsigned char const*, unsigned char const*&)@BRANCH26
	cbz	w0, L5
	cmp	w0, #0x1
	b.ne	L4
	ldr	x8, [sp, #0x18]
	mov	x0, sp
	add	x1, x8, #0x28
	b	L7
L2:
	mov	x9, #0x0
L3:
	and	x10, x9, x20, asr #63
	adds	x10, x10, x20
	b.mi	L4
	cmp	x10, x9
	b.ge	L4
	mov	w9, #0x18
	madd	x1, x10, x9, x8
	ldr	w8, [x1]
	mov	w9, #0x1
	lsl	x8, x9, x8
	mov	w9, #0xf7ef
	movk	w9, #0x90, lsl #16
	tst	x8, x9
	b.eq	L6
	ldr	q0, [x1]
	ldr	x8, [x1, #0x10]
	str	x8, [sp, #0x10]
	str	q0, [sp]
	b	L8
L4:
	mov	x2, sp
	mov	x0, x21
	mov	x1, x20
	bl	gdnc::get_indexed_engine(godot::Variant const&, long long, godot::Variant&)@BRANCH26
	tbnz	w0, #0x0, L8
L5:
	mov	w19, #0x0
	b	L11
L6:
	mov	x0, sp
L7:
	bl	gdnc::assign_counted(godot::Variant&, godot::Variant const&)@BRANCH26
L8:
	ldr	w8, [sp]
	cmp	w8, #0x2
	b.ne	L9
	ldr	x0, [sp, #0x8]
	b	L10
L9:
	mov	x0, sp
	bl	godot::Variant::operator long long() const@BRANCH26
L10:
	str	x0, [x19]
	mov	w19, #0x1
L11:
	ldr	w8, [sp]
	cmp	w8, #0x4
	b.lo	L12
	mov	x0, sp
	bl	gdnc::release_counted(godot::Variant&)@BRANCH26
L12:
	mov	x0, x19
	ldp	x29, x30, [sp, #0x40]
	ldp	x20, x19, [sp, #0x30]
	ldp	x22, x21, [sp, #0x20]
	add	sp, sp, #0x50
	ret

== bool gdnc::array_get_other<godot::Vector2>(godot::Variant const&, long long, godot::Vector2&) (87 instructions)
	sub	sp, sp, #0x50
	stp	x22, x21, [sp, #0x20]
	stp	x20, x19, [sp, #0x30]
	stp	x29, x30, [sp, #0x40]
	add	x29, sp, #0x40
	mov	x19, x2
	mov	x20, x1
	mov	x21, x0
	stp	xzr, xzr, [sp]
	str	xzr, [sp, #0x10]
	adrp	x8, gdnc::array_data_offset@PAGE21
	ldr	w8, [x8] ; gdnc::array_data_offset@PAGEOFF12
	ldr	w9, [x0]
	tbnz	w8, #0x1f, L1
	cmp	w9, #0x1c
	b.ne	L1
	ldr	x9, [x21, #0x8]
	ldr	x8, [x9, x8]
	cbz	x8, L2
	adrp	x9, gdnc::array_size_offset@PAGE21
	ldrsw	x9, [x9] ; gdnc::array_size_offset@PAGEOFF12
	ldr	x9, [x8, x9]
	b	L3
L1:
	cmp	w9, #0x1b
	b.ne	L4
	add	x4, sp, #0x18
	mov	x0, x21
	mov	w1, #0x2
	mov	x2, x20
	mov	x3, #0x0
	bl	gdnc::DictionaryFind gdnc::dictionary_element<false>(godot::Variant const&, godot::Variant::Type, long long, unsigned char const*, unsigned char const*&)@BRANCH26
	cbz	w0, L5
	cmp	w0, #0x1
	b.ne	L4
	ldr	x8, [sp, #0x18]
	mov	x0, sp
	add	x1, x8, #0x28
	b	L7
L2:
	mov	x9, #0x0
L3:
	and	x10, x9, x20, asr #63
	adds	x10, x10, x20
	b.mi	L4
	cmp	x10, x9
	b.ge	L4
	mov	w9, #0x18
	madd	x1, x10, x9, x8
	ldr	w8, [x1]
	mov	w9, #0x1
	lsl	x8, x9, x8
	mov	w9, #0xf7ef
	movk	w9, #0x90, lsl #16
	tst	x8, x9
	b.eq	L6
	ldr	q0, [x1]
	ldr	x8, [x1, #0x10]
	str	x8, [sp, #0x10]
	str	q0, [sp]
	b	L8
L4:
	mov	x2, sp
	mov	x0, x21
	mov	x1, x20
	bl	gdnc::get_indexed_engine(godot::Variant const&, long long, godot::Variant&)@BRANCH26
	tbnz	w0, #0x0, L8
L5:
	mov	w19, #0x0
	b	L11
L6:
	mov	x0, sp
L7:
	bl	gdnc::assign_counted(godot::Variant&, godot::Variant const&)@BRANCH26
L8:
	ldr	w8, [sp]
	cmp	w8, #0x5
	b.ne	L9
	ldp	s0, s1, [sp, #0x8]
	b	L10
L9:
	mov	x0, sp
	bl	godot::Variant::operator godot::Vector2() const@BRANCH26
L10:
	stp	s0, s1, [x19]
	mov	w19, #0x1
L11:
	ldr	w8, [sp]
	cmp	w8, #0x4
	b.lo	L12
	mov	x0, sp
	bl	gdnc::release_counted(godot::Variant&)@BRANCH26
L12:
	mov	x0, x19
	ldp	x29, x30, [sp, #0x40]
	ldp	x20, x19, [sp, #0x30]
	ldp	x22, x21, [sp, #0x20]
	add	sp, sp, #0x50
	ret

== gdnc::PackedLoop<godot::PackedFloat64Array>::copied_elements(godot::Variant&) (41 instructions)
	stp	x20, x19, [sp, #-0x20]!
	stp	x29, x30, [sp, #0x10]
	add	x29, sp, #0x10
	mov	x19, x0
	adrp	x20, gdnc::packed_array_offset@PAGE21
	ldr	w8, [x20] ; gdnc::packed_array_offset@PAGEOFF12
	tbnz	w8, #0x1f, L5
	ldr	x9, [x19, #0x8]
	add	x0, x9, x8
L1:
	bl	godot::PackedFloat64Array::ptrw()@BRANCH26
	ldr	w8, [x20] ; gdnc::packed_array_offset@PAGEOFF12
	tbnz	w8, #0x1f, L6
	ldr	x9, [x19, #0x8]
	add	x0, x9, x8
L2:
	adrp	x8, gdnc::packed_data_offset@PAGE21
	ldrsw	x8, [x8] ; gdnc::packed_data_offset@PAGEOFF12
	ldr	x8, [x0, x8]
	cbz	x8, L3
	adrp	x9, gdnc::string_refcount_offset@PAGE21
	ldrsw	x9, [x9] ; gdnc::string_refcount_offset@PAGEOFF12
	add	x9, x8, x9
	ldapr	x9, [x9]
	cmp	x9, #0x1
	csel	x0, x8, xzr, eq
	b	L4
L3:
	mov	x0, #0x0
L4:
	ldp	x29, x30, [sp, #0x10]
	ldp	x20, x19, [sp], #0x20
	ret
L5:
	adrp	x8, godot::VariantInternal::get_internal_func@GOT_LOAD_PAGE21
	ldr	x8, [x8] ; godot::VariantInternal::get_internal_func@GOT_LOAD_PAGEOFF12
	ldr	x8, [x8, #0x108]
	mov	x0, x19
	blr	x8
	b	L1
L6:
	adrp	x8, godot::VariantInternal::get_internal_func@GOT_LOAD_PAGE21
	ldr	x8, [x8] ; godot::VariantInternal::get_internal_func@GOT_LOAD_PAGEOFF12
	ldr	x8, [x8, #0x108]
	mov	x0, x19
	blr	x8
	b	L2
