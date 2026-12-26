    .text
    .align 2
fl_lft:
    .long   0x00000000, 0xf0000000, 0xff000000, 0xfff00000, 0xffff0000, 0xfffff000, 0xffffff00, 0xfffffff0
fl_rgt:
    .long   0x0fffffff, 0x00ffffff, 0x000fffff, 0x0000ffff, 0x00000fff, 0x000000ff, 0x0000000f, 0x00000000

    .equ FC_LR, 44
    .equ FC_W, 48
    .equ FC_TB, 52
    .equ FC_SLOT, 58
    .equ FC_N, 62

    .globl fl_cells
    .align 2
fl_cells:
    movem.l %d2-%d7/%a2-%a5,-(%sp)
    move.l  FC_LR(%sp),%a2
    move.l  FC_W(%sp),%a3
    move.l  FC_TB(%sp),%a0
    move.w  FC_SLOT(%sp),%d6
    move.w  FC_N(%sp),%d5
    lea     fl_lft(%pc),%a4
    lea     fl_rgt(%pc),%a5
    moveq   #0,%d7
fc_cell:
    move.w  %d7,%d0
    addq.w  #7,%d0
    cmp.w   32(%a2),%d0
    blt.w   fc_next
    cmp.w   34(%a2),%d7
    bgt.w   fc_next
    tst.w   40(%a2)
    beq.s   1f
    cmp.w   36(%a2),%d7
    blt.s   1f
    cmp.w   38(%a2),%d0
    bgt.s   1f
    clr.w   (%a3)
    bra.w   fc_next
1:  move.w  (%a3),%d4
    tst.w   %d5
    bne.s   2f
    move.w  %d7,%d0
    addq.w  #4,%d0
    cmp.w   16(%a2),%d0
    blt.w   fc_next
    subq.w  #1,%d0
    cmp.w   18(%a2),%d0
    bgt.w   fc_next
    clr.w   (%a3)
    bra.w   fc_next
2:
    move.w  %d4,%d0
    andi.w  #0x7ff,%d0
    lsl.w   #5,%d0
    moveq   #0,%d1
    move.w  %d0,%d1
    andi.w  #0x3fff,%d1
    swap    %d1
    rol.w   #2,%d0
    andi.w  #3,%d0
    move.w  %d0,%d1
    move.w  %sr,-(%sp)
    ori.w   #0x0700,%sr
    move.w  #0x8f02,0xc00004
    move.l  %d1,0xc00004
    move.l  0xc00000,(%a0)
    move.l  0xc00000,4(%a0)
    move.l  0xc00000,8(%a0)
    move.l  0xc00000,12(%a0)
    move.l  0xc00000,16(%a0)
    move.l  0xc00000,20(%a0)
    move.l  0xc00000,24(%a0)
    move.l  0xc00000,28(%a0)
    move.w  (%sp)+,%sr
    moveq   #0,%d3
fc_line:
    move.w  %d3,%d0
    btst    #12,%d4
    beq.s   3f
    moveq   #7,%d0
    sub.w   %d3,%d0
3:  add.w   %d0,%d0
    add.w   %d0,%d0
    move.w  0(%a2,%d0.w),%d1
    move.w  2(%a2,%d0.w),%d2
    sub.w   %d7,%d1
    sub.w   %d7,%d2
    cmp.w   #7,%d1
    bgt.s   fc_lnext
    tst.w   %d2
    bmi.s   fc_lnext
    cmp.w   %d2,%d1
    bgt.s   fc_lnext
    tst.w   %d1
    bpl.s   4f
    moveq   #0,%d1
4:  cmp.w   #7,%d2
    ble.s   5f
    moveq   #7,%d2
5:  btst    #11,%d4
    beq.s   6f
    moveq   #7,%d0
    sub.w   %d2,%d0
    moveq   #7,%d2
    sub.w   %d1,%d2
    move.w  %d0,%d1
6:  add.w   %d1,%d1
    add.w   %d1,%d1
    add.w   %d2,%d2
    add.w   %d2,%d2
    move.l  0(%a4,%d1.w),%d0
    or.l    0(%a5,%d2.w),%d0
    move.w  %d3,%d1
    add.w   %d1,%d1
    add.w   %d1,%d1
    and.l   %d0,0(%a0,%d1.w)
fc_lnext:
    addq.w  #1,%d3
    cmp.w   #8,%d3
    blt.s   fc_line
    move.w  %d6,%d0
    lsl.w   #5,%d0
    moveq   #0,%d1
    move.w  %d0,%d1
    andi.w  #0x3fff,%d1
    ori.w   #0x4000,%d1
    swap    %d1
    rol.w   #2,%d0
    andi.w  #3,%d0
    move.w  %d0,%d1
    move.w  %sr,-(%sp)
    ori.w   #0x0700,%sr
    move.w  #0x8f02,0xc00004
    move.l  %d1,0xc00004
    move.l  (%a0),0xc00000
    move.l  4(%a0),0xc00000
    move.l  8(%a0),0xc00000
    move.l  12(%a0),0xc00000
    move.l  16(%a0),0xc00000
    move.l  20(%a0),0xc00000
    move.l  24(%a0),0xc00000
    move.l  28(%a0),0xc00000
    move.w  (%sp)+,%sr
    andi.w  #0xf800,%d4
    or.w    %d6,%d4
    move.w  %d4,(%a3)
    addq.w  #1,%d6
    subq.w  #1,%d5
fc_next:
    addq.l  #2,%a3
    addq.w  #8,%d7
    cmp.w   #64,%d7
    blt.w   fc_cell
    move.w  FC_N(%sp),%d0
    sub.w   %d5,%d0
    movem.l (%sp)+,%d2-%d7/%a2-%a5
    rts
