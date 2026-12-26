    .text
    .align 2
    .globl text_pack_next
text_pack_next:
    move.l  4(%sp),%a0
    moveq   #0,%d0
    moveq   #0,%d1
    move.b  20(%a0),%d1
    beq.s   2f
    subq.w  #1,%d1
    move.w  %d1,%d0
    add.w   %d0,%d0
    move.w  4(%a0,%d0.w),%d0
    bra.s   5f
2:  move.l  (%a0),%a1
    move.b  (%a1)+,%d0
    move.l  %a1,(%a0)
    tst.b   21(%a0)
    bne.s   9f
    cmp.b   #0x80,%d0
    bhs.s   5f
    cmp.b   #0x1b,%d0
    blo.s   6f
    beq.s   7f
    cmp.b   #0x1f,%d0
    bhi.s   8f
    sub.b   #0x1b,%d0
    lsl.w   #8,%d0
    move.b  (%a1)+,%d0
    move.l  %a1,(%a0)
    bra.s   5f
7:  move.b  (%a1)+,%d0
    move.l  %a1,(%a0)
    cmp.b   #0x20,%d0
    bhs.s   8f
6:  tst.b   22(%a0)
    beq.s   8f
    cmp.b   #0x11,%d0
    beq.s   3f
    cmp.b   #0x14,%d0
    beq.s   3f
    cmp.b   #0x16,%d0
    beq.s   3f
    cmp.b   #0x1c,%d0
    blo.s   8f
3:  move.b  #1,21(%a0)
8:  rts
9:  subq.b  #1,21(%a0)
    rts
5:  cmp.w   #0x80,%d0
    blo.s   4f
    tst.w   %d0
    bmi.s   4f
    lea     ff6_pairs-512,%a1
    move.l  %d2,-(%sp)
1:  add.w   %d0,%d0
    add.w   %d0,%d0
    move.l  0(%a1,%d0.w),%d2
    move.w  %d1,%d0
    add.w   %d0,%d0
    move.w  %d2,4(%a0,%d0.w)
    addq.w  #1,%d1
    swap    %d2
    move.w  %d2,%d0
    cmp.w   #0x80,%d0
    blo.s   0f
    tst.w   %d0
    bpl.s   1b
0:  move.l  (%sp)+,%d2
4:  move.b  %d1,20(%a0)
    rts
