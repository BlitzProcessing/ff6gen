    .text

    .globl circle_oct
    .align 2
circle_oct:
    movem.l %d2-%d7,-(%sp)
    move.l  28(%sp),%a0
    move.w  34(%sp),%d0
    moveq   #-1,%d1
    move.b  %d0,%d2
    moveq   #-1,%d3
    moveq   #0,%d4
    move.l  %a0,%a1
co_a:
    cmp.b   %d4,%d0
    bcs.s   co_b
    move.b  %d0,(%a0)+
    sub.b   %d1,%d2
    addq.b  #2,%d1
    addq.b  #1,%d4
    cmp.b   %d3,%d2
    bcs.s   1f
    subq.b  #1,%d0
    add.b   %d0,%d2
    add.b   %d0,%d2
1:  move.b  %d2,%d3
    bra.s   co_a
co_b:
    move.w  %a0,%d0
    sub.w   %a1,%d0
    move.w  %d0,%d7
    lsl.w   #8,%d7
    move.w  #128,%d3
    sub.w   %d0,%d3
    move.l  %a0,%a1
    move.b  -(%a1),%d4
    move.b  %d4,%d6
    subq.b  #1,%d6
    subq.w  #2,%d0
    bmi.s   co_d
co_c:
    move.b  -(%a1),%d5
    cmp.b   %d4,%d5
    beq.s   1f
    move.b  %d6,(%a0)+
    subq.w  #1,%d3
    beq.s   co_d
    move.b  %d5,%d4
1:  subq.b  #1,%d6
    dbra    %d0,co_c
co_d:
    moveq   #0,%d0
    move.w  #128,%d0
    sub.w   %d3,%d0
    or.w    %d7,%d0
    movem.l (%sp)+,%d2-%d7
    rts

    .globl blob_rows
    .align 2
blob_rows:
    movem.l %d2-%d7/%a2-%a3,-(%sp)
    movem.l 36(%sp),%a0-%a2
    move.w  50(%sp),%d0
    sub.w   #128,%d0
    move.w  54(%sp),%d1
    move.w  58(%sp),%a3
    moveq   #0,%d2
    move.b  63(%sp),%d2
    moveq   #0,%d3
    move.w  #255,%d6
    moveq   #111,%d7
br_a:
    move.w  %d0,%d4
    bpl.s   1f
    not.w   %d4
1:  cmp.w   %d1,%d4
    bcc.s   br_none
    move.b  0(%a1,%d4.w),%d3
    move.b  0(%a2,%d2.w),%d4
    ext.w   %d4
    asr.w   #3,%d4
    bpl.s   4f
    addq.w  #1,%d4
4:  add.w   %a3,%d4
    move.w  %d4,%d5
    add.w   %d3,%d5
    ble.s   br_none
    sub.w   %d3,%d4
    bpl.s   2f
    moveq   #0,%d4
2:  cmp.w   %d6,%d4
    bge.s   br_none
    cmp.w   %d6,%d5
    ble.s   3f
    move.w  %d6,%d5
3:  move.b  %d5,112(%a0)
    move.b  %d4,(%a0)+
    addq.w  #2,%d0
    addq.b  #8,%d2
    dbra    %d7,br_a
    bra.s   br_end
br_none:
    clr.b   112(%a0)
    move.b  %d6,(%a0)+
    addq.w  #2,%d0
    addq.b  #8,%d2
    dbra    %d7,br_a
br_end:
    movem.l (%sp)+,%d2-%d7/%a2-%a3
    rts
