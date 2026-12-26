    .text
    .globl trench_h
    .align 2
trench_h:
    movem.l %d2-%d7/%a2-%a5,-(%sp)
    move.l  44(%sp),%a0
    move.l  48(%sp),%a1
    move.l  52(%sp),%a5
    lea     128(%a1),%a2
    lea     trench_depth+292,%a3
    lea     trench_invscale+292,%a4
    move.w  #145,%d5
    move.w  10(%a5),%d6
    moveq   #0,%d2
    moveq   #-1,%d3
    move.w  12(%a5),%d7
    beq.s   1f
    subq.w  #1,%d7
    move.w  0(%a2,%d6.w),%d3
    sub.w   8(%a5),%d3
    bsr.s   offset
1:  move.w  -(%a3),%d0
    ble.s   5f
    cmp.w   %d0,%d3
    bcc.s   3f
    tst.w   %d7
    beq.s   3f
2:  addq.w  #2,%d6
    andi.w  #126,%d6
    move.w  0(%a2,%d6.w),%d3
    sub.w   8(%a5),%d3
    subq.w  #1,%d7
    beq.s   21f
    cmp.w   %d0,%d3
    bcs.s   2b
21: bsr.s   offset
3:  move.w  %d2,%d1
    muls.w  -(%a4),%d1
    asr.l   #8,%d1
    cmpi.w  #130,%d1
    ble.s   4f
    move.w  #130,%d1
4:  cmpi.w  #-130,%d1
    bge.s   41f
    move.w  #-130,%d1
41: subi.w  #128,%d1
    move.w  %d1,-(%a0)
    dbf     %d5,1b
    bra.s   6f
5:  subq.l  #2,%a4
    move.w  #-128,-(%a0)
    dbf     %d5,1b
6:  movem.l (%sp)+,%d2-%d7/%a2-%a5
    rts
offset:
    move.w  -128(%a1,%d6.w),%d2
    sub.w   4(%a5),%d2
    lsl.w   #4,%d2
    asr.w   #4,%d2
    muls.w  (%a5),%d2
    move.w  0(%a1,%d6.w),%d1
    sub.w   6(%a5),%d1
    lsl.w   #4,%d1
    asr.w   #4,%d1
    muls.w  2(%a5),%d1
    sub.l   %d1,%d2
    asr.l   #8,%d2
    rts

    .globl trench_tile
    .align 2
trench_tile:
    movem.l %d2-%d4/%a2-%a4,-(%sp)
    move.l  28(%sp),%a0
    move.l  32(%sp),%a4
    move.l  36(%sp),%d3
    moveq   #0,%d0
    moveq   #0,%d1
    moveq   #7,%d4
1:  movem.l (%a4)+,%a1-%a3
    adda.w  %d3,%a1
    .rept 4
    move.b  (%a1)+,%d0
    move.b  0(%a2,%d0.w),%d1
    move.b  0(%a3,%d1.w),%d2
    lsl.b   #4,%d2
    move.b  (%a1)+,%d0
    move.b  0(%a2,%d0.w),%d1
    or.b    0(%a3,%d1.w),%d2
    move.b  %d2,(%a0)+
    .endr
    dbf     %d4,1b
    movem.l (%sp)+,%d2-%d4/%a2-%a4
    rts
