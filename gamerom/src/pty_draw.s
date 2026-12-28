    .equ P_CH, 0
    .equ P_DX, 8
    .equ P_DY, 10
    .equ P_GONE, 14
    .equ P_HIT, 15
    .equ P_SLOT, 45
    .equ P_ROWWALK, 48
    .equ P_SIZE, 50

    .equ E_CONDEMN, 28
    .equ E_SIZE, 88
    .equ E_MAXHP, -8

    .equ H_HP, 10
    .equ H_SIZE, 38

    .equ B_POSX, 6
    .equ B_POSY, 8
    .equ B_OFFX, 10
    .equ B_OFFY, 12
    .equ B_ANIMX, 14
    .equ B_JUMP, 16
    .equ B_FRAME, 22
    .equ B_ACTION, 23
    .equ B_COUNTER, 24
    .equ B_DOUBLE, 25
    .equ B_HIDDEN, 26
    .equ B_MTANIM, 28
    .equ B_SIZE, 30

    .equ O_SPR, 1
    .equ O_FRAME, 17
    .equ O_GFX, 20
    .equ O_ATOP, 25
    .equ O_MDPAL, 49
    .equ O_SIZE, 50

    .equ C_BC, 0
    .equ C_ST, 4
    .equ C_MASK, 8
    .equ C_CUR, 12
    .equ C_RIGHT, 13
    .equ C_TURN, 14
    .equ C_ACT, 15
    .equ C_SHADOW, 16
    .equ C_RES, 18

    .equ K_T, 2
    .equ K_X, 4
    .equ K_Y, 6
    .equ K_POSE, 8
    .equ K_PAL, 10
    .equ K_APAL, 11
    .equ K_CNT, 12
    .equ K_SPR, 14
    .equ K_SIZE, 62

    .equ VEH_MAGITEK, 2

    .text
    .globl pty_plain
    .align 2
pty_plain:
    movem.l %d2-%d7/%a2-%a5,-(%sp)
    move.l  44(%sp),%a0
    move.l  48(%sp),%d2
    move.l  52(%sp),%d3
    move.w  %d2,%d0
    mulu.w  #P_SIZE,%d0
    lea     pty,%a1
    adda.w  %d0,%a1
    tst.w   P_GONE(%a1)
    bne     slow
    tst.b   P_ROWWALK(%a1)
    bne     slow
    move.w  %d2,%d0
    mulu.w  #E_SIZE,%d0
    move.l  C_ST(%a0),%a2
    adda.w  %d0,%a2
    move.l  (%a2),%d0
    and.l   C_MASK(%a0),%d0
    bne     slow
    tst.b   E_CONDEMN(%a2)
    bne     slow
    moveq   #0,%d5
    move.w  E_MAXHP(%a2),%d5
    moveq   #0,%d7
    move.b  (%a1),%d7
    cmpi.w  #16,%d7
    bcc     slow
    moveq   #0,%d0
    move.b  P_SLOT(%a1),%d0
    mulu.w  #B_SIZE,%d0
    move.l  (%a0),%a2
    adda.w  %d0,%a2
    tst.b   B_HIDDEN(%a2)
    bne     slow
    tst.w   B_MTANIM(%a2)
    bne     slow
    move.w  %d7,%d0
    mulu.w  #H_SIZE,%d0
    lea     chars,%a3
    adda.w  %d0,%a3
    moveq   #0,%d1
    move.w  H_HP(%a3),%d1
    beq     slow
    lsl.l   #3,%d1
    move.w  %d7,%d0
    mulu.w  #O_SIZE,%d0
    lea     obj,%a3
    adda.w  %d0,%a3
    move.w  %d2,%d0
    mulu.w  #K_SIZE,%d0
    lea     put_c,%a5
    adda.w  %d0,%a5
    moveq   #7,%d4
    moveq   #0x60,%d0
    and.b   O_SPR(%a3),%d0
    cmpi.b  #0x40,%d0
    bne     2f
    cmpi.b  #VEH_MAGITEK,magitek_loaded
    bne     slow
    btst    #0,veh_stale
    bne     slow
    move.b  armor_pal,%d0
    cmp.b   K_APAL(%a5),%d0
    bne     slow
    cmpi.b  #6,K_CNT(%a5)
    bne     slow
    moveq   #2,%d6
    bra     30f
2:  cmpi.b  #-1,K_APAL(%a5)
    bne     slow
    cmpi.b  #2,K_CNT(%a5)
    bne     slow
    moveq   #8,%d6
    cmp.l   %d5,%d1
    bhi     3f
    moveq   #9,%d4
    bra     30f
3:  cmp.b   C_CUR(%a0),%d2
    bne     31f
    moveq   #0x0a,%d4
    bra     30f
31: moveq   #0,%d0
    move.b  C_ACT(%a0),%d0
    beq     30f
    moveq   #0,%d1
    move.b  B_COUNTER(%a2),%d1
    lsr.w   #3,%d1
    bsr     act_frame
    bmi     slow
    move.w  %d0,%d4
30: moveq   #0,%d0
    move.b  B_FRAME(%a2),%d0
    bne     33f
    move.b  B_ACTION(%a2),%d0
    beq     4f
    moveq   #0,%d1
    move.b  B_COUNTER(%a2),%d1
    addq.b  #1,%d1
    lsr.w   #2,%d1
    tst.b   B_DOUBLE(%a2)
    bne     32f
    lsr.w   #1,%d1
32: bsr     act_frame
    bmi     slow
    bra     34f
33: bsr     frame_pose
34: move.w  %d0,%d4
4:  move.w  %d4,%d5
    andi.w  #0x9f,%d5
    move.b  P_SLOT(%a1),%d1
    move.b  C_RIGHT(%a0),%d0
    lsr.b   %d1,%d0
    move.b  C_TURN(%a0),%d1
    lsr.b   %d2,%d1
    eor.b   %d1,%d0
    btst    #0,%d0
    beq     5f
    eori.b  #0x40,%d4
5:  move.b  %d4,%d0
    lsl.w   #8,%d0
    cmp.w   K_POSE(%a5),%d0
    bne     slow
    move.b  O_MDPAL(%a3),%d0
    cmp.b   K_PAL(%a5),%d0
    bne     slow
    move.w  P_DX(%a1),%d0
    add.w   B_POSX(%a2),%d0
    add.w   B_OFFX(%a2),%d0
    add.w   B_ANIMX(%a2),%d0
    cmp.w   K_X(%a5),%d0
    bne     slow
    move.w  P_DY(%a1),%d0
    add.w   B_POSY(%a2),%d0
    add.w   B_OFFY(%a2),%d0
    add.w   B_JUMP(%a2),%d0
    sub.w   %d6,%d0
    cmp.w   K_Y(%a5),%d0
    bne     slow
    tst.b   res_off
    bne     slow
    lea     res_pi,%a4
    moveq   #0,%d1
    move.b  0(%a4,%d7.w),%d1
    cmpi.b  #4,%d1
    bcc     slow
    add.w   %d1,%d1
    add.w   %d1,%d1
    lea     res_key,%a4
    adda.w  %d1,%a4
    cmp.b   (%a4)+,%d5
    beq     6f
    addq.w  #1,%d1
    cmp.b   (%a4)+,%d5
    beq     6f
    addq.w  #1,%d1
    cmp.b   (%a4)+,%d5
    beq     6f
    addq.w  #1,%d1
    cmp.b   (%a4)+,%d5
    bne     slow
6:  move.b  O_ATOP(%a3),%d0
    lsr.b   #1,%d0
    andi.b  #7,%d0
    lea     res_pal,%a4
    cmp.b   0(%a4,%d1.w),%d0
    bne     slow
    move.b  O_GFX(%a3),%d0
    lea     res_gfx,%a4
    cmp.b   0(%a4,%d1.w),%d0
    bne     slow
    add.w   %d1,%d1
    move.w  %d1,%d0
    add.w   %d1,%d0
    add.w   %d1,%d0
    add.w   C_RES(%a0),%d0
    cmp.w   K_T(%a5),%d0
    bne     slow
    moveq   #0,%d5
    move.b  K_CNT(%a5),%d5
    move.w  %d3,%d0
    add.w   %d5,%d0
    cmpi.w  #64,%d0
    bhi     slow
    addq.b  #1,B_COUNTER(%a2)
    move.b  %d4,O_FRAME(%a3)
    move.w  res_clk,%d0
    addq.w  #1,%d0
    move.w  %d0,res_clk
    lea     res_age,%a4
    move.w  %d0,0(%a4,%d1.w)
    lea     vdpSpriteCache,%a4
    move.w  %d3,%d0
    lsl.w   #3,%d0
    adda.w  %d0,%a4
    lea     K_SPR(%a5),%a3
    move.w  %d5,%d7
    subq.w  #1,%d7
7:  move.l  (%a3)+,%d0
    addq.w  #1,%d3
    move.b  %d3,%d0
    move.l  %d0,(%a4)+
    move.l  (%a3)+,(%a4)+
    dbra    %d7,7b
    cmpi.b  #6,%d5
    beq     9f
    cmpi.w  #64,%d3
    bcc     9f
    move.w  P_DY(%a1),%d0
    add.w   B_POSY(%a2),%d0
    add.w   B_OFFY(%a2),%d0
    addq.w  #8,%d0
    cmpi.w  #0x97,%d0
    ble     8f
    move.w  #0x97,%d0
8:  addi.w  #0x80,%d0
    move.w  %d0,(%a4)+
    addq.w  #1,%d3
    move.w  #0x0400,%d0
    move.b  %d3,%d0
    move.w  %d0,(%a4)+
    move.w  C_SHADOW(%a0),(%a4)+
    move.w  K_X(%a5),%d0
    addi.w  #0x80,%d0
    move.w  %d0,(%a4)
9:  move.l  %d3,%d0
    movem.l (%sp)+,%d2-%d7/%a2-%a5
    rts
slow:
    moveq   #-1,%d0
    movem.l (%sp)+,%d2-%d7/%a2-%a5
    rts

act_frame:
    andi.w  #3,%d1
    add.w   %d0,%d0
    add.w   %d0,%d0
    add.w   %d1,%d0
    lea     btl_action_frames,%a4
    adda.w  %d0,%a4
    moveq   #0,%d0
    move.b  (%a4),%d0
    cmpi.b  #-1,%d0
    beq     1f
frame_pose:
    moveq   #0,%d1
    cmpi.w  #0x30,%d0
    bcs     2f
    subi.w  #0x30,%d0
    moveq   #0x40,%d1
2:  andi.w  #0x1f,%d0
    or.w    %d1,%d0
    ori.w   #0x80,%d0
    rts
1:  moveq   #-1,%d0
    rts

    .equ N_BC, 0
    .equ N_OBJ, 4
    .equ N_HP, 8
    .equ N_DX, 12
    .equ N_POS, 16
    .equ N_CHSLOT, 28
    .equ N_PHASE, 30
    .equ N_LOOK, 32
    .equ N_FRAME, 36
    .equ N_ANIM, 38
    .equ N_SPR, 40
    .equ N_CHAR, 64
    .equ N_SIZE, 68

    .macro  act_phase
    moveq   #0,%d1
    move.b  (%a4),%d1
    beq     77f
    lsl.w   #8,%d1
    move.b  B_COUNTER(%a2),%d1
    lsr.b   #3,%d1
    andi.b  #3,%d1
77: tst.b   B_FRAME(%a2)
    bne     79f
    tst.b   B_ACTION(%a2)
    beq     79f
    move.b  B_COUNTER(%a2),%d1
    addq.b  #1,%d1
    lsr.b   #2,%d1
    tst.b   B_DOUBLE(%a2)
    bne     78f
    lsr.b   #1,%d1
78: andi.b  #3,%d1
79:
    .endm

    .globl pty_same
    .align 2
pty_same:
    movem.l %d2-%d6/%a2-%a5,-(%sp)
    movem.l 40(%sp),%a0/%a3
    movem.l 48(%sp),%d4/%a4
    move.l  56(%sp),%d6
    move.l  C_MASK(%a3),%d5
    move.l  C_ST(%a3),%a5
    lea     pty,%a1
    moveq   #0,%d3
    move.w  %d4,%d2
    subq.w  #1,%d4
1:  lsr.w   #1,%d3
    lsr.w   #1,%d6
    bcc     8f
    move.w  P_GONE(%a1),%d0
    or.b    P_ROWWALK(%a1),%d0
    or.b    E_CONDEMN(%a5),%d0
    tst.w   %d0
    bne     8f
    move.l  (%a5),%d0
    and.l   %d5,%d0
    bne     8f
    move.w  (%a1),%d0
    move.b  P_SLOT(%a1),%d0
    cmp.w   N_CHSLOT(%a0),%d0
    bne     8f
    move.l  P_DX(%a1),%d0
    cmp.l   N_DX(%a0),%d0
    bne     8f
    move.l  N_CHAR(%a0),%a2
    move.l  (%a2),%d0
    cmp.l   N_HP(%a0),%d0
    bne     8f
    move.l  (%a0),%a2
    movem.l N_POS(%a0),%d0-%d1/%a3
    cmp.l   B_POSX(%a2),%d0
    bne     8f
    cmp.l   B_OFFX(%a2),%d1
    bne     8f
    cmpa.l  B_ANIMX(%a2),%a3
    bne     8f
    move.w  B_FRAME(%a2),%d0
    cmp.w   N_ANIM(%a0),%d0
    bne     8f
    move.w  B_MTANIM(%a2),%d0
    or.b    B_HIDDEN(%a2),%d0
    tst.w   %d0
    bne     8f
    act_phase
    cmp.w   N_PHASE(%a0),%d1
    bne     8f
    move.l  N_OBJ(%a0),%a3
    move.b  O_SPR(%a3),%d0
    lsl.w   #8,%d0
    move.b  O_GFX(%a3),%d0
    swap    %d0
    move.b  O_ATOP(%a3),%d0
    lsl.w   #8,%d0
    move.b  O_MDPAL(%a3),%d0
    cmp.l   N_LOOK(%a0),%d0
    bne     8f
    move.b  O_FRAME(%a3),%d0
    cmp.b   N_FRAME(%a0),%d0
    bne     8f
    addq.b  #1,B_COUNTER(%a2)
    ori.w   #0x80,%d3
8:  lea     N_SIZE(%a0),%a0
    lea     P_SIZE(%a1),%a1
    lea     E_SIZE(%a5),%a5
    addq.l  #1,%a4
    dbra    %d4,1b
    moveq   #8,%d0
    sub.w   %d2,%d0
    lsr.w   %d0,%d3
    move.l  %d3,%d0
    movem.l (%sp)+,%d2-%d6/%a2-%a5
    rts

    .globl pty_note
    .align 2
pty_note:
    movem.l %d2/%a2-%a4,-(%sp)
    movem.l 20(%sp),%a0/%a3
    move.l  28(%sp),%d0
    lea     35(%sp),%a4
    mulu.w  #P_SIZE,%d0
    lea     pty,%a1
    adda.w  %d0,%a1
    moveq   #0,%d0
    move.b  P_SLOT(%a1),%d0
    move.w  (%a1),%d1
    move.b  %d0,%d1
    move.w  %d1,N_CHSLOT(%a0)
    mulu.w  #B_SIZE,%d0
    move.l  (%a3),%a2
    adda.w  %d0,%a2
    move.l  %a2,(%a0)
    move.l  P_DX(%a1),N_DX(%a0)
    moveq   #0,%d2
    move.b  (%a1),%d2
    move.w  %d2,%d0
    mulu.w  #H_SIZE,%d0
    lea     chars+H_HP,%a3
    adda.w  %d0,%a3
    move.l  %a3,N_CHAR(%a0)
    move.l  (%a3),N_HP(%a0)
    mulu.w  #O_SIZE,%d2
    lea     obj,%a3
    adda.w  %d2,%a3
    move.l  %a3,N_OBJ(%a0)
    move.l  B_POSX(%a2),N_POS(%a0)
    move.l  B_OFFX(%a2),N_POS+4(%a0)
    move.l  B_ANIMX(%a2),N_POS+8(%a0)
    move.w  B_FRAME(%a2),N_ANIM(%a0)
    subq.b  #1,B_COUNTER(%a2)
    act_phase
    addq.b  #1,B_COUNTER(%a2)
    move.w  %d1,N_PHASE(%a0)
    move.b  O_SPR(%a3),N_LOOK(%a0)
    move.b  O_GFX(%a3),N_LOOK+1(%a0)
    move.b  O_ATOP(%a3),N_LOOK+2(%a0)
    move.b  O_MDPAL(%a3),N_LOOK+3(%a0)
    move.b  O_FRAME(%a3),N_FRAME(%a0)
    move.l  36(%sp),%a1
    lea     N_SPR(%a0),%a0
    .rept   6
    move.l  (%a1)+,(%a0)+
    .endr
    movem.l (%sp)+,%d2/%a2-%a4
    rts

    .equ M_XY, 6
    .equ M_FLIP, 16
    .equ M_CONF, 19
    .equ M_SIZE, 34
    .globl mon_sum
    .align 2
mon_sum:
    movem.l %d2/%a2-%a3,-(%sp)
    movem.l 16(%sp),%d0-%d1
    lea     mon,%a0
    lea     mon_ox,%a1
    lea     spr_tile,%a2
    lea     spr_pal,%a3
    moveq   #0,%d2
    bra     2f
1:  rol.l   #5,%d0
    move.w  M_XY(%a0),%d2
    eor.l   %d2,%d0
    rol.l   #7,%d0
    move.w  M_FLIP(%a0),%d2
    add.b   %d2,%d2
    or.b    M_CONF(%a0),%d2
    eor.l   %d2,%d0
    rol.l   #7,%d0
    move.w  (%a1)+,%d2
    add.l   %d2,%d0
    rol.l   #5,%d0
    move.w  (%a2)+,%d2
    eor.l   %d2,%d0
    rol.l   #3,%d0
    moveq   #0,%d2
    move.b  (%a3)+,%d2
    add.l   %d2,%d0
    lea     M_SIZE(%a0),%a0
2:  dbra    %d1,1b
    movem.l (%sp)+,%d2/%a2-%a3
    rts

    .globl gauge_put
    .align 2
gauge_put:
    movem.l %d2-%d7/%a2,-(%sp)
    movem.l 32(%sp),%d0/%d2-%d3/%a1
    movem.l 48(%sp),%d4/%d5
    lea     vdpSpriteCache,%a0
    move.w  %d0,%d1
    lsl.w   #3,%d1
    adda.w  %d1,%a0
    move.l  %d4,%d6
    swap    %d6
    moveq   #0,%d7
    bra     3f
1:  tst.b   (%a1)+
    smi     %d1
    lsr.w   #1,%d3
    bcs     2f
    cmpi.w  #60,%d0
    bcc     9f
    tst.b   %d1
    beq     4f
    swap    %d5
4:  add.w   %d7,%d5
    move.w  %d4,(%a0)+
    addq.w  #1,%d0
    move.b  #8,(%a0)+
    move.b  %d0,(%a0)+
    move.w  %d5,(%a0)+
    move.w  %d6,(%a0)+
    addq.w  #3,%d5
    move.w  %d4,(%a0)+
    addq.w  #1,%d0
    move.b  #8,(%a0)+
    move.b  %d0,(%a0)+
    move.w  %d5,(%a0)+
    subq.w  #3,%d5
    sub.w   %d7,%d5
    addi.w  #24,%d6
    move.w  %d6,(%a0)+
    subi.w  #24,%d6
    addi.w  #12,%d4
    tst.b   %d1
    beq     2f
    swap    %d5
2:  addq.w  #6,%d7
3:  dbra    %d2,1b
9:  movem.l (%sp)+,%d2-%d7/%a2
    rts

    .globl pst_idle
    .align 2
pst_idle:
    movem.l 4(%sp),%a0-%a1
    move.w  14(%sp),%d1
    bra     2f
1:  move.l  (%a0),%d0
    cmp.l   (%a1)+,%d0
    bne     3f
    lea     E_SIZE(%a0),%a0
2:  dbra    %d1,1b
    moveq   #1,%d0
    rts
3:  moveq   #0,%d0
    rts

    .globl pty_order
    .align 2
pty_order:
    move.l  12(%sp),%d0
    beq     9f
    movem.l %d2-%d4/%a2-%a4,-(%sp)
    lea     -16(%sp),%sp
    move.l  48(%sp),%a2
    lea     pty,%a1
    move.l  %sp,%a3
    moveq   #0,%d2
1:  moveq   #0,%d1
    move.b  P_SLOT(%a1),%d1
    mulu.w  #B_SIZE,%d1
    lea     0(%a2,%d1.w),%a4
    move.w  B_POSY(%a4),%d1
    add.w   B_OFFY(%a4),%d1
    add.w   P_DY(%a1),%d1
    move.l  %a3,%a0
2:  cmpa.l  %sp,%a0
    beq     3f
    cmp.w   -4(%a0),%d1
    ble     3f
    move.l  -(%a0),4(%a0)
    bra     2b
3:  move.w  %d1,(%a0)+
    move.w  %d2,(%a0)
    addq.l  #4,%a3
    lea     P_SIZE(%a1),%a1
    addq.w  #1,%d2
    cmp.w   %d0,%d2
    bcs     1b
    move.l  44(%sp),%a0
    move.l  %sp,%a3
    subq.w  #1,%d2
4:  addq.l  #2,%a3
    move.w  (%a3)+,%d1
    move.b  %d1,(%a0)+
    dbra    %d2,4b
    lea     16(%sp),%sp
    movem.l (%sp)+,%d2-%d4/%a2-%a4
9:  rts

    .globl status_same
    .align 2
status_same:
    movem.l %d2-%d4/%a2-%a3,-(%sp)
    movem.l 24(%sp),%a0
    move.l  28(%sp),%d4
    move.l  32(%sp),%a1
    lea     pty,%a2
    moveq   #0,%d0
    subq.w  #1,%d4
1:  move.l  (%a0),%d1
    move.l  (%a1),%d2
    move.l  %d1,(%a1)+
    eor.l   %d1,%d2
    or.l    %d2,%d0
    moveq   #0,%d1
    move.b  (%a2),%d1
    move.w  %d1,%d2
    mulu.w  #H_SIZE,%d2
    lea     chars,%a3
    tst.w   H_HP(%a3,%d2.w)
    beq     2f
    bset    #8,%d1
2:  move.l  (%a1),%d2
    move.l  %d1,(%a1)+
    eor.l   %d1,%d2
    or.l    %d2,%d0
    lea     E_SIZE(%a0),%a0
    lea     P_SIZE(%a2),%a2
    dbra    %d4,1b
    tst.l   %d0
    seq     %d0
    andi.l  #1,%d0
    movem.l (%sp)+,%d2-%d4/%a2-%a3
    rts

    .equ SL_LONGS, 13

    .globl sl_add
    .align 2
sl_add:
    move.l  4(%sp),%a0
    move.l  8(%sp),%a1
    .rept   SL_LONGS
    move.l  (%a1)+,%d0
    add.l   %d0,(%a0)+
    .endr
    move.w  (%a1),%d0
    add.w   %d0,(%a0)
    rts

    .globl sl_sub
    .align 2
sl_sub:
    move.l  %a2,-(%sp)
    movem.l 8(%sp),%a0-%a2
    .rept   SL_LONGS
    move.l  (%a1)+,%d0
    sub.l   (%a2)+,%d0
    move.l  %d0,(%a0)+
    .endr
    move.w  (%a1),%d0
    sub.w   (%a2),%d0
    move.w  %d0,(%a0)
    move.l  (%sp)+,%a2
    rts

    .globl sl_begin
    .align 2
sl_begin:
    movem.l %d2-%d3/%a2,-(%sp)
    movem.l 16(%sp),%a0-%a2
    move.l  28(%sp),%d1
    moveq   #0,%d2
    .rept   SL_LONGS
    move.l  (%a1)+,%d0
    add.l   %d1,%d0
    move.l  %d0,(%a0)+
    move.l  %d2,(%a2)+
    .endr
    move.w  (%a1),%d0
    add.w   %d1,%d0
    move.w  %d0,(%a0)
    move.w  %d2,(%a2)
    movem.l (%sp)+,%d2-%d3/%a2
    rts

    .globl spr_put
    .align 2
spr_put:
    move.l  4(%sp),%d0
    move.l  8(%sp),%a1
    move.l  %d2,-(%sp)
    move.l  16(%sp),%d2
    lea     vdpSpriteCache,%a0
    move.w  %d0,%d1
    lsl.w   #3,%d1
    adda.w  %d1,%a0
    bra     2f
1:  move.l  (%a1)+,%d1
    addq.w  #1,%d0
    move.b  %d0,%d1
    move.l  %d1,(%a0)+
    move.l  (%a1)+,(%a0)+
2:  dbra    %d2,1b
    move.l  (%sp)+,%d2
    rts

    .globl pf_cells
    .align 2
pf_cells:
    movem.l %d2-%d7/%a2-%a5,-(%sp)
    move.l  44(%sp),%a1
    lea     64(%a1),%a0
    moveq   #0,%d0
    moveq   #0,%d1
    moveq   #0,%d2
    moveq   #0,%d3
    move.l  %d0,%a2
    move.l  %d0,%a3
    move.l  %d0,%a4
    move.l  %d0,%a5
    movem.l %d0-%d3/%a2-%a5,-(%a0)
    movem.l %d0-%d3/%a2-%a5,-(%a0)
    move.l  48(%sp),%a0
    move.l  52(%sp),%a2
    move.l  56(%sp),%d1
    add.w   %d1,%d1
    move.l  60(%sp),%d5
    lea     pf_vt,%a3
    moveq   #0,%d6
    moveq   #15,%d7
1:  move.w  (%a0),%d0
    beq     5f
    moveq   #0x3f,%d2
    and.w   %d0,%d2
    add.w   %d2,%d2
    add.w   %d2,%d2
    lsr.w   #3,%d0
    andi.w  #0x18,%d0
    lea     0(%a2,%d0.w),%a4
    move.l  (%a4)+,%a5
    adda.w  %d2,%a5
    move.w  (%a4)+,%d0
    moveq   #0,%d3
    move.b  (%a4)+,%d3
    move.b  0(%a5,%d3.w),%d3
    beq     8f
    subq.w  #1,%d3
    cmpi.w  #254,%d3
    beq     2f
    moveq   #7,%d4
    and.w   %d3,%d4
    lsr.w   #3,%d3
    add.w   %d3,%d3
    add.w   0(%a3,%d3.w),%d4
    or.w    %d0,%d4
    move.w  %d4,0(%a1,%d1.w)
    or.w    %d4,%d6
2:  addq.w  #2,%d1
    andi.w  #62,%d1
    moveq   #0,%d3
    move.b  (%a4),%d3
    move.b  0(%a5,%d3.w),%d3
    beq     8f
    subq.w  #1,%d3
    cmpi.w  #254,%d3
    beq     3f
    moveq   #7,%d4
    and.w   %d3,%d4
    lsr.w   #3,%d3
    add.w   %d3,%d3
    add.w   0(%a3,%d3.w),%d4
    or.w    %d0,%d4
    move.w  %d4,0(%a1,%d1.w)
    or.w    %d4,%d6
3:  addq.w  #2,%d1
4:  andi.w  #62,%d1
    adda.w  %d5,%a0
    dbra    %d7,1b
    move.l  %d6,%d0
7:  movem.l (%sp)+,%d2-%d7/%a2-%a5
    rts
5:  addq.w  #4,%d1
    bra     4b
8:  move.l  #0x10000,%d0
    bra     7b

    .globl pf_have
    .align 2
pf_have:
    move.l  4(%sp),%a0
    move.l  8(%sp),%a1
    movem.l %d2-%d3/%a2,-(%sp)
    moveq   #15,%d3
1:  move.w  (%a0)+,%d0
    beq     2f
    moveq   #0x3f,%d2
    and.w   %d0,%d2
    add.w   %d2,%d2
    add.w   %d2,%d2
    lsr.w   #3,%d0
    andi.w  #0x18,%d0
    move.l  0(%a1,%d0.w),%a2
    adda.w  %d2,%a2
    tst.b   (%a2)+
    beq     3f
    tst.b   (%a2)+
    beq     3f
    tst.b   (%a2)+
    beq     3f
    tst.b   (%a2)
    beq     3f
2:  dbra    %d3,1b
    moveq   #1,%d0
    bra     4f
3:  moveq   #0,%d0
4:  movem.l (%sp)+,%d2-%d3/%a2
    rts

.macro pcells_run fetch, hset
1:  move.w  \fetch,%d0
    beq     5f
    tst.b   %d0
    \hset   3f
    add.b   %d0,%d0
    bmi     2f
    and.w   %d7,%d0
    add.w   %d0,%d0
    add.w   %d0,%d0
    move.l  0(%a2,%d0.w),%d0
    or.l    %d0,%d6
    move.l  %d0,(%a1)+
    dbra    %d4,1b
    rts
2:  and.w   %d7,%d0
    add.w   %d0,%d0
    add.w   %d0,%d0
    move.l  0(%a3,%d0.w),%d0
    eor.l   %d3,%d0
    or.l    %d0,%d6
    move.l  %d0,(%a1)+
    dbra    %d4,1b
    rts
3:  add.b   %d0,%d0
    bmi     4f
    and.w   %d7,%d0
    add.w   %d0,%d0
    add.w   %d0,%d0
    move.l  0(%a2,%d0.w),%d0
    swap    %d0
    eor.l   %d2,%d0
    or.l    %d0,%d6
    move.l  %d0,(%a1)+
    dbra    %d4,1b
    rts
4:  and.w   %d7,%d0
    add.w   %d0,%d0
    add.w   %d0,%d0
    move.l  0(%a3,%d0.w),%d0
    swap    %d0
    eor.l   %d2,%d0
    eor.l   %d3,%d0
    or.l    %d0,%d6
    move.l  %d0,(%a1)+
    dbra    %d4,1b
    rts
5:  clr.l   (%a1)+
    dbra    %d4,1b
    rts
.endm
    .globl pf_pcells
    .align 2
pf_pcells:
    movem.l %d2-%d7/%a2-%a4,-(%sp)
    move.l  40(%sp),%a1
    move.l  44(%sp),%a0
    move.l  48(%sp),%a2
    lea     4(%a2),%a3
    move.l  52(%sp),%d1
    lea     pc_run(%pc),%a4
    move.w  58(%sp),%d0
    lsr.w   #1,%d0
    bcc     1f
    exg     %a2,%a3
1:  tst.w   %d0
    beq     2f
    lea     32(%a0),%a0
    lea     pc_runf(%pc),%a4
2:  move.l  #0x08000800,%d2
    move.l  #0x10001000,%d3
    moveq   #0x7e,%d7
    moveq   #0,%d6
    moveq   #33,%d4
    sub.w   %d1,%d4
    lsr.w   #1,%d4
    moveq   #15,%d5
    sub.w   %d4,%d5
    subq.w  #1,%d4
    adda.w  %d1,%a1
    adda.w  %d1,%a1
    jsr     (%a4)
    move.w  %d5,%d4
    bmi     3f
    moveq   #1,%d0
    and.w   %d1,%d0
    move.l  40(%sp),%a1
    adda.w  %d0,%a1
    adda.w  %d0,%a1
    jsr     (%a4)
3:  btst    #0,%d1
    beq     4f
    move.l  40(%sp),%a1
    move.w  64(%a1),(%a1)
4:  move.l  %d6,%d0
    movem.l (%sp)+,%d2-%d7/%a2-%a4
    rts
pc_run:
    pcells_run (%a0)+, bmi
pc_runf:
    pcells_run -(%a0), bpl

    .globl pf_vis
    .align 2
pf_vis:
    move.l  4(%sp),%a0
    move.l  8(%sp),%a1
    move.l  %d2,-(%sp)
    moveq   #15,%d2
1:  move.w  (%a1)+,%d0
    beq     2f
    moveq   #0x3f,%d1
    and.w   %d0,%d1
    lsr.w   #3,%d1
    bset    %d0,0(%a0,%d1.w)
2:  dbra    %d2,1b
    move.l  (%sp)+,%d2
    rts

    .globl grid_fill
    .align 2
grid_fill:
    movem.l %d2-%d7/%a2-%a3,-(%sp)
    move.l  36(%sp),%a0
    lea     512(%a0),%a1
    moveq   #0,%d0
    moveq   #0,%d1
    moveq   #0,%d2
    moveq   #0,%d3
    moveq   #0,%d4
    moveq   #0,%d5
    move.l  %d0,%a2
    move.l  %d0,%a3
    .rept 16
    movem.l %d0-%d5/%a2-%a3,-(%a1)
    .endr
    move.l  48(%sp),%a2
    move.l  %d0,(%a2)
    move.l  %d0,4(%a2)
    move.l  40(%sp),%a1
    move.w  46(%sp),%d7
    move.w  #0x100,%d5
    bra     3f
1:  move.b  (%a1)+,%d0
    cmpi.b  #-1,%d0
    beq     4f
    move.w  %d5,%d1
    move.b  (%a1)+,%d1
    move.b  %d1,%d2
    add.b   %d2,%d2
    eor.b   %d1,%d2
    bpl     2f
    eori.b  #0xc0,%d1
2:  bset    %d0,%d4
    ror.b   #4,%d0
    move.w  %d0,%d2
    add.w   %d2,%d2
    move.w  %d1,0(%a0,%d2.w)
    moveq   #0x3f,%d2
    and.w   %d1,%d2
    lsr.w   #3,%d2
    bset    %d1,0(%a2,%d2.w)
3:  dbra    %d7,1b
4:  move.w  %d4,%d0
    swap    %d4
    or.w    %d4,%d0
    swap    %d0
    clr.w   %d0
    swap    %d0
    movem.l (%sp)+,%d2-%d7/%a2-%a3
    rts

    .globl pf_sync
    .align 2
pf_sync:
    move.l  4(%sp),%a0
    move.l  8(%sp),%a1
    moveq   #15,%d1
1:  cmpm.l  (%a0)+,(%a1)+
    dbne    %d1,1b
    bne     2f
    moveq   #-1,%d0
    tst.w   14(%sp)
    beq     9f
    move.w  (%a0),%d1
    cmp.w   (%a1),%d1
    beq     9f
    move.w  %d1,(%a1)
    move.l  #0x00200020,%d0
9:  rts
2:  movem.l %d2/%a2-%a3,-(%sp)
    moveq   #15,%d0
    sub.w   %d1,%d0
    add.w   %d0,%d0
    swap    %d0
    subq.l  #4,%a0
    subq.l  #4,%a1
    move.w  %d1,%d2
    addq.w  #1,%d2
    add.w   %d2,%d2
    add.w   %d2,%d2
    lea     0(%a0,%d2.w),%a2
    lea     0(%a1,%d2.w),%a3
    tst.w   26(%sp)
    beq     4f
    move.w  (%a2),%d2
    cmp.w   (%a3),%d2
    beq     4f
    move.w  %d2,(%a3)
    move.w  #32,%d0
3:  move.l  (%a0)+,(%a1)+
    dbra    %d1,3b
    movem.l (%sp)+,%d2/%a2-%a3
    rts
4:  move.l  -(%a2),%d2
    cmp.l   -(%a3),%d2
    dbne    %d1,4b
    move.l  %d0,%d2
    swap    %d2
    add.w   %d1,%d2
    add.w   %d1,%d2
    addq.w  #1,%d2
    move.w  %d2,%d0
    bra     3b
