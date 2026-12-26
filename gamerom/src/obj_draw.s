    .equ C_OBJ, 0
    .equ C_ACTIVE, 4
    .equ C_N, 8
    .equ C_CX, 10
    .equ C_CY, 12
    .equ C_MX, 14
    .equ C_MY, 16
    .equ C_TOBJ, 18
    .equ C_PL, 20
    .equ C_WTOP, 22
    .equ C_WBOT, 24
    .equ C_TFLIP, 26
    .equ C_BFLIP, 30
    .equ C_HIGH, 34
    .equ C_TOP, 38
    .equ C_BTM, 42
    .equ C_LOW, 46
    .equ C_PARTY, 50
    .equ C_NHIGH, 54
    .equ C_NTOP, 58
    .equ C_NBTM, 62
    .equ C_NLOW, 66
    .equ C_DRAWN, 70
    .equ C_KX, 74
    .equ C_KY, 76
    .equ C_CX2, 78
    .equ C_CY2, 80
    .equ C_SPEC, 82
    .equ SPEC_TILE, 10
    .equ O_MOVE, 21
    .equ O_EV2, 37
    .equ O_EV1, 38
    .equ O_EV0, 39
    .equ ICE_GFX, 0x99

    .equ O_FLAGS, 0
    .equ O_SPR, 1
    .equ O_X, 2
    .equ O_Y, 6
    .equ O_JUMPY, 10
    .equ O_FRAME, 17
    .equ O_GFX, 20
    .equ O_ATOP, 25
    .equ O_ABTM, 26
    .equ O_ORDER, 40
    .equ O_SPOSE, 46
    .equ O_SPAL, 47
    .equ O_SGFX, 48
    .equ O_MDPAL, 49

    .equ SIZE22, 5
    .equ SIZE44, 15
    .equ SIZE21, 4

    .macro  PUTSPR an, dy, attr, size
    move.w  %d3,(\an)+
    move.w  %d4,%d0
    add.w   #\dy,%d0
    move.w  %d0,(\an)+
    move.w  \attr,(\an)+
    move.b  #\size,(\an)
    addq.l  #2,\an
    .endm

    .text
    .macro  SPEC_CACHED o, to
    move.b  O_SPOSE(\o),%d0
    and.b   #0xf8,%d0
    cmp.b   #0xa0,%d0
    bne.w   \to
    move.b  O_GFX(\o),%d0
    cmp.b   O_SGFX(\o),%d0
    bne.w   \to
    move.b  O_ATOP(\o),%d0
    lsr.b   #1,%d0
    and.b   #7,%d0
    cmp.b   O_SPAL(\o),%d0
    bne.w   \to
    .endm

    .globl obj_spec_pending
    .align 2
obj_spec_pending:
    move.l  4(%sp),%a0
    movem.l %d2/%a2-%a3,-(%sp)
    move.l  C_OBJ(%a0),%a3
    move.l  C_ACTIVE(%a0),%a1
    move.w  C_N(%a0),%d2
    bra.s   3f
1:  moveq   #0,%d0
    move.b  (%a1)+,%d0
    cmp.b   #0x30,%d0
    bcc.s   3f
    mulu.w  #50,%d0
    lea     0(%a3,%d0.l),%a2
    tst.b   O_FLAGS(%a2)
    bpl.s   3f
    move.b  O_SPR(%a2),%d0
    and.b   #0xe0,%d0
    cmp.b   #0x80,%d0
    bne.s   3f
    SPEC_CACHED %a2, 4f
3:  dbra    %d2,1b
    moveq   #0,%d0
    bra.s   5f
4:  moveq   #1,%d0
5:  movem.l (%sp)+,%d2/%a2-%a3
    rts

    .globl obj_draw_loop
    .align 2
obj_draw_loop:
    movem.l %d2-%d7/%a2-%a5,-(%sp)
    move.l  40+4(%sp),%a5
    move.l  C_ACTIVE(%a5),%a4
    move.l  C_OBJ(%a5),%a3
    move.w  C_N(%a5),%d7
    bra.w   .Lnext

.Lloop:
    moveq   #0,%d6
    move.b  (%a4)+,%d6
    cmp.b   #0x30,%d6
    bcc.w   .Lnext
    move.w  %d6,%d0
    mulu.w  #50,%d0
    lea     0(%a3,%d0.l),%a2
    tst.b   O_FLAGS(%a2)
    bpl.w   .Lnext

    move.b  O_SPR(%a2),%d1
    move.b  %d1,%d0
    and.b   #0xe0,%d0
    cmp.b   #0x80,%d0
    beq.w   .Lspecial
    move.b  O_FRAME(%a2),%d0
    and.b   #0x3f,%d0
    cmp.b   O_SPOSE(%a2),%d0
    bne.w   .Lslowp
    move.b  O_ATOP(%a2),%d0
    lsr.b   #1,%d0
    and.b   #7,%d0
    cmp.b   O_SPAL(%a2),%d0
    bne.w   .Lslowp
    move.b  O_GFX(%a2),%d0
    cmp.b   O_SGFX(%a2),%d0
    bne.w   .Lslowp
    btst    #5,O_ORDER(%a2)
    bne.w   .Lfast
    and.b   #0x60,%d1
    beq.w   .Lfast
    bra.w   .Lslowp

.Lspecial:
    btst    #5,O_ORDER(%a2)
    bne.w   .Lslow
    tst.b   O_MOVE(%a2)
    bmi.w   .Lslow
    btst    #1,O_EV2(%a2)
    bne.w   .Lslow
    cmp.b   #ICE_GFX,O_GFX(%a2)
    beq.w   .Lslow
    SPEC_CACHED %a2, .Lslow
    move.l  O_X(%a2),%d3
    asr.l   #8,%d3
    move.l  O_Y(%a2),%d4
    asr.l   #8,%d4
    moveq   #0,%d0
    move.b  O_EV1(%a2),%d0
    and.b   #0xe0,%d0
    lsr.b   #4,%d0
    btst    #0,O_EV2(%a2)
    bne.s   1f
    add.w   %d0,%d3
    bra.s   2f
1:  add.w   %d0,%d4
2:  sub.w   C_CX(%a5),%d3
    add.w   C_KX(%a5),%d3
    and.w   C_MX(%a5),%d3
    sub.w   C_KX(%a5),%d3
    sub.w   C_CY(%a5),%d4
    add.w   C_KY(%a5),%d4
    and.w   C_MY(%a5),%d4
    sub.w   C_KY(%a5),%d4
    moveq   #0,%d0
    move.b  O_JUMPY(%a2),%d0
    sub.w   %d0,%d4
    subq.w  #7,%d4
    moveq   #SIZE22,%d2
    moveq   #-16,%d1
    btst    #5,O_MOVE(%a2)
    beq.s   1f
    moveq   #SIZE44,%d2
    moveq   #-32,%d1
1:  cmp.w   %d1,%d3
    ble.w   .Lnext
    cmp.w   #256,%d3
    bge.w   .Lnext
    cmp.w   %d1,%d4
    ble.w   .Lnext
    cmp.w   #224,%d4
    bge.w   .Lnext
    moveq   #0,%d5
    move.b  O_MDPAL(%a2),%d5
    ror.w   #3,%d5
    moveq   #7,%d0
    and.b   O_SPOSE(%a2),%d0
    add.w   %d0,%d0
    move.w  %d0,%d1
    lsl.w   #3,%d0
    sub.w   %d1,%d0
    move.l  C_SPEC(%a5),%a0
    or.w    SPEC_TILE(%a0,%d0.w),%d5
    tst.b   O_EV0(%a2)
    bpl.s   1f
    bset    #11,%d5
1:  move.b  O_ATOP(%a2),%d0
    and.b   #0x30,%d0
    cmp.b   #0x30,%d0
    bne.s   2f
    cmp.w   C_WBOT(%a5),%d4
    bge.s   1f
    move.w  %d4,%d0
    add.w   #32,%d0
    cmp.w   C_WTOP(%a5),%d0
    bgt.s   2f
1:  bset    #15,%d5
2:  moveq   #32,%d1
    move.b  O_ORDER(%a2),%d0
    and.b   #0xc0,%d0
    beq.s   1f
    cmp.b   #0x40,%d0
    bne.s   2f
    move.l  C_NHIGH(%a5),%a1
    move.l  C_HIGH(%a5),%a0
    bra.s   3f
1:  moveq   #48,%d1
    move.l  C_NTOP(%a5),%a1
    move.l  C_TOP(%a5),%a0
    bra.s   3f
2:  move.l  C_NLOW(%a5),%a1
    move.l  C_LOW(%a5),%a0
3:  moveq   #0,%d0
    move.b  (%a1),%d0
    cmp.b   %d1,%d0
    bcc.w   .Lnext
    addq.b  #1,(%a1)
    lsl.w   #3,%d0
    add.w   %d0,%a0
    move.w  %d3,(%a0)+
    move.w  %d4,(%a0)+
    move.w  %d5,(%a0)+
    move.b  %d2,(%a0)
    bra.w   .Lnext

.Lslowp:
    moveq   #C_CX,%d1
    tst.b   O_MOVE(%a2)
    bpl.s   1f
    moveq   #C_CX2,%d1
1:  move.l  O_X(%a2),%d3
    asr.l   #8,%d3
    sub.w   0(%a5,%d1.w),%d3
    add.w   C_KX(%a5),%d3
    and.w   C_MX(%a5),%d3
    sub.w   C_KX(%a5),%d3
    add.w   #48,%d3
    cmp.w   #48+272,%d3
    bcc.w   .Lnext
    move.l  O_Y(%a2),%d4
    asr.l   #8,%d4
    sub.w   2(%a5,%d1.w),%d4
    add.w   C_KY(%a5),%d4
    and.w   C_MY(%a5),%d4
    sub.w   C_KY(%a5),%d4
    moveq   #0,%d0
    move.b  O_JUMPY(%a2),%d0
    sub.w   %d0,%d4
    add.w   #48,%d4
    cmp.w   #48+272,%d4
    bcc.w   .Lnext
.Lslow:
    move.l  %d6,-(%sp)
    move.l  %a2,-(%sp)
    jsr     obj_draw_slow
    addq.l  #8,%sp
    tst.w   %d0
    beq.w   .Lnext

.Lfast:
    moveq   #C_CX,%d1
    tst.b   O_MOVE(%a2)
    bpl.s   1f
    moveq   #C_CX2,%d1
1:
    move.l  O_X(%a2),%d3
    asr.l   #8,%d3
    sub.w   0(%a5,%d1.w),%d3
    add.w   C_KX(%a5),%d3
    and.w   C_MX(%a5),%d3
    sub.w   C_KX(%a5),%d3
    move.l  O_Y(%a2),%d4
    asr.l   #8,%d4
    sub.w   2(%a5,%d1.w),%d4
    add.w   C_KY(%a5),%d4
    and.w   C_MY(%a5),%d4
    sub.w   C_KY(%a5),%d4
    moveq   #0,%d0
    move.b  O_JUMPY(%a2),%d0
    sub.w   %d0,%d4
    sub.w   #15,%d4
    cmp.w   #-16,%d3
    ble.w   .Lnext
    cmp.w   #256,%d3
    bge.w   .Lnext
    cmp.w   #-24,%d4
    ble.w   .Lnext
    cmp.w   #224,%d4
    bge.w   .Lnext

    moveq   #0,%d5
    move.b  O_MDPAL(%a2),%d5
    ror.w   #3,%d5
    move.w  %d6,%d0
    add.w   %d0,%d0
    move.w  %d0,%d1
    add.w   %d0,%d0
    add.w   %d1,%d0
    add.w   C_TOBJ(%a5),%d0
    or.w    %d0,%d5
    move.w  %d5,%d2
    addq.w  #4,%d2
    move.b  O_ATOP(%a2),%d0
    and.b   #0x30,%d0
    cmp.b   #0x30,%d0
    bne.w   1f
    bset    #15,%d5
1:  move.b  O_ABTM(%a2),%d0
    and.b   #0x30,%d0
    cmp.b   #0x30,%d0
    bne.w   1f
    bset    #15,%d2
1:
    moveq   #0,%d1
    move.b  O_FRAME(%a2),%d1
    and.w   #0x7f,%d1
    move.l  C_TFLIP(%a5),%a0
    move.b  0(%a0,%d1.w),%d0
    move.b  O_ATOP(%a2),%d6
    and.b   #0x40,%d6
    eor.b   %d6,%d0
    beq.w   1f
    bset    #11,%d5
1:  move.l  C_BFLIP(%a5),%a0
    move.b  0(%a0,%d1.w),%d0
    move.b  O_ABTM(%a2),%d6
    and.b   #0x40,%d6
    eor.b   %d6,%d0
    beq.w   1f
    bset    #11,%d2
1:
    cmp.w   C_WBOT(%a5),%d4
    bge.w   1f
    move.w  %d4,%d0
    add.w   #24,%d0
    cmp.w   C_WTOP(%a5),%d0
    ble.w   1f
    bclr    #15,%d5
    bclr    #15,%d2
1:
    move.b  O_ORDER(%a2),%d0
    and.b   #0xc0,%d0
    beq.w   .Lnormal
    cmp.b   #0x40,%d0
    bne.w   .Llow
    move.l  C_NHIGH(%a5),%a1
    move.l  C_HIGH(%a5),%a0
    bra.w   .Lpair
.Llow:
    move.l  C_NLOW(%a5),%a1
    move.l  C_LOW(%a5),%a0
.Lpair:
    moveq   #0,%d0
    move.b  (%a1),%d0
    cmp.b   #30,%d0
    bhi.w   .Lnext
    addq.b  #2,(%a1)
    lsl.w   #3,%d0
    add.w   %d0,%a0
    PUTSPR  %a0, 0, %d5, SIZE22
    PUTSPR  %a0, 16, %d2, SIZE21
    bra.w   .Lnext
.Lnormal:
    move.b  -1(%a4),%d0
    cmp.b   C_PL+1(%a5),%d0
    bne.w   .Ltb
    move.l  C_PARTY(%a5),%a0
    PUTSPR  %a0, 0, %d5, SIZE22
    PUTSPR  %a0, 16, %d2, SIZE21
    move.l  C_DRAWN(%a5),%a0
    move.b  #1,(%a0)
    bra.w   .Lnext
.Ltb:
    move.l  C_NTOP(%a5),%a1
    moveq   #0,%d0
    move.b  (%a1),%d0
    cmp.b   #48,%d0
    bcc.w   .Lnext
    move.l  C_NBTM(%a5),%a0
    moveq   #0,%d1
    move.b  (%a0),%d1
    cmp.b   #48,%d1
    bcc.w   .Lnext
    addq.b  #1,(%a1)
    addq.b  #1,(%a0)
    lsl.w   #3,%d0
    move.l  C_TOP(%a5),%a0
    add.w   %d0,%a0
    PUTSPR  %a0, 0, %d5, SIZE22
    lsl.w   #3,%d1
    move.l  C_BTM(%a5),%a0
    add.w   %d1,%a0
    PUTSPR  %a0, 16, %d2, SIZE21

.Lnext:
    dbra    %d7,.Lloop_chk
    bra.w   .Ldone
.Lloop_chk:
    bra.w   .Lloop
.Ldone:
    movem.l (%sp)+,%d2-%d7/%a2-%a5
    rts
