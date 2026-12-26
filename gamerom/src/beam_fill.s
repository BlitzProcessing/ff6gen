    .text
    .globl beam_fill
    .align 2
beam_fill:
    movem.l %d2-%d7/%a2-%a6,-(%sp)
    movea.l 48(%sp),%a3
    movea.l 52(%sp),%a0
    movea.l 56(%sp),%a2
    move.w  62(%sp),%d7
    swap    %d7
    move.w  66(%sp),%d7
    adda.w  %d7,%a0
    lea     mode_ram+8126,%a4
    lea     mode_ram+6270,%a5
    lea     beam_masks,%a6
.Lline:
    moveq   #0,%d0
    move.b  (%a0)+,%d0
    moveq   #0,%d1
    move.b  77(%a0),%d1
    cmp.w   %d0,%d1
    bcs.w   .Lnext
    move.l  %d7,%d2
    swap    %d2
    add.w   %d7,%d2
    and.w   #255,%d2
    cmp.w   #128,%d2
    bcc.w   .Lnext
    move.w  %d7,%d3
    lsr.w   #3,%d3
    moveq   #0,%d4
    move.b  0(%a2,%d3.w),%d4
    sub.w   %d4,%d0
    sub.w   %d4,%d1
    cmp.w   #31,%d1
    bls.s   1f
    moveq   #31,%d1
1:  lsr.w   #3,%d4
    move.w  %d2,%d5
    lsr.w   #3,%d5
    lsl.w   #5,%d5
    add.w   %d5,%d4
    lea     0(%a4,%d4.w),%a1
    and.w   #7,%d2
    add.w   %d2,%d2
    add.w   %d2,%d2
    lsl.w   #7,%d3
    move.w  %d7,%d4
    and.w   #7,%d4
    add.w   %d4,%d4
    add.w   %d4,%d4
    add.w   %d4,%d3
    moveq   #7,%d4
    and.w   %d0,%d4
    add.w   %d4,%d4
    add.w   %d4,%d4
    move.l  0(%a6,%d4.w),%d5
    moveq   #7,%d4
    and.w   %d1,%d4
    add.w   %d4,%d4
    add.w   %d4,%d4
    move.l  32(%a6,%d4.w),%d6
    lsr.w   #3,%d0
    lsr.w   #3,%d1
    adda.w  %d0,%a1
    move.w  %d0,%d4
    lsl.w   #5,%d4
    add.w   %d4,%d3
    sub.w   %d0,%d1
    bne.s   2f
    and.l   %d6,%d5
2:  moveq   #0,%d4
    move.b  (%a1)+,%d4
    lsl.w   #5,%d4
    add.w   %d2,%d4
    move.l  0(%a5,%d4.w),%d4
    and.l   %d5,%d4
    move.l  %d4,0(%a3,%d3.w)
    add.w   #32,%d3
    moveq   #-1,%d5
    subq.w  #1,%d1
    bmi.s   .Lnext
    bne.s   2b
    move.l  %d6,%d5
    bra.s   2b
.Lnext:
    addq.w  #1,%d7
    cmp.w   70(%sp),%d7
    bcs.w   .Lline
    movem.l (%sp)+,%d2-%d7/%a2-%a6
    rts

    .section .rodata
    .align 2
beam_masks:
    .long   0xffffffff, 0x0fffffff, 0x00ffffff, 0x000fffff, 0x0000ffff, 0x00000fff, 0x000000ff, 0x0000000f
    .long   0xf0000000, 0xff000000, 0xfff00000, 0xffff0000, 0xfffff000, 0xffffff00, 0xfffffff0, 0xffffffff
