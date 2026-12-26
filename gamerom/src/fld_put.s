    .equ F_TX, 0
    .equ F_MW, 2
    .equ F_LX, 4
    .equ F_X0, 6
    .equ F_TY, 8
    .equ F_MH, 10
    .equ F_LY, 12
    .equ F_Y0, 14
    .equ F_WT, 16
    .equ F_WLEN, 18
    .equ F_BASE, 20
    .equ F_END, 22

    .text
    .align 2
    .globl fld_put
fld_put:
    movem.l %d2-%d4/%a2,-(%sp)
    move.l  20(%sp),%a1
    move.l  24(%sp),%a0
    move.w  30(%sp),%d2
    move.w  34(%sp),%d0
    move.w  38(%sp),%a2
    subq.w  #8,%a2
    move.w  #0x80,%d3
    moveq   #64,%d1
    sub.w   %d0,%d1
    bls.s   3f
    cmp.w   %d1,%d2
    bls.s   2f
    move.w  %d1,%d2
    bra.s   2f
1:  move.w  (%a0)+,%d4
    add.w   %d3,%d4
    move.w  (%a0)+,%d1
    add.w   %d3,%d1
    move.w  %d1,(%a1)+
    move.w  (%a0)+,%d1
    move.b  (%a0),(%a1)+
    addq.l  #2,%a0
    addq.w  #1,%d0
    move.b  %d0,(%a1)+
    move.w  %d1,(%a1)+
    move.w  %d4,(%a1)+
    add.l   %a2,%a0
2:  dbra    %d2,1b
3:  movem.l (%sp)+,%d2-%d4/%a2
    rts

    .align 2
    .globl veh_put
veh_put:
    movem.l %d2-%d7/%a2,-(%sp)
    move.l  32(%sp),%a0
    move.l  36(%sp),%a1
    move.l  40(%sp),%a2
    move.w  46(%sp),%d2
    move.w  50(%sp),%d3
    move.w  54(%sp),%d4
    move.w  58(%sp),%d5
    move.w  62(%sp),%d6
    bra.s   3f
1:  move.b  2(%a0),%d1
    lsr.b   #1,%d1
    bcc.s   4f
    tst.w   %d6
    bne.s   2f
    move.w  %d5,%d1
    bra.s   5f
4:  bne.s   6f
    move.w  %d4,%d1
5:  move.b  (%a0)+,%d0
    ext.w   %d0
    add.w   %d2,%d0
    move.w  %d0,(%a1)+
    move.b  (%a0)+,%d0
    ext.w   %d0
    add.w   %d3,%d0
    move.w  %d0,(%a1)+
    addq.l  #2,%a0
    add.w   (%a0)+,%d1
    move.w  %d1,(%a1)+
    move.w  %d7,(%a1)+
3:  move.b  3(%a0),%d7
    lsl.w   #8,%d7
    bne.s   1b
    move.l  %a1,%d0
    movem.l (%sp)+,%d2-%d7/%a2
    rts
2:  addq.l  #6,%a0
    bra.s   3b
6:  move.b  (%a0)+,%d0
    ext.w   %d0
    add.w   %d2,%d0
    move.w  %d0,(%a2)+
    move.b  (%a0)+,%d0
    ext.w   %d0
    add.w   %d3,%d0
    move.w  %d0,(%a2)+
    addq.l  #2,%a0
    move.w  (%a0)+,%d1
    add.w   %d4,%d1
    move.w  %d1,(%a2)+
    move.w  %d7,(%a2)+
    bra.s   3b

    .align 2
    .globl fire_put
fire_put:
    movem.l %d2-%d7/%a2-%a3,-(%sp)
    move.l  36(%sp),%a1
    move.l  40(%sp),%a0
    move.l  44(%sp),%a2
    move.w  50(%sp),%d6
    move.w  54(%sp),%d7
    move.w  F_TX(%a2),%d1
    move.w  F_MW(%a2),%d4
    move.w  F_LX(%a2),%d5
    move.w  F_BASE(%a2),%a3
    bra.s   2f
1:  addq.l  #4,%a0
2:  lsr.w   #1,%d6
    bcs.s   3f
    bne.s   1b
4:  move.w  %d7,%d0
    movem.l (%sp)+,%d2-%d7/%a2-%a3
    rts
3:  moveq   #0,%d2
    move.b  (%a0)+,%d2
    sub.b   %d1,%d2
    and.b   %d4,%d2
    cmp.b   %d5,%d2
    bhi.s   5f
    moveq   #0,%d3
    move.b  (%a0)+,%d3
    sub.b   F_TY+1(%a2),%d3
    and.b   F_MH+1(%a2),%d3
    cmp.b   F_LY+1(%a2),%d3
    bhi.s   6f
    lsl.w   #4,%d2
    add.w   F_X0(%a2),%d2
    lsl.w   #4,%d3
    add.w   F_Y0(%a2),%d3
    move.w  %d3,(%a1)+
    addq.w  #1,%d7
    move.b  #5,(%a1)+
    move.b  %d7,(%a1)+
    addq.l  #1,%a0
    moveq   #0,%d0
    move.b  (%a0)+,%d0
    lsl.w   #2,%d0
    bclr    #8,%d0
    beq.s   7f
    or.w    #0x2000,%d0
7:  bclr    #9,%d0
    beq.s   8f
    sub.w   F_WT(%a2),%d3
    cmp.w   F_WLEN(%a2),%d3
    bcs.s   8f
    or.w    #0x8000,%d0
8:  add.w   %a3,%d0
    move.w  %d0,(%a1)+
    move.w  %d2,(%a1)+
    cmp.w   F_END(%a2),%d7
    bcs.w   2b
    bra.w   4b
5:  addq.l  #3,%a0
    bra.w   2b
6:  addq.l  #2,%a0
    bra.w   2b

    .align 2
    .globl fire_vis
fire_vis:
    movem.l %d2-%d6/%a2,-(%sp)
    move.l  28(%sp),%a0
    move.l  32(%sp),%a2
    move.w  38(%sp),%d6
    moveq   #0,%d0
    moveq   #7,%d5
    move.b  F_TX+1(%a2),%d1
    move.b  F_MW+1(%a2),%d4
1:  lsr.b   #1,%d0
    lsr.b   #1,%d6
    bcc.s   2f
    move.b  (%a0),%d2
    sub.b   %d1,%d2
    and.b   %d4,%d2
    cmp.b   #16,%d2
    bhi.s   2f
    move.b  1(%a0),%d2
    sub.b   F_TY+1(%a2),%d2
    and.b   F_MH+1(%a2),%d2
    cmp.b   #14,%d2
    bhi.s   2f
    tas     %d0
2:  addq.l  #4,%a0
    dbra    %d5,1b
    movem.l (%sp)+,%d2-%d6/%a2
    rts
