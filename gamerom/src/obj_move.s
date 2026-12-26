    .equ C_OBJ, 0
    .equ C_ACTIVE, 4
    .equ C_N, 8
    .equ C_GFRAME, 10
    .equ C_PLAYER, 12
    .equ C_B8, 16
    .equ C_B9, 17
    .equ C_MFRAME, 18
    .equ C_VFRAME, 22
    .equ C_SFRAME, 26
    .equ C_JTBL, 30

    .equ O_SPR, 1
    .equ O_X, 2
    .equ O_Y, 6
    .equ O_JUMPY, 10
    .equ O_VX, 12
    .equ O_VY, 14
    .equ O_NEXT, 18
    .equ O_FACING, 24
    .equ O_JUMP, 33
    .equ O_ORDER, 40

    .text
    .globl obj_move_loop
    .align 2
obj_move_loop:
    movem.l %d2-%d7/%a2-%a5,-(%sp)
    move.l  40+4(%sp),%a5
    move.l  C_ACTIVE(%a5),%a4
    move.l  C_OBJ(%a5),%a3
    move.w  C_N(%a5),%d7
    bra.w   .Lnext

.Lloop:
    moveq   #0,%d0
    move.b  (%a4)+,%d0
    mulu.w  #50,%d0
    lea     0(%a3,%d0.l),%a2
    move.w  O_VX(%a2),%d0
    ext.l   %d0
    add.l   %d0,O_X(%a2)
    move.w  O_VY(%a2),%d0
    ext.l   %d0
    add.l   %d0,O_Y(%a2)
    moveq   #0,%d0
    move.b  O_JUMP(%a2),%d0
    move.b  %d0,%d1
    and.b   #0x3f,%d1
    beq.w   1f
    subq.b  #1,O_JUMP(%a2)
    and.w   #0x7f,%d0
    move.l  C_JTBL(%a5),%a0
    move.b  0(%a0,%d0.w),O_JUMPY(%a2)
    bra.w   .Lframe
1:  clr.b   O_JUMPY(%a2)

.Lframe:
    move.b  O_ORDER(%a2),%d0
    btst    #5,%d0
    beq.w   .Lnormal
    move.b  O_SPR(%a2),%d1
    lsr.b   #5,%d1
    and.w   #3,%d1
    addq.w  #2,%d1
    move.w  C_GFRAME(%a5),%d2
    lsr.w   %d1,%d2
    move.b  %d0,%d3
    lsr.b   #3,%d3
    and.b   #3,%d3
    moveq   #0,%d4
    tst.b   %d3
    beq.w   3f
    cmp.b   #1,%d3
    bne.w   2f
    btst    #0,%d2
    beq.w   3f
    moveq   #0x40,%d4
    bra.w   3f
2:  move.w  %d2,%d4
    and.w   #1,%d4
    cmp.b   #2,%d3
    beq.w   3f
    move.w  %d2,%d4
    and.w   #3,%d4
3:  and.w   #7,%d0
    move.l  C_SFRAME(%a5),%a0
    move.b  0(%a0,%d0.w),%d1
    add.b   %d4,%d1
    move.b  %d1,O_NEXT(%a2)
    bra.w   .Ltile

.Lnormal:
    moveq   #0,%d5
    move.b  O_FACING(%a2),%d5
    cmp.l   C_PLAYER(%a5),%a2
    bne.w   1f
    move.b  C_B9(%a5),%d0
    cmp.b   #0xff,%d0
    beq.w   1f
    btst    #6,%d0
    beq.w   1f
    moveq   #0,%d5
1:  lsl.b   #2,%d5
    and.w   #0xff,%d5
    move.b  O_SPR(%a2),%d1
    move.b  %d1,%d0
    and.b   #0x60,%d0
    beq.w   .Lwalk
    cmp.b   #0x60,%d0
    bne.w   1f
    move.l  C_MFRAME(%a5),%a0
    move.b  0(%a0,%d5.w),O_NEXT(%a2)
    bra.w   .Ltile
1:  moveq   #0,%d2
    tst.w   O_VX(%a2)
    beq.w   2f
    move.b  O_X+2(%a2),%d2
    lsr.b   #3,%d2
    bra.w   3f
2:  tst.w   O_VY(%a2)
    beq.w   3f
    move.b  O_Y+2(%a2),%d2
    lsr.b   #3,%d2
3:  and.w   #3,%d2
    add.w   %d5,%d2
    move.l  C_VFRAME(%a5),%a0
    move.b  0(%a0,%d2.w),O_NEXT(%a2)
    bra.w   .Ltile

.Lwalk:
    btst    #0,%d1
    beq.w   .Ltile
    cmp.l   C_PLAYER(%a5),%a2
    bne.w   1f
    move.b  C_B8(%a5),%d0
    and.b   #0xc0,%d0
    beq.w   1f
    tst.w   O_VX(%a2)
    beq.w   1f
    tst.w   O_VY(%a2)
    beq.w   1f
    move.w  C_GFRAME(%a5),%d2
    lsr.w   #2,%d2
    bra.w   4f
1:  tst.w   O_VX(%a2)
    beq.w   2f
    move.b  O_X+2(%a2),%d2
    lsr.b   #3,%d2
    bra.w   4f
2:  tst.w   O_VY(%a2)
    beq.w   .Ltile
    move.b  O_Y+2(%a2),%d2
    lsr.b   #3,%d2
4:  and.w   #3,%d2
    add.w   %d5,%d2
    move.l  C_MFRAME(%a5),%a0
    move.b  0(%a0,%d2.w),O_NEXT(%a2)

.Ltile:
    move.w  O_X+2(%a2),%d0
    or.w    O_Y+2(%a2),%d0
    and.w   #0xfff,%d0
    bne.w   .Lnext
    clr.l   O_VX(%a2)

.Lnext:
    dbra    %d7,.Lloop
    movem.l (%sp)+,%d2-%d7/%a2-%a5
    rts
