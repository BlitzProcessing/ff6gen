    .text

    .globl sprpal_conv
    .align 2
sprpal_conv:
    move.l  4(%sp),%a0
    move.l  8(%sp),%a1
    move.l  16(%sp),%d1
    move.l  %a2,-(%sp)
    move.l  12+4(%sp),%a2
    subq.w  #1,%d1
    bmi.w   2f
    moveq   #0,%d0
1:
    move.b  (%a1)+,%d0
    move.b  0(%a0,%d0.w),(%a2)+
    move.b  (%a1)+,%d0
    move.b  0(%a0,%d0.w),(%a2)+
    move.b  (%a1)+,%d0
    move.b  0(%a0,%d0.w),(%a2)+
    move.b  (%a1)+,%d0
    move.b  0(%a0,%d0.w),(%a2)+
    move.b  (%a1)+,%d0
    move.b  0(%a0,%d0.w),(%a2)+
    move.b  (%a1)+,%d0
    move.b  0(%a0,%d0.w),(%a2)+
    move.b  (%a1)+,%d0
    move.b  0(%a0,%d0.w),(%a2)+
    move.b  (%a1)+,%d0
    move.b  0(%a0,%d0.w),(%a2)+
    move.b  (%a1)+,%d0
    move.b  0(%a0,%d0.w),(%a2)+
    move.b  (%a1)+,%d0
    move.b  0(%a0,%d0.w),(%a2)+
    move.b  (%a1)+,%d0
    move.b  0(%a0,%d0.w),(%a2)+
    move.b  (%a1)+,%d0
    move.b  0(%a0,%d0.w),(%a2)+
    move.b  (%a1)+,%d0
    move.b  0(%a0,%d0.w),(%a2)+
    move.b  (%a1)+,%d0
    move.b  0(%a0,%d0.w),(%a2)+
    move.b  (%a1)+,%d0
    move.b  0(%a0,%d0.w),(%a2)+
    move.b  (%a1)+,%d0
    move.b  0(%a0,%d0.w),(%a2)+
    move.b  (%a1)+,%d0
    move.b  0(%a0,%d0.w),(%a2)+
    move.b  (%a1)+,%d0
    move.b  0(%a0,%d0.w),(%a2)+
    move.b  (%a1)+,%d0
    move.b  0(%a0,%d0.w),(%a2)+
    move.b  (%a1)+,%d0
    move.b  0(%a0,%d0.w),(%a2)+
    move.b  (%a1)+,%d0
    move.b  0(%a0,%d0.w),(%a2)+
    move.b  (%a1)+,%d0
    move.b  0(%a0,%d0.w),(%a2)+
    move.b  (%a1)+,%d0
    move.b  0(%a0,%d0.w),(%a2)+
    move.b  (%a1)+,%d0
    move.b  0(%a0,%d0.w),(%a2)+
    move.b  (%a1)+,%d0
    move.b  0(%a0,%d0.w),(%a2)+
    move.b  (%a1)+,%d0
    move.b  0(%a0,%d0.w),(%a2)+
    move.b  (%a1)+,%d0
    move.b  0(%a0,%d0.w),(%a2)+
    move.b  (%a1)+,%d0
    move.b  0(%a0,%d0.w),(%a2)+
    move.b  (%a1)+,%d0
    move.b  0(%a0,%d0.w),(%a2)+
    move.b  (%a1)+,%d0
    move.b  0(%a0,%d0.w),(%a2)+
    move.b  (%a1)+,%d0
    move.b  0(%a0,%d0.w),(%a2)+
    move.b  (%a1)+,%d0
    move.b  0(%a0,%d0.w),(%a2)+
    dbra    %d1,1b
2:  move.l  (%sp)+,%a2
    rts

    .globl sprpal_conv_hf
    .align 2
sprpal_conv_hf:
    move.l  4(%sp),%a0
    move.l  8(%sp),%a1
    move.l  16(%sp),%d1
    move.l  %a2,-(%sp)
    move.l  12+4(%sp),%a2
    subq.w  #1,%d1
    bmi.w   2f
    moveq   #0,%d0
1:
    .rept 8
    move.b  3(%a1),%d0
    move.b  0(%a0,%d0.w),(%a2)+
    move.b  2(%a1),%d0
    move.b  0(%a0,%d0.w),(%a2)+
    move.b  1(%a1),%d0
    move.b  0(%a0,%d0.w),(%a2)+
    move.b  (%a1),%d0
    move.b  0(%a0,%d0.w),(%a2)+
    addq.l  #4,%a1
    .endr
    dbra    %d1,1b
2:  move.l  (%sp)+,%a2
    rts

    .globl pal_offset_run
    .align 2
pal_offset_run:
    movem.l %d2-%d4/%a2,-(%sp)
    movem.l 20(%sp),%a0-%a2
    move.l  32(%sp),%d1
    move.l  36(%sp),%d2
    subq.w  #1,%d2
    bmi.s   4f
1:
    move.w  (%a1)+,%d0
    lsr.l   #1,%d1
    bcc.s   2f
    moveq   #0x0e,%d3
    and.w   %d0,%d3
    move.w  0(%a2,%d3.w),%d4
    lsr.w   #4,%d0
    moveq   #0x0e,%d3
    and.w   %d0,%d3
    or.w    16(%a2,%d3.w),%d4
    lsr.w   #4,%d0
    and.w   #0x0e,%d0
    or.w    32(%a2,%d0.w),%d4
    move.w  %d4,(%a0)+
    dbra    %d2,1b
    bra.s   4f
2:
    addq.l  #2,%a0
    dbra    %d2,1b
4:
    movem.l (%sp)+,%d2-%d4/%a2
    rts

    .macro PAL_UP_ONE
    moveq   #31,%d1
    and.w   %d0,%d1
    add.w   %d1,%d1
    move.w  0(%a3,%d1.w),%d3
    lsr.w   #4,%d0
    moveq   #62,%d1
    and.w   %d0,%d1
    or.w    64(%a3,%d1.w),%d3
    lsr.w   #5,%d0
    and.w   #62,%d0
    or.w    128-256(%a4,%d0.w),%d3
    move.w  %d3,(%a2)+
    .endm
    .globl pal_upload_run
    .align 2
pal_upload_run:
    movem.l %d2-%d3/%a2-%a4,-(%sp)
    movem.l 24(%sp),%a0-%a3
    move.l  40(%sp),%d2
    lea     256(%a3),%a4
    subq.w  #1,%d2
    tst.l   44(%sp)
    bne.s   3f
1:
    move.w  (%a0)+,%d0
    cmp.w   (%a1)+,%d0
    beq.s   2f
    move.w  %d0,-2(%a1)
    PAL_UP_ONE
    dbra    %d2,1b
    bra.s   4f
2:
    addq.l  #2,%a2
    dbra    %d2,1b
    bra.s   4f
3:
    move.w  (%a0)+,%d0
    move.w  %d0,(%a1)+
    PAL_UP_ONE
    dbra    %d2,3b
4:
    movem.l (%sp)+,%d2-%d3/%a2-%a4
    rts

    .globl  dma_last_first
    .type   dma_last_first, @function
    .align  2
dma_last_first:
    move.l  4(%sp), %a0
    move.l  8(%sp), %d0
    movem.l %d2-%d7/%a2, -(%sp)
    movem.l (%a0), %d4-%d7
    bra.s   2f
1:  movem.l -16(%a0), %d1-%d3/%a2
    cmpa.w  #0, %a2
    blt.s   3f
    movem.l %d1-%d3/%a2, (%a0)
    lea     -16(%a0), %a0
2:  dbra    %d0, 1b
3:  movem.l %d4-%d7, (%a0)
    movem.l (%sp)+, %d2-%d7/%a2
    rts
