    .text
    .align 2
    .globl march_gen
march_gen:
    movem.l %d2-%d7/%a2-%a6,-(%sp)
    movem.l 48(%sp),%a2-%a5
    move.w  66(%sp),%d7
    subq.w  #1,%d7
    movea.l (%a3)+,%a0
    movea.l (%a3)+,%a1
    lea     -16(%a1),%a1
1:
    move.l  %a0,(%a2)+
    moveq   #0,%d1
    move.b  (%a4)+,%d1
    moveq   #0,%d2
    move.b  (%a5)+,%d2
    lsl.w   #3,%d2
    neg.w   %d2
    lsl.w   #8,%d2
    move.w  %d1,%d0
    lsl.w   #7,%d0
    sub.w   %d0,%d2
    moveq   #-1,%d5
    moveq   #0,%d6
2:
    cmpa.l  %a1,%a0
    bls.s   3f
    move.l  (%a3)+,%d0
    beq.s   9f
    move.w  #0x4EF9,(%a0)+
    move.l  %d0,(%a0)
    movea.l %d0,%a0
    movea.l (%a3)+,%a1
    lea     -16(%a1),%a1
3:
    move.w  %d2,%d3
    lsr.w   #8,%d3
    add.w   %d1,%d2
    move.w  %d2,%d4
    lsr.w   #8,%d4
    add.w   %d1,%d2
    move.w  %d3,%d0
    lsl.w   #8,%d0
    or.w    %d4,%d0
    cmp.w   %d0,%d5
    beq.s   4f
    move.w  %d0,%d5
    move.w  #0x1028,(%a0)+
    move.w  %d3,(%a0)+
    move.w  #0x8028+1,(%a0)+
    move.w  %d4,(%a0)+
4:
    move.w  #0x14C0,%d0
    btst    #1,%d6
    beq.s   5f
    move.w  #0x16C0,%d0
5:
    move.w  %d0,(%a0)+
    addq.w  #1,%d6
    cmp.w   #128,%d6
    bne.s   2b
    move.w  #0x4E75,(%a0)+
    dbra    %d7,1b
    moveq   #1,%d0
9:
    movem.l (%sp)+,%d2-%d7/%a2-%a6
    rts
