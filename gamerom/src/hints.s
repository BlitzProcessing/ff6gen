    .text

    .set    H_SK,43
    .set    H_REG,84
    .globl hud_hint
    .align 2
hud_hint:
    tst.b   hud_fx_go
    beq.s   6f
    cmp.b   #150,0xC00008
    bcs.s   6f
    cmp.b   #222,0xC00008
    bcc.s   6f
    move.l  #0xC0000000,0xC00004
    move.w  hud_fx_c0,0xC00000
    move.l  hud_fx_win,0xC00000
    move.l  #0xC0100000,0xC00004
    move.l  hud_fx_win+4,0xC00000
    clr.b   hud_fx_go
6:  movem.l %d0-%d2/%a0,-(%sp)
    movea.l hud_p,%a0
    moveq   #0,%d0
    move.b  0xC00008,%d0
    move.b  %d0,%d1
    sub.b   (%a0),%d1
    subq.b  #1,%d1
    bgt.w   hud_late
    addq.b  #1,%d1
    bmi.w   hud_late
    tst.b   hud_off
    bne.w   hud_late
    move.w  #0x8A00,%d1
    move.b  2(%a0),%d1
    sub.b   1(%a0),%d1
    subq.b  #1,%d1
    move.w  %d1,0xC00004
    bsr.s   hud_do
    move.l  %a0,hud_p
    movem.l (%sp)+,%d0-%d2/%a0
    rte

hud_do:
    moveq   #0,%d2
    move.b  H_SK(%a0),%d2
    moveq   #7,%d1
    and.w   %d2,%d1
    beq.s   2f
    add.w   %d1,%d1
    move.l  %a0,-(%sp)
    lea     hud_col-2,%a0
    move.w  0(%a0,%d1.w),%d1
    .set    HC_END,0x7E
    lea     0xC00000,%a0
1:  cmp.b   #HC_END,9(%a0)
    bcs.s   1b
    move.l  hud_cram_cmd,4(%a0)
    move.w  %d1,(%a0)
    movea.l (%sp)+,%a0
2:  lsr.w   #3,%d2
    beq.s   2f
    subq.w  #8,%d2
    move.l  #0x40020010,0xC00004
    move.w  %d2,0xC00000
2:  move.b  H_REG(%a0),%d1
    beq.s   2f
    ext.w   %d1
    lsl.w   #2,%d1
    move.l  %a0,-(%sp)
    lea     hud_regw-4,%a0
    move.l  0(%a0,%d1.w),0xC00004
    movea.l (%sp)+,%a0
2:  addq.l  #1,%a0
    rts

hud_late:
    movem.l %d3-%d4,-(%sp)
    moveq   #0,%d3
    moveq   #0,%d4
    move.b  (%a0),%d3
    move.b  1(%a0),%d4
    sub.w   %d3,%d4
    tst.b   hud_off
    beq.s   1f
    move.w  hud_f,%d3
    move.w  hud_i,%d4
1:  cmp.w   #222,%d0
    bcc.w   9f
    cmp.w   %d3,%d0
    bcs.w   9f
2:  cmp.b   (%a0),%d0
    bcs.s   3f
    bsr.w   hud_do
    bra.s   2b
3:  move.b  0xC00008,%d0
4:  cmp.w   %d3,%d0
    bls.s   5f
    add.w   %d4,%d3
    bra.s   4b
5:  cmp.w   #222,%d3
    bcc.s   6f
    addq.w  #1,%d0
    cmp.w   %d3,%d0
    bcs.s   6f
5:  move.b  0xC00008,%d0
    cmp.w   %d3,%d0
    bls.s   5b
    bra.s   2b
6:  moveq   #0,%d1
    move.b  (%a0),%d1
    cmp.w   #222,%d1
    bcc.s   7f
    cmp.w   %d3,%d1
    bcc.s   7f
6:  move.b  0xC00008,%d0
    cmp.b   (%a0),%d0
    bls.s   6b
    bra.s   2b
7:  sf      hud_off
    cmp.w   %d3,%d1
    beq.s   7f
    st      hud_off
    move.w  %d3,hud_f
    move.w  %d1,%d2
    sub.w   %d3,%d2
    move.w  %d2,hud_i
    bra.s   8f
7:  moveq   #0,%d2
    move.b  1(%a0),%d2
    sub.w   %d1,%d2
8:  move.w  #0x8A00,%d1
    subq.b  #1,%d2
    move.b  %d2,%d1
    move.w  %d1,0xC00004
    move.l  %a0,hud_p
9:  movem.l (%sp)+,%d3-%d4
    movem.l (%sp)+,%d0-%d2/%a0
    rte

    .globl  blue_hint
    .align 2
blue_hint:
    move.l  %a0,-(%sp)
    movea.l blue_p,%a0
    move.l  (%a0)+,0xC00004
    movea.l (%a0),%a0
    move.l  (%a0),0xC00000
    addq.w  #8,blue_p+2
    cmp.b   #146,0xC00008
    bcc.s   1f
    movea.l (%sp)+,%a0
    rte
1:  movea.l (%sp)+,%a0
    movem.l %d0-%d1/%a0,-(%sp)
2:  movea.l hud_p,%a0
    moveq   #0,%d0
    move.b  (%a0),%d0
    sub.b   0xC00008,%d0
    subq.b  #2,%d0
    bcs.s   3f
    or.w    #0x8A00,%d0
    move.w  %d0,0xC00004
    move.l  #blue_last,hintCaller+2
    movem.l (%sp)+,%d0-%d1/%a0
    rte
3:  move.w  #0x8AFF,0xC00004
    moveq   #0,%d0
    move.b  0xC00008,%d0
    move.w  %d0,hud_f
    move.w  #256,hud_i
    st      hud_off
    move.l  #hud_hint,hintCaller+2
    movem.l (%sp)+,%d0-%d1/%a0
    rte
blue_last:
    move.l  #0xC0000000,0xC00004
    move.l  fx_tab+64,0xC00000
blue_out:
    movem.l %d0/%a0,-(%sp)
    movea.l hud_p,%a0
    move.w  #0x8A00,%d0
    move.b  1(%a0),%d0
    sub.b   (%a0),%d0
    subq.b  #1,%d0
    move.w  %d0,0xC00004
    move.l  #hud_hint,hintCaller+2
    movem.l (%sp)+,%d0/%a0
    rte

    .globl  blue_sync
blue_sync:
    subq.b  #1,blue_k
    bmi.s   1f
    bne.s   2f
    move.w  #0x8A03,0xC00004
    move.l  #blue_line,hintCaller+2
2:  rte
1:  move.b  #3,blue_k
    move.l  %a0,-(%sp)
    movea.l blue_p,%a0
    move.l  #0xC0000000,0xC00004
    move.w  (%a0)+,0xC00000
    move.l  %a0,blue_p
    movea.l (%sp)+,%a0
    rte
blue_line:
    move.l  %a0,-(%sp)
    movea.l blue_p,%a0
    move.l  #0xC0000000,0xC00004
    move.w  (%a0),0xC00000
    move.l  %d0,-(%sp)
    moveq   #0,%d0
    move.b  0xC00008,%d0
    cmp.b   #142,%d0
    bcc.s   1f
    add.w   blue_o,%d0
    lsr.w   #2,%d0
    add.w   %d0,%d0
    lea     fx_tab,%a0
    adda.w  %d0,%a0
    move.l  %a0,blue_p
    move.l  (%sp)+,%d0
    movea.l (%sp)+,%a0
    rte
1:  addq.l  #2,%a0
    move.l  %a0,blue_p
    movea.l hud_p,%a0
    move.l  %d1,-(%sp)
    moveq   #0,%d1
    move.b  (%a0),%d1
    sub.w   %d0,%d1
    subq.w  #5,%d1
    bcs.s   3f
    or.w    #0x8A00,%d1
    move.w  %d1,0xC00004
    move.l  #blue_end,hintCaller+2
    movem.l (%sp)+,%d1
    movem.l (%sp)+,%d0
    movea.l (%sp)+,%a0
    rte
3:  move.w  #0x8AFF,0xC00004
    move.w  %d0,hud_f
    move.w  #256,hud_i
    st      hud_off
    move.l  #hud_hint,hintCaller+2
    movem.l (%sp)+,%d1
    movem.l (%sp)+,%d0
    movea.l (%sp)+,%a0
    rte
blue_end:
    move.l  %a0,-(%sp)
    movea.l blue_p,%a0
    move.l  #0xC0000000,0xC00004
    move.w  (%a0),0xC00000
    movea.l (%sp)+,%a0
    bra.w   blue_out

    .macro  BLUE_8 part
    .irp    k,0,1,2,3,4,5,6,7
    .long   0xC0000000+\k*0x40000
    .long   fx_tab+\part*32+\k*4
    .endr
    .endm
    .section .rodata
    .globl  blue_seq
    .globl  blue_wide
    .balign 2048
blue_seq:
    .rept   5
    BLUE_8  0
    BLUE_8  1
    BLUE_8  0
    BLUE_8  2
    .endr
    BLUE_8  0
    BLUE_8  1
    BLUE_8  0
    .balign 2048
blue_wide:
    .irp    part,2,2,2,0,0,0,0,1,1,1,1,1,0,0,0,0,2,2,2
    BLUE_8  \part
    .endr
    .text

    .globl fw_hint
    .align 2
fw_hint:
    move.l  #0x40000010,0xC00004
    move.w  fw_next,0xC00000
    move.l  %a0,-(%sp)
    move.l  %d0,-(%sp)
    moveq   #0,%d0
    move.b  0xC00008,%d0
    move.l  fw_p,%a0
    move.b  0(%a0,%d0.w),%d0
    ext.w   %d0
    add.w   fw_base,%d0
    move.w  %d0,fw_next
    move.l  (%sp)+,%d0
    move.l  (%sp)+,%a0
    rte

    .globl fw_hint_win
    .align 2
fw_hint_win:
    move.l  #0x40000010,0xC00004
    move.w  fw_next,0xC00000
    movem.l %d0-%d1/%a0,-(%sp)
    moveq   #0,%d0
    move.b  fw_shn,%d0
    beq.s   1f
    move.l  hud_cram_cmd,0xC00004
    add.w   %d0,%d0
    lea     hud_col-2,%a0
    move.w  0(%a0,%d0.w),0xC00000
    subq.b  #1,fw_left
    bne.s   3f
    move.l  #fw_hint,hintCaller+2
3:  moveq   #0,%d0
1:  move.b  0xC00008,%d0
    move.l  fw_p,%a0
    move.b  0(%a0,%d0.w),%d1
    ext.w   %d1
    add.w   fw_base,%d1
    move.w  %d1,fw_next
    subq.b  #1,%d0
    or.b    #1,%d0
    addq.b  #3,%d0
    lsr.w   #3,%d0
    lea     fw_sh,%a0
    move.b  0(%a0,%d0.w),%d0
    cmp.b   fw_shc,%d0
    beq.s   2f
    move.b  %d0,fw_shc
    move.b  %d0,fw_shn
    movem.l (%sp)+,%d0-%d1/%a0
    rte
2:  clr.b   fw_shn
    movem.l (%sp)+,%d0-%d1/%a0
    rte
    .globl fw_seq
fw_seq:
    .byte   1,2,2,1,1,0,0,-1,-1,-2,-2,-1,-1,0,0,1
    .byte   1,2,2,1,1,0,0,-1,-1,-2,-2,-1,-1,0,0,1
    .byte   1,2,2,1,1,0,0,-1,-1,-2,-2,-1,-1,0,0,1
    .byte   1,2,2,1,1,0,0,-1,-1,-2,-2,-1,-1,0,0,1
    .byte   1,2,2,1,1,0,0,-1,-1,-2,-2,-1,-1,0,0,1
    .byte   1,2,2,1,1,0,0,-1,-1,-2,-2,-1,-1,0,0,1
    .byte   1,2,2,1,1,0,0,-1,-1,-2,-2,-1,-1,0,0,1
    .byte   1,2,2,1,1,0,0,-1,-1,-2,-2,-1,-1,0,0,1
    .byte   1,2,2,1,1,0,0,-1,-1,-2,-2,-1,-1,0,0,1
    .byte   1,2,2,1,1,0,0,-1,-1,-2,-2,-1,-1,0,0,1
    .byte   1,2,2,1,1,0,0,-1,-1,-2,-2,-1,-1,0,0,1
    .byte   1,2,2,1,1,0,0,-1,-1,-2,-2,-1,-1,0,0,1
    .byte   1,2,2,1,1,0,0,-1,-1,-2,-2,-1,-1,0,0,1
    .byte   1,2,2,1,1,0,0,-1,-1,-2,-2,-1,-1,0,0,1
    .byte   1,2,2,1,1,0,0,-1,-1,-2,-2,-1,-1,0,0,1
    .byte   1,2,2,1,1,0,0,-1,-1,-2,-2,-1,-1,0,0,1
    .byte   1,2,2,1,1,0,0,-1,-1,-2,-2,-1,-1,0,0,1
    .byte   2,2,2,1,1,-1,-1,-2,-2,-2,-2,-1,-1,1,1,2
    .byte   2,2,2,1,1,-1,-1,-2,-2,-2,-2,-1,-1,1,1,2
    .byte   2,2,2,1,1,-1,-1,-2,-2,-2,-2,-1,-1,1,1,2
    .byte   2,2,2,1,1,-1,-1,-2,-2,-2,-2,-1,-1,1,1,2
    .byte   2,2,2,1,1,-1,-1,-2,-2,-2,-2,-1,-1,1,1,2
    .byte   2,2,2,1,1,-1,-1,-2,-2,-2,-2,-1,-1,1,1,2
    .byte   2,2,2,1,1,-1,-1,-2,-2,-2,-2,-1,-1,1,1,2
    .byte   2,2,2,1,1,-1,-1,-2,-2,-2,-2,-1,-1,1,1,2
    .byte   2,2,2,1,1,-1,-1,-2,-2,-2,-2,-1,-1,1,1,2
    .byte   2,2,2,1,1,-1,-1,-2,-2,-2,-2,-1,-1,1,1,2
    .byte   2,2,2,1,1,-1,-1,-2,-2,-2,-2,-1,-1,1,1,2
    .byte   2,2,2,1,1,-1,-1,-2,-2,-2,-2,-1,-1,1,1,2
    .byte   2,2,2,1,1,-1,-1,-2,-2,-2,-2,-1,-1,1,1,2
    .byte   2,2,2,1,1,-1,-1,-2,-2,-2,-2,-1,-1,1,1,2
    .byte   2,2,2,1,1,-1,-1,-2,-2,-2,-2,-1,-1,1,1,2
    .byte   2,2,2,1,1,-1,-1,-2,-2,-2,-2,-1,-1,1,1,2
    .byte   2,2,2,1,1,-1,-1,-2,-2,-2,-2,-1,-1,1,1,2
    .align 2

    .globl logo_hint
    .align 2
logo_hint:
    movem.l %d0-%d1,-(%sp)
    moveq   #0,%d0
    move.b  0xC00008,%d0
    addq.w  #1,%d0
    cmp.w   h_top,%d0
    blo.s   1f
    cmp.w   h_bot,%d0
    bhs.s   1f
    move.w  %d0,%d1
    sub.w   h_top,%d1
    mulu.w  h_step,%d1
    lsr.l   #8,%d1
    add.w   #63,%d1
    sub.w   %d0,%d1
    bra.s   2f
1:  move.w  #240                    ,%d1
    sub.w   %d0,%d1
2:  move.l  #0x40000010,0xC00004
    move.w  %d1,0xC00000
    movem.l (%sp)+,%d0-%d1
    rte

    .globl lst_hint
    .align 2
lst_hint:
    move.l  #0x40000010,0xC00004
    move.w  lst_hv,0xC00000
    addq.w  #4,lst_hv
    subq.b  #1,lst_hn
    beq.s   1f
    move.w  #0x8A0B,0xC00004
    rte
1:  move.w  #0x8AFF,0xC00004
    rte

    .globl trench_hint
    .globl trench_hint_first
    .align 2
trench_hint:
    cmp.b   #224,0xC00008
    bcc.s   1f
    move.l  %a0,-(%sp)
    movea.l trench_hp,%a0
    move.l  #0x40000010,0xC00004
    move.w  (%a0)+,0xC00000
    move.l  %a0,trench_hp
    movea.l (%sp)+,%a0
    rte
1:  move.l  #0x40000010,0xC00004
    move.w  #176,0xC00000
    move.w  #0x8A00+38,0xC00004
    move.l  #trench_hint_first,hintCaller+2
    rte
trench_hint_first:
    move.w  #0x8A00,0xC00004
    move.l  trench_vs,trench_hp
    move.l  #trench_hint,hintCaller+2
    rte
