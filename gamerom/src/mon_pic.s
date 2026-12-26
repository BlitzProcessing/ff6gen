    .text
    .globl  mon_pic_send
mon_pic_send:
    movem.l d2-d7/a2-a5, -(sp)
    movea.l 44(sp), a0
    movea.l 48(sp), a1
    movea.l 52(sp), a2
    move.w  58(sp), d7
    move.w  62(sp), d6
    lea     0xC00000, a3
    bra.s   9f
1:  moveq   #0, d0
    move.b  (a2)+, d0
    lsr.w   #3, d0
    moveq   #0, d1
    move.b  (a2)+, d1
    lsr.w   #3, d1
    mulu.w  d6, d1
    add.w   d1, d0
    move.b  (a2)+, d2
    addq.l  #1, a2
    moveq   #3, d3
    and.w   d2, d3
    lsr.b   #2, d2
    and.w   #3, d2
2:  lea     (a0,d0.w), a4
    move.w  d3, d4
3:  moveq   #0, d5
    move.b  (a4), d5
    adda.w  d6, a4
    beq.s   5f
    subq.w  #1, d5
    lsl.w   #5, d5
    lea     (a1,d5.w), a5
    .rept 8
    move.l  (a5)+, (a3)
    .endr
    bra.s   6f
5:  .rept 8
    move.l  d5, (a3)
    .endr
6:  dbra    d4, 3b
    addq.w  #1, d0
    dbra    d2, 2b
9:  dbra    d7, 1b
    movem.l (sp)+, d2-d7/a2-a5
    rts
