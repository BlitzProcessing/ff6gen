    .text
    .align 2
    .globl triangle_build
triangle_build:
    movem.l %d2-%d7/%a2-%a6,-(%sp)
    move.l 48(%sp),%a2
    move.l 52(%sp),%a3
    lea -24(%sp),%sp
    move.l %sp,%a4
    lea title_wave,%a5
    lea tri_angles,%a6
    tst.w 82(%sp)
    beq.s 1f
    addq.l #6,%a6
1:  moveq #0,%d6
    move.b 3(%a3),%d6
    tst.w 82(%sp)
    beq.s 2f
    not.b %d6
2:  moveq #0,%d5
    move.b 2(%a3),%d5
    moveq #5,%d7
3:  moveq #0,%d0
    move.b (%a6)+,%d0
    add.b %d6,%d0
    moveq #0,%d1
    move.b 0(%a5,%d0.w),%d1
    bpl.s 4f
    not.b %d1
    mulu.w %d5,%d1
    lsr.w #8,%d1
    neg.w %d1
    bra.s 5f
4:  mulu.w %d5,%d1
    lsr.w #8,%d1
5:  add.w #128,%d1
    and.w #255,%d1
    moveq #0,%d0
    move.w %d7,%d0
    not.w %d0
    and.w #1,%d0
    move.b 0(%a3,%d0.w),%d0
    and.w #255,%d0
    add.w %d0,%d1
    sub.w #128,%d1
    move.w %d1,(%a4)+
    dbra %d7,3b
    move.l (%sp),(%a4)
    move.l %sp,%a4
    lea 112(%a2),%a3
    moveq #1,%d7
tri_row:
    move.w #32767,%d6
    move.w #-32768,%d5
    move.l %a4,%a0
    moveq #2,%d4
tri_edge:
    move.w (%a0),%d0
    move.w 2(%a0),%d1
    move.w 4(%a0),%d2
    move.w 6(%a0),%d3
    cmp.w %d3,%d1
    ble.s 6f
    exg %d0,%d2
    exg %d1,%d3
6:  cmp.w %d1,%d7
    blt.s tri_next
    cmp.w %d3,%d7
    bge.s tri_next
    sub.w %d1,%d3
    sub.w %d0,%d2
    neg.w %d1
    add.w %d7,%d1
    muls.w %d1,%d2
    divs.w %d3,%d2
    add.w %d2,%d0
    cmp.w %d6,%d0
    bge.s 7f
    move.w %d0,%d6
7:  cmp.w %d5,%d0
    ble.s tri_next
    move.w %d0,%d5
tri_next:
    addq.l #4,%a0
    dbra %d4,tri_edge
    cmp.w #247,%d6
    bgt.s tri_empty
    cmp.w #8,%d5
    blt.s tri_empty
    cmp.w %d5,%d6
    bgt.s tri_empty
    cmp.w #8,%d6
    bge.s 8f
    moveq #8,%d6
8:  cmp.w #247,%d5
    ble.s 9f
    move.w #247,%d5
9:  move.w %d7,%d0
    lsr.w #1,%d0
    move.b %d6,0(%a2,%d0.w)
    move.b %d5,0(%a3,%d0.w)
    bra.s tri_done
tri_empty:
    move.w %d7,%d0
    lsr.w #1,%d0
    move.b #255,0(%a2,%d0.w)
    clr.b 0(%a3,%d0.w)
tri_done:
    addq.w #2,%d7
    cmp.w #224,%d7
    blt.w tri_row
    lea 24(%sp),%sp
    movem.l (%sp)+,%d2-%d7/%a2-%a6
    rts
tri_angles:
    .byte 0,64,85,149,170,234
    .byte 0,64,80,144,144,74
