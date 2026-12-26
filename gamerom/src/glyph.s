    .text

    .equ    TXT_ROW_B, 896

.macro CELL tb, sb, disp
    moveq   #0,%d0
    move.b  \tb(%sp),%d0
    moveq   #0,%d1
    move.b  \sb(%sp),%d1
    move.b  %d0,%d2
    or.b    %d1,%d2
    beq     9f
    move.b  %d0,%d2
    not.b   %d2
    and.b   %d2,%d1
    add.w   %d0,%d0
    add.w   %d0,%d0
    move.l  0(%a2,%d0.w),%d0
    move.l  %a3,%d3
    tst.b   %d1
    bne     5f
    and.l   %d0,%d3
    not.l   %d0
    and.l   %d0,\disp(%a0)
    or.l    %d3,\disp(%a0)
    bra     9f
5:  add.w   %d1,%d1
    add.w   %d1,%d1
    move.l  0(%a2,%d1.w),%d1
    move.l  \disp(%a0),%d2
    move.l  %d2,%d4
    eor.l   %d3,%d4
    move.l  %d4,%d5
    andi.l  #0x77777777,%d5
    addi.l  #0x77777777,%d5
    or.l    %d4,%d5
    ori.l   #0x77777777,%d5
    not.l   %d5
    andi.l  #0x88888888,%d5
    move.l  %d5,%d4
    lsr.l   #3,%d4
    neg.l   %d4
    add.l   %d5,%d4
    or.l    %d5,%d4
    not.l   %d4
    and.l   %d4,%d1
    and.l   %d0,%d3
    or.l    %d1,%d0
    not.l   %d0
    and.l   %d0,%d2
    or.l    %d3,%d2
    move.l  %a4,%d0
    and.l   %d1,%d0
    or.l    %d0,%d2
    move.l  %d2,\disp(%a0)
9:
.endm

    .globl glyph_rows
    .align 2
glyph_rows:
    movem.l %d2-%d7/%a2-%a6,-(%sp)
    move.l  48(%sp),%a0
    move.l  52(%sp),%a1
    move.l  56(%sp),%d7
    subq.w  #1,%d7
    move.l  60(%sp),%d6
    move.l  64(%sp),%a6
    move.l  68(%sp),%a3
    move.l  72(%sp),%a4
    lea     ft_nib,%a2
    lea     22(%a1),%a5
    subq.l  #8,%sp
    clr.l   (%sp)
gr_row:
    move.l  (%sp),%d4
    lsr.l   #1,%d4
    move.l  %d4,4(%sp)
    moveq   #0,%d3
    cmpa.l  %a5,%a1
    bcc     1f
    move.b  1(%a1),%d3
    lsl.w   #8,%d3
    move.b  (%a1),%d3
    addq.l  #2,%a1
    move.w  %a6,%d0
    lsl.l   %d0,%d3
1:  move.l  %d3,(%sp)
    or.l    %d3,%d4
    beq     gr_next
    CELL    1, 5, 0
    CELL    2, 6, 32
    CELL    3, 7, 64
gr_next:
    addq.l  #4,%a0
    subq.w  #1,%d6
    bne     2f
    moveq   #8,%d6
    lea     TXT_ROW_B-32(%a0),%a0
2:  dbra    %d7,gr_row
    addq.l  #8,%sp
    movem.l (%sp)+,%d2-%d7/%a2-%a6
    rts

    .globl ft_letter_tile
    .align 2
ft_letter_tile:
    movem.l %d2-%d4/%a2,-(%sp)
    move.l  20(%sp),%a0
    move.l  24(%sp),%a1
    lea     0xC00000,%a2
    moveq   #7,%d3
1:  moveq   #0,%d0
    move.b  (%a0)+,%d0
    moveq   #0,%d1
    move.b  (%a0)+,%d1
    move.w  %d0,%d2
    andi.w  #0xf0,%d2
    move.w  %d1,%d4
    lsr.w   #4,%d4
    or.w    %d4,%d2
    add.w   %d2,%d2
    move.w  0(%a1,%d2.w),(%a2)
    lsl.w   #4,%d0
    andi.w  #0xf0,%d0
    andi.w  #0x0f,%d1
    or.w    %d1,%d0
    add.w   %d0,%d0
    move.w  0(%a1,%d0.w),(%a2)
    dbra    %d3,1b
    movem.l (%sp)+,%d2-%d4/%a2
    rts

    .globl ft_rows
    .align 2
ft_rows:
    movem.l %d2-%d7/%a2,-(%sp)
    movem.l 32(%sp),%a0-%a1
    move.l  40(%sp),%d7
    movem.l 44(%sp),%d4-%d6
    lea     ft_nib,%a2
    subq.w  #1,%d7
1:  moveq   #0,%d0
    move.b  (%a1)+,%d0
    moveq   #0,%d1
    move.b  (%a1)+,%d1
    move.w  %d0,%d2
    or.w    %d1,%d2
    beq     2f
    add.w   %d0,%d0
    add.w   %d0,%d0
    move.l  0(%a2,%d0.w),%d0
    add.w   %d1,%d1
    add.w   %d1,%d1
    move.l  0(%a2,%d1.w),%d1
    move.l  %d0,%d2
    and.l   %d1,%d2
    eor.l   %d2,%d0
    eor.l   %d2,%d1
    move.l  %d0,%d3
    or.l    %d1,%d3
    or.l    %d2,%d3
    not.l   %d3
    and.l   (%a0),%d3
    and.l   %d4,%d2
    or.l    %d2,%d3
    and.l   %d5,%d0
    or.l    %d0,%d3
    and.l   %d6,%d1
    or.l    %d1,%d3
    move.l  %d3,(%a0)
2:  addq.l  #4,%a0
    dbra    %d7,1b
    movem.l (%sp)+,%d2-%d7/%a2
    rts

    .globl ft_scan
    .align 2
ft_scan:
    movem.l %d2-%d4/%a2-%a3,-(%sp)
    movem.l 24(%sp),%a0-%a3
    move.l  40(%sp),%d2
    move.l  44(%sp),%d3
    move.w  %a0,%d0
    btst    #0,%d0
    bne     3f
1:  cmpi.w  #4,%d3
    bcs     3f
    move.l  (%a0),%d0
    andi.l  #0x01010101,%d0
    bne     3f
    addq.l  #4,%a0
    lea     16(%a1),%a1
    addq.l  #8,%a2
    subq.w  #4,%d3
    bra     1b
3:  tst.w   %d3
    beq     9f
    bclr    #0,(%a0)+
    beq     4f
    move.l  (%a1),%d0
    eor.l   %d2,%d0
    moveq   #0,%d1
    move.w  (%a2),%d1
    add.l   %d1,%d1
    add.l   %d1,%d1
    cmp.l   0(%a3,%d1.l),%d0
    bne     9f
4:  addq.l  #4,%a1
    addq.l  #2,%a2
    subq.w  #1,%d3
    move.w  %a0,%d0
    btst    #0,%d0
    bne     3b
    bra     1b
9:  move.l  44(%sp),%d0
    sub.w   %d3,%d0
    movem.l (%sp)+,%d2-%d4/%a2-%a3
    rts

    .globl ft_letters
    .align 2
ft_letters:
    movem.l %d2-%d7/%a2-%a6,-(%sp)
    move.l  48(%sp),%a0
    move.l  52(%sp),%d7
    move.l  56(%sp),%a1
    move.l  60(%sp),%a2
    move.l  64(%sp),%d6
    move.l  72(%sp),%d3
    move.l  76(%sp),%d0
    lea     0(%a2,%d0.l),%a6
    add.l   %d0,%d0
    add.l   %d0,%d0
    lea     0(%a1,%d0.l),%a3
    moveq   #8,%d4
    sub.w   %d3,%d4
    add.w   %d4,%d4
    lea     ui_small_font-0x200,%a4
    moveq   #0,%d5
fl_next:
    subq.l  #1,%d7
    bmi     fl_done
    moveq   #0,%d0
    move.b  (%a0)+,%d0
    beq     fl_done
    cmpi.w  #0x20,%d0
    bcs     fl_next
    cmpi.w  #0x7f,%d0
    beq     fl_adv
    cmpi.w  #0xff,%d0
    beq     fl_adv
    tst.w   %d6
    ble     fl_adv
    move.w  %d0,%d1
    subi.w  #0xf0,%d1
    cmpi.w  #4,%d1
    bcs     fl_icon
    move.w  %d0,%d1
    lsl.w   #4,%d1
    lea     0(%a4,%d1.w),%a5
fl_glyph:
    subi.w  #0x20,%d0
    lsl.w   #8,%d0
    or.w    70(%sp),%d0
    tst.w   %d3
    bne     fl_split
    btst    #0,83(%sp)
    beq     fl_adv
    moveq   #15,%d1
1:  tst.b   (%a5)+
    dbne    %d1,1b
    beq     fl_adv
    move.w  %d0,(%a1)
    clr.w   2(%a1)
    ori.b   #1,(%a2)
fl_adv:
    addq.l  #4,%a1
    addq.l  #4,%a3
    addq.l  #1,%a2
    addq.l  #1,%a6
    subq.w  #1,%d6
    addq.w  #1,%d5
    bra     fl_next
fl_split:
    move.l  %a5,%d2
    btst    #0,83(%sp)
    beq     3f
    move.w  %d4,%d1
    subq.w  #1,%d1
2:  tst.b   (%a5)+
    dbne    %d1,2b
    beq     3f
    move.w  %d3,%d1
    add.w   %d1,%d1
    addq.w  #1,%d1
    or.w    %d0,%d1
    move.w  %d1,2(%a1)
    ori.b   #1,(%a2)
3:  btst    #1,83(%sp)
    beq     fl_adv
    move.l  %d2,%a5
    adda.w  %d4,%a5
    move.w  %d3,%d1
    add.w   %d1,%d1
    subq.w  #1,%d1
4:  tst.b   (%a5)+
    dbne    %d1,4b
    beq     fl_adv
    or.w    %d4,%d0
    move.w  %d0,(%a3)
    ori.b   #1,(%a6)
    bra     fl_adv
fl_icon:
    lsl.w   #4,%d1
    lea     small_icon,%a5
    adda.w  %d1,%a5
    bra     fl_glyph
fl_done:
    move.l  %d5,%d0
    movem.l (%sp)+,%d2-%d7/%a2-%a6
    rts

    .globl sl_note
    .align 2
sl_note:
    movem.l %d2-%d3/%a2,-(%sp)
    movem.l 16(%sp),%a0-%a1
    move.l  24(%sp),%d3
    bra     3f
1:  move.w  (%a1),%d0
    subi.w  #0x80-32,%d0
    cmpi.w  #152+32,%d0
    bcc     2f
    moveq   #0,%d1
    move.b  2(%a1),%d1
    moveq   #3,%d2
    and.w   %d1,%d2
    lsl.w   #3,%d2
    add.w   %d0,%d2
    addq.w  #7,%d2
    lsr.w   #3,%d2
    lsr.w   #3,%d0
    sub.w   %d0,%d2
    add.w   %d0,%d0
    lea     0(%a0,%d0.w),%a2
    lsr.w   #2,%d1
    addi.w  #0x101,%d1
4:  add.w   %d1,(%a2)+
    dbra    %d2,4b
2:  addq.l  #8,%a1
3:  dbra    %d3,1b
    movem.l (%sp)+,%d2-%d3/%a2
    rts

    .globl pal_flash_run
    .align 2
pal_flash_run:
    movem.l %d2-%d4/%a2-%a3,-(%sp)
    movem.l 24(%sp),%a0-%a3
    move.l  40(%sp),%d4
    subq.w  #1,%d4
1:  move.w  (%a0)+,%d0
    move.w  %d0,(%a1)+
    moveq   #0x0e,%d1
    and.w   %d0,%d1
    move.w  0(%a3,%d1.w),%d2
    lsr.w   #4,%d0
    moveq   #0x0e,%d1
    and.w   %d0,%d1
    or.w    16(%a3,%d1.w),%d2
    lsr.w   #4,%d0
    andi.w  #0x0e,%d0
    or.w    32(%a3,%d0.w),%d2
    move.w  %d2,(%a2)+
    dbra    %d4,1b
    movem.l (%sp)+,%d2-%d4/%a2-%a3
    rts

    .globl fade_run
    .align 2
fade_run:
    movem.l %d2-%d7/%a2-%a4,-(%sp)
    movem.l 40(%sp),%a0-%a1
    move.w  50(%sp),%d7
    move.w  54(%sp),%d0
    lea     fade_low,%a3
    move.w  %d0,%d1
    lsl.w   #3,%d1
    adda.w  %d1,%a3
    subq.w  #1,%d0
    mulu.w  #192,%d0
    lea     fade_lut,%a2
    adda.w  %d0,%a2
    moveq   #7,%d6
    subq.w  #1,%d7
1:  move.w  (%a0)+,%d0
    beq.s   2f
    lsr.w   #1,%d0
    move.w  %d0,%d1
    and.w   %d6,%d1
    lsr.w   #4,%d0
    move.w  %d0,%d2
    and.w   %d6,%d2
    lsr.w   #4,%d0
    move.w  %d0,%d3
    lsl.w   #3,%d3
    or.w    %d2,%d3
    move.w  %d3,%d4
    add.w   %d3,%d3
    add.w   %d4,%d3
    lea     0(%a2,%d3.w),%a4
    moveq   #0,%d5
    move.b  0(%a3,%d0.w),%d5
    btst    %d1,2(%a4)
    beq.s   3f
    addq.w  #1,%d5
3:  lsl.w   #4,%d5
    add.b   0(%a3,%d2.w),%d5
    btst    %d1,1(%a4)
    beq.s   4f
    addq.w  #1,%d5
4:  lsl.w   #4,%d5
    add.b   0(%a3,%d1.w),%d5
    btst    %d1,(%a4)
    beq.s   5f
    addq.w  #1,%d5
5:  add.w   %d5,%d5
    move.w  %d5,(%a1)+
    dbra    %d7,1b
    movem.l (%sp)+,%d2-%d7/%a2-%a4
    rts
2:  move.w  %d0,(%a1)+
    dbra    %d7,1b
    movem.l (%sp)+,%d2-%d7/%a2-%a4
    rts
