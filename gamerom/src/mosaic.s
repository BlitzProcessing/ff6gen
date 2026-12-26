    .text
    .globl mos_hint
    .align 2
mos_hint:
    move.l  %d0,-(%sp)
    move.l  %a0,-(%sp)
    moveq   #0,%d0
    move.b  0xC00008,%d0
    addq.w  #1,%d0
    lsr.w   #1,%d0
    lea     lut_third,%a0
    move.b  0(%a0,%d0.w),%d0
    add.w   %d0,%d0
    movea.l mos_vs_live,%a0
    move.w  0(%a0,%d0.w),%d0
    move.l  #0x40000010,0xC00004
    add.w   #256,%d0
    move.w  %d0,0xC00000
    sub.w   #256,%d0
    move.w  %d0,0xC00000
    move.l  (%sp)+,%a0
    move.l  (%sp)+,%d0
    rte

    .macro BLOCK
    move.w  %d1,%d2
    lsr.w   #4,%d2
    add.w   %d2,%d2
    move.w  0(%a4,%d2.w),%d2
    and.w   #15,%d1
    add.w   %d1,%d1
    add.w   %d1,%d2
    move.w  0(%a6,%d2.l),%d1
    bclr    #0,%d1
    bne.s   8f
    move.l  4(%a5,%d1.l),%d2
    move.l  0(%a5,%d1.l),%d1
    bra.s   9f
8:  move.l  4(%a5,%d1.l),%d2
    move.l  0(%a5,%d1.l),%d1
    swap    %d1
    swap    %d2
    eori.l  #0x08000800,%d1
    eori.l  #0x08000800,%d2
9:
    .endm
    .macro CELL
    moveq   #0,%d1
    moveq   #0,%d2
    move.b  0(%a2,%d0.w),%d1
    move.w  %d0,%d2
    lsr.w   #3,%d2
    btst    %d0,0(%a3,%d2.w)
    beq.s   7f
    add.w   #256,%d1
7:
    .endm

    .globl blk_row
    .align 2
blk_row:
    movem.l %d2-%d7/%a2-%a6,-(%sp)
    movem.l 48(%sp),%a0-%a1
    movea.l 56(%sp),%a6
    movem.l (%a6)+,%a2-%a4
    movem.w (%a6)+,%d3-%d6
    addq.l  #2,%a6
    move.l  (%a6),%d7
    movea.l fmt_pool,%a5
    movea.l fmt_ids,%a6
1:  move.w  %d4,%d0
    add.w   %d3,%d0
    CELL
    BLOCK
    add.l   %d7,%d1
    add.l   %d7,%d2
    move.l  %d1,(%a0)+
    move.l  %d2,(%a1)+
    addq.w  #1,%d4
    and.w   %d5,%d4
    dbra    %d6,1b
    movem.l (%sp)+,%d2-%d7/%a2-%a6
    rts

    .globl blk_col
    .align 2
blk_col:
    movem.l %d2-%d7/%a2-%a6,-(%sp)
    movem.l 48(%sp),%a0-%a1
    movea.l 56(%sp),%a6
    movem.l (%a6)+,%a2-%a4
    move.w  (%a6)+,%d0
    addq.l  #2,%a6
    movem.w (%a6)+,%d5-%d6
    move.w  (%a6)+,%d3
    move.l  (%a6),%d7
    movea.l fmt_pool,%a5
    movea.l fmt_ids,%a6
1:  CELL
    BLOCK
    add.l   %d7,%d1
    add.l   %d7,%d2
    move.w  %d1,(%a1)+
    swap    %d1
    move.w  %d1,(%a0)+
    move.w  %d2,(%a1)+
    swap    %d2
    move.w  %d2,(%a0)+
    add.w   %d3,%d0
    and.w   %d5,%d0
    dbra    %d6,1b
    movem.l (%sp)+,%d2-%d7/%a2-%a6
    rts

    .macro PIX p, q, ctrl, data, sr
    move.w  \q,%d1
    move.w  \q,%d0
    and.w   #0x1800,%d0
    beq.s   1f
    lsr.w   #8,%d0
1:  lsl.w   #5,%d1
    add.w   0(\p,%d0.w),%d1
    move.w  2(\p,%d0.w),%d3
    move.w  %d1,%d2
    and.w   #0x3fff,%d2
    rol.w   #2,%d1
    and.w   #3,%d1
    move.w  #0x2700,%sr
    move.w  %d2,\ctrl
    move.w  %d1,\ctrl
    move.w  \data,%d0
    move.w  \sr,%sr
    lsr.w   %d3,%d0
    and.w   #15,%d0
    .endm

    .macro LATLOOP pa, pb, first, bfirst, usea, useb, next, loop
\loop:
    moveq   #7,%d0
    and.w   %d7,%d0
    bne.s   \loop\()n
    lea     -256(%a3),%a3
    lea     -256(%a4),%a4
\loop\()n:
    lea     32(%a3),%a3
    lea     32(%a4),%a4
    move.w  (%a1)+,%d5
    bmi   \first
    move.w  (%a2)+,%d4
    bmi     \bfirst
    subq.l  #2,%a2
\first:
    \pa
    bne     \usea
    move.w  (%a2)+,%d4
    \pb
    bne   \useb
    move.b  %d6,(%a0)+
    dbra    %d7,\loop
    bra     \next
\bfirst:
    \pb
    bne   \useb
    \pa
    bne   \usea\()2
    move.b  %d6,(%a0)+
    dbra    %d7,\loop
    bra     \next
\usea:
    addq.l  #2,%a2
\usea\()2:
    move.w  %d5,%d4
\useb:
    lsr.w   #8,%d4
    and.b   #0xe0,%d4
    or.b    %d0,%d4
    move.b  %d4,(%a0)+
    dbra    %d7,\loop
\next:
    .endm

    .globl mos_latmix
    .align 2
mos_latmix:
    movem.l %d2-%d7/%a2-%a6,-(%sp)
    movem.l 48(%sp),%a0-%a4
    move.l  68(%sp),%d6
    lea     0xC00004,%a5
    lea     0xC00000,%a6
    move.w  %sr,-(%sp)
    moveq   #32,%d7
    .macro VPA
    PIX     %a3, %d5, (%a5), (%a6), (%sp)
    .endm
    .macro VPB
    PIX     %a4, %d4, (%a5), (%a6), (%sp)
    .endm
    LATLOOP VPA, VPB, .Lma, .Lmb, .LmuseA, .LmuseB, .Lmdone, .Lmloop
    addq.l  #2,%sp
    movem.l (%sp)+,%d2-%d7/%a2-%a6
    rts

    .globl mos_words
    .align 2
mos_words:
    move.l  %a2,-(%sp)
    movem.l 8(%sp),%a0-%a2
    move.w  22(%sp),%d1
    subq.w  #1,%d1
1:  moveq   #0,%d0
    move.b  (%a1)+,%d0
    add.w   %d0,%d0
    move.w  0(%a2,%d0.w),(%a0)+
    dbra    %d1,1b
    movea.l (%sp)+,%a2
    rts

    .globl mos_gridrow
    .align 2
mos_gridrow:
    movem.l %d2-%d4/%a2-%a3,-(%sp)
    movem.l 24(%sp),%a0-%a2
    move.w  38(%sp),%d4
    lea     2048(%a0),%a3
    moveq   #0,%d3
    .rept 16
    movem.w (%a2)+,%d0-%d1
    move.w  0(%a1,%d0.w),(%a0)+
    move.w  0(%a1,%d1.w),(%a0)+
    move.l  %d3,(%a3)+
    .endr
    lea     -64(%a0),%a0
    lea     -64(%a3),%a3
    bra.s   2f
1:  movem.w (%a2)+,%d0-%d2
    add.w   0(%a1,%d1.w),%d2
    move.w  0(%a0,%d0.w),%d3
    and.w   #0x8000,%d3
    or.w    %d3,%d2
    move.w  %d2,0(%a3,%d0.w)
2:  dbra    %d4,1b
    movem.l (%sp)+,%d2-%d4/%a2-%a3
    rts

    .macro PIXR p, q
    move.w  \q,%d1
    and.w   #0x7ff,%d1
    moveq   #0,%d2
    move.b  0(%a5,%d1.w),%d2
    cmp.b   #0xff,%d2
    beq.s   6f
    move.w  \q,%d1
    and.w   #0x1800,%d1
    beq.s   5f
    lsr.w   #8,%d1
5:  lsl.w   #5,%d2
    add.w   4(\p,%d1.w),%d2
    move.w  6(\p,%d1.w),%d3
    move.b  0(%a6,%d2.w),%d0
    lsr.b   %d3,%d0
    and.w   #15,%d0
    bra.s   7f
6:  PIX     \p, \q, 0xC00004, 0xC00000, (%sp)
7:
    .endm

    .globl mos_latmix_ram
    .align 2
mos_latmix_ram:
    movem.l %d2-%d7/%a2-%a6,-(%sp)
    movem.l 48(%sp),%a0-%a4
    move.l  68(%sp),%d6
    movem.l 72(%sp),%a5-%a6
    move.w  %sr,-(%sp)
    moveq   #32,%d7
    .macro RPA
    PIXR    %a3, %d5
    .endm
    .macro RPB
    PIXR    %a4, %d4
    .endm
    LATLOOP RPA, RPB, .Lra, .Lrb, .LruseA, .LruseB, .Lrdone, .Lrloop
    addq.l  #2,%sp
    movem.l (%sp)+,%d2-%d7/%a2-%a6
    rts

    .globl mos_pixelate
    .align 2
mos_pixelate:
    movem.l %d2-%d4/%a2,-(%sp)
    movea.l 20(%sp),%a0
    movea.l 24(%sp),%a1
    move.l  28(%sp),%d4
    subq.w  #1,%d4
    bmi     9f
    cmpi.w  #2,34(%sp)
    bne     4f
    move.l  #0xf0f0f0f0,%d2
1:  .rept 4
    move.l  (%a1),%d0
    addq.l  #8,%a1
    and.l   %d2,%d0
    move.l  %d0,%d1
    lsr.l   #4,%d1
    or.l    %d1,%d0
    move.l  %d0,(%a0)+
    move.l  %d0,(%a0)+
    .endr
    dbra    %d4,1b
    bra     9f
4:  lea     mos_rep16,%a2
5:  .rept 2
    move.w  (%a1),%d0
    lsr.w   #8,%d0
    lsr.w   #3,%d0
    and.w   #0x1e,%d0
    move.w  0(%a2,%d0.w),%d3
    swap    %d3
    move.w  2(%a1),%d0
    lsr.w   #8,%d0
    lsr.w   #3,%d0
    and.w   #0x1e,%d0
    move.w  0(%a2,%d0.w),%d3
    lea     16(%a1),%a1
    move.l  %d3,(%a0)+
    move.l  %d3,(%a0)+
    move.l  %d3,(%a0)+
    move.l  %d3,(%a0)+
    .endr
    dbra    %d4,5b
9:  movem.l (%sp)+,%d2-%d4/%a2
    rts

    .globl mos_pixcol
    .align 2
mos_pixcol:
    movem.l %d2-%d3/%a2,-(%sp)
    movem.l 16(%sp),%a0-%a1
    move.w  26(%sp),%d0
    add.w   %d0,%d0
    subq.w  #1,%d0
    move.w  30(%sp),%d1
    subq.w  #2,%d1
    bmi.s   8f
    bne.s   4f
    move.l  #0xf0f0f0f0,%d3
1:  move.l  (%a1)+,%d1
    move.w  (%a1)+,%d1
    addq.l  #2,%a1
    and.l   %d3,%d1
    move.l  %d1,%d2
    lsr.l   #4,%d2
    or.l    %d2,%d1
    move.l  %d1,%d2
    swap    %d1
    move.w  %d1,(%a0)+
    move.w  %d1,(%a0)+
    move.w  %d2,(%a0)+
    move.w  %d2,(%a0)+
    dbra    %d0,1b
    bra.s   9f
4:  lea     mos_rep32(%pc),%a2
5:  moveq   #0,%d1
    move.b  (%a1),%d1
    addq.l  #8,%a1
    lsr.b   #4,%d1
    add.w   %d1,%d1
    add.w   %d1,%d1
    move.l  0(%a2,%d1.w),%d1
    move.l  %d1,(%a0)+
    move.l  %d1,(%a0)+
    dbra    %d0,5b
    bra.s   9f
8:  move.l  (%a1)+,(%a0)+
    move.l  (%a1)+,(%a0)+
    dbra    %d0,8b
9:  movem.l (%sp)+,%d2-%d3/%a2
    rts

    .globl mos_visrow
    .align 2
mos_visrow:
    movem.l %d2-%d7/%a2-%a6,-(%sp)
    movea.l 48(%sp),%a0
    movea.l 52(%sp),%a1
    movea.l 56(%sp),%a2
    move.w  62(%sp),%d5
    movea.l fmt_pool,%a6
    movea.l (%a2),%a3
    movea.l 4(%a2),%a4
    movea.l 8(%a2),%a5
    move.w  12(%a2),%d3
    move.w  14(%a2),%d4
    move.w  16(%a2),%d6
    moveq   #16,%d7
1:  move.w  %d4,%d0
    add.w   %d3,%d0
    moveq   #0,%d1
    move.b  0(%a3,%d0.w),%d1
    move.w  %d0,%d2
    lsr.w   #3,%d2
    move.b  0(%a4,%d2.w),%d2
    and.w   #7,%d0
    btst    %d0,%d2
    beq.s   2f
    bset    #8,%d1
2:  tst.b   0(%a1,%d1.w)
    bne.s   4f
    st      0(%a1,%d1.w)
    moveq   #0,%d0
    move.w  %d1,%d0
    lsr.w   #4,%d0
    add.w   %d0,%d0
    move.w  0(%a5,%d0.w),%d0
    and.w   #15,%d1
    add.w   %d1,%d1
    add.w   %d1,%d0
    movea.l fmt_ids,%a2
    move.w  0(%a2,%d0.l),%d0
    bclr    #0,%d0
    lea     0(%a6,%d0.l),%a2
    .rept 4
    move.w  (%a2)+,%d0
    and.w   #0x7ff,%d0
    cmp.w   %d5,%d0
    bcc.s   3f
    move.w  %d0,%d1
    lsr.w   #3,%d1
    bset    %d0,0(%a0,%d1.w)
3:
    .endr
4:  addq.w  #1,%d4
    and.w   %d6,%d4
    dbra    %d7,1b
    movem.l (%sp)+,%d2-%d7/%a2-%a6
    rts

    .align 2
mos_rep32:
    .long   0x00000000,0x11111111,0x22222222,0x33333333,0x44444444,0x55555555,0x66666666,0x77777777
    .long   0x88888888,0x99999999,0xaaaaaaaa,0xbbbbbbbb,0xcccccccc,0xdddddddd,0xeeeeeeee,0xffffffff
    .align 2
mos_rep16:
    .word   0x0000,0x1111,0x2222,0x3333,0x4444,0x5555,0x6666,0x7777
    .word   0x8888,0x9999,0xaaaa,0xbbbb,0xcccc,0xdddd,0xeeee,0xffff
