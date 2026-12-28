    .text
    .align 2
mask_tab:
    .long   0xffffffff, 0x0fffffff, 0x00ffffff, 0x000fffff, 0x0000ffff, 0x00000fff, 0x000000ff, 0x0000000f
    .long   0xf0000000, 0xff000000, 0xfff00000, 0xffff0000, 0xfffff000, 0xffffff00, 0xfffffff0, 0xffffffff

    .globl cell_spans
    .align 2
cell_spans:
    movem.l %d2-%d7/%a2-%a4,-(%sp)
    move.l  40(%sp),%a0
    move.w  46(%sp),%d7
    move.l  48(%sp),%a2
    move.l  52(%sp),%a3
    bsr     cs_sp
    move.l  48(%sp),%a2
    move.l  52(%sp),%a3
    move.l  56(%sp),%a4
    bsr     cs_bd
    movem.l (%sp)+,%d2-%d7/%a2-%a4
    rts

    .globl cell_spans_w
    .align 2
cell_spans_w:
    movem.l %d2-%d7/%a2-%a4,-(%sp)
    move.l  40(%sp),%a0
    move.w  46(%sp),%d7
    move.l  48(%sp),%a2
    move.l  52(%sp),%a3
    bsr     cs_sp
    move.l  48(%sp),%a2
    move.l  52(%sp),%a3
    move.l  60(%sp),%a4
    move.w  66(%sp),%d5
    move.w  70(%sp),%d6
    move.w  46(%sp),%d2
    btst    #0,%d6
    beq.s   wsline
    moveq   #15,%d1
wpl:
    moveq   #0,%d0
    move.b  (%a2),%d0
    moveq   #0,%d3
    move.b  (%a3),%d3
    cmp.w   %d3,%d0
    bhi.s   wpk
    cmp.w   #152,%d2
    bcc.s   wpk
    btst    #1,%d6
    beq.s   wpm
    cmp.w   #8,%d2
    blt.s   wpm
    cmp.w   #40,%d2
    blt.s   wpk
wpm:
    move.w  %d2,%d4
    add.w   %d5,%d4
    and.w   #31,%d4
    move.b  0(%a4,%d4.w),%d4
    ext.w   %d4
    add.w   %d4,%d0
    cmp.w   #255,%d0
    bls.s   wp1
    tst.w   %d0
    smi     %d0
    not.b   %d0
    and.w   #255,%d0
wp1:
    add.w   %d4,%d3
    cmp.w   #255,%d3
    bls.s   wp2
    tst.w   %d3
    smi     %d3
    not.b   %d3
    and.w   #255,%d3
wp2:
    move.b  %d0,(%a2)+
    move.b  %d0,(%a2)+
    move.b  %d3,(%a3)+
    move.b  %d3,(%a3)+
    addq.w  #2,%d2
    dbra    %d1,wpl
    bra.s   wsdone
wpk:
    addq.l  #2,%a2
    addq.l  #2,%a3
    addq.w  #2,%d2
    dbra    %d1,wpl
    bra.s   wsdone
wsline:
    moveq   #31,%d1
wsl:
    moveq   #0,%d0
    move.b  (%a2),%d0
    moveq   #0,%d3
    move.b  (%a3),%d3
    cmp.w   %d3,%d0
    bhi.s   wsk
    cmp.w   #152,%d2
    bcc.s   wsk
    btst    #1,%d6
    beq.s   wsm
    cmp.w   #8,%d2
    blt.s   wsm
    cmp.w   #40,%d2
    blt.s   wsk
wsm:
    move.w  %d2,%d4
    btst    #0,%d6
    beq.s   wsn
    and.w   #-2,%d4
wsn:
    add.w   %d5,%d4
    and.w   #31,%d4
    move.b  0(%a4,%d4.w),%d4
    ext.w   %d4
    add.w   %d4,%d0
    bge.s   wc1
    moveq   #0,%d0
wc1:
    cmp.w   #255,%d0
    ble.s   wc2
    move.w  #255,%d0
wc2:
    add.w   %d4,%d3
    bge.s   wc3
    moveq   #0,%d3
wc3:
    cmp.w   #255,%d3
    ble.s   wc4
    move.w  #255,%d3
wc4:
    move.b  %d0,(%a2)
    move.b  %d3,(%a3)
wsk:
    addq.l  #1,%a2
    addq.l  #1,%a3
    addq.w  #1,%d2
    dbra    %d1,wsl
wsdone:
    move.l  48(%sp),%a2
    move.l  52(%sp),%a3
    move.l  56(%sp),%a4
    bsr     cs_bd
    movem.l (%sp)+,%d2-%d7/%a2-%a4
    rts

cs_sp:
    lea     132(%a0),%a1
    moveq   #0,%d5
    move.b  264(%a0),%d5
    moveq   #0,%d6
    move.b  265(%a0),%d6
    move.b  266(%a0),%d3
    moveq   #15,%d1
spl:
    move.w  %d7,%d0
    cmp.w   #224,%d0
    bcc.s   emp
    cmp.b   #2,%d3
    bne.s   8f
    moveq   #0,%d2
    movea.l triangle_spans,%a1
    lsr.w   #1,%d0
    adda.w  %d0,%a1
    move.b  (%a1),%d2
    move.b  112(%a1),%d0
    and.w   #255,%d0
    bra.w   5f
8:  add.w   #128,%d0
    sub.w   %d6,%d0
    cmp.w   #255,%d0
    bgt.s   emp
    move.w  %d0,%d2
    sub.w   #128,%d2
    bge.s   1f
    tst.b   %d3
    beq.s   2f
    moveq   #0,%d2
    bra.s   1f
2:  tst.w   %d0
    bmi.s   emp
    move.w  #127,%d2
    sub.w   %d0,%d2
1:  cmp.w   %d5,%d2
    bcc.s   emp
    moveq   #0,%d0
    move.b  0(%a1,%d2.w),%d0
    moveq   #0,%d4
    move.b  0(%a0,%d2.w),%d4
    move.w  %d0,%d2
    sub.w   %d4,%d2
    bge.s   3f
    moveq   #0,%d2
3:  add.w   %d4,%d0
    cmp.w   #0xff,%d0
    ble.s   4f
    move.w  #0xff,%d0
4:  bra.s   5f
emp:
    move.w  #255,%d2
    moveq   #0,%d0
5:  move.b  %d2,(%a2)+
    move.b  %d2,(%a2)+
    move.b  %d0,(%a3)+
    move.b  %d0,(%a3)+
    addq.w  #2,%d7
    dbra    %d1,spl
    rts
cs_bd:
    moveq   #3,%d7
bnd:
    moveq   #0,%d2
    move.w  #255,%d3
    move.w  #255,%d4
    moveq   #0,%d5
    moveq   #3,%d1
bl:
    moveq   #0,%d0
    move.b  (%a2),%d0
    moveq   #0,%d6
    move.b  (%a3),%d6
    addq.l  #2,%a2
    addq.l  #2,%a3
    cmp.w   %d6,%d0
    bls.s   6f
    move.w  #255,%d2
    moveq   #0,%d3
    bra.s   9f
6:  cmp.w   %d2,%d0
    bls.s   7f
    move.w  %d0,%d2
7:  cmp.w   %d3,%d6
    bcc.s   8f
    move.w  %d6,%d3
8:  cmp.w   %d4,%d0
    bcc.s   10f
    move.w  %d0,%d4
10: cmp.w   %d5,%d6
    bls.s   9f
    move.w  %d6,%d5
9:  dbra    %d1,bl
    move.w  %d2,(%a4)+
    move.w  %d3,(%a4)+
    move.w  %d4,(%a4)+
    move.w  %d5,(%a4)+
    dbra    %d7,bnd
    rts

    .globl cell_states
    .align 2
cell_states:
    movem.l %d2-%d7/%a2,-(%sp)
    move.l  32(%sp),%a0
    move.w  38(%sp),%d6
    move.w  42(%sp),%d5
    moveq   #0,%d0
    moveq   #3,%d4
cl:
    move.w  %d4,%d3
    lsl.w   #3,%d3
    add.w   %d6,%d3
    moveq   #3,%d1
rl:
    lsl.l   #2,%d0
    cmp.w   #-8,%d3
    ble.s   nx
    cmp.w   #256,%d3
    bge.s   nx
    move.w  %d4,%d2
    and.w   #2,%d2
    move.w  %d1,%d7
    lsr.w   #1,%d7
    add.w   %d7,%d2
    btst    %d2,%d5
    beq.s   nx
    move.w  %d1,%d7
    lsl.w   #3,%d7
    lea     0(%a0,%d7.w),%a2
    move.w  %d3,%d2
    addq.w  #7,%d2
    cmp.w   4(%a2),%d2
    blt.s   nx
    cmp.w   6(%a2),%d3
    bgt.s   nx
    cmp.w   (%a2),%d3
    blt.s   cut
    cmp.w   2(%a2),%d2
    bgt.s   cut
    addq.l  #1,%d0
    bra.s   nx
cut:
    addq.l  #2,%d0
nx: dbra    %d1,rl
    dbra    %d4,cl
    movem.l (%sp)+,%d2-%d7/%a2
    rts

    .globl cell_build
    .align 2
    .equ CB_D, 48
    .equ CB_CB, 52
    .equ CB_KEY, 56
    .equ CB_SL, 60
    .equ CB_SR, 64
    .equ CB_X, 70
    .equ CB_DIRTY, 72
    .equ CB_ST, 76

.macro CB_ROWS hflip, cut, lbl
    moveq   #7,%d1
\lbl\()r:
    move.l  (%a1),%d0
    adda.l  %a6,%a1
    .if \hflip
    ror.w   #8,%d0
    swap    %d0
    ror.w   #8,%d0
    move.l  %d0,%d5
    andi.l  #0x0f0f0f0f,%d0
    lsl.l   #4,%d0
    lsr.l   #4,%d5
    andi.l  #0x0f0f0f0f,%d5
    or.l    %d5,%d0
    .endif
    and.l   %d4,%d0
    eor.l   %d3,%d4
    .if \cut
    moveq   #0,%d5
    move.b  (%a2)+,%d5
    moveq   #0,%d6
    move.b  (%a3)+,%d6
    sub.w   %d7,%d5
    bpl.s   \lbl\()a
    moveq   #0,%d5
\lbl\()a:
    sub.w   %d7,%d6
    bmi.s   \lbl\()e
    cmp.w   #7,%d6
    ble.s   \lbl\()b
    moveq   #7,%d6
\lbl\()b:
    cmp.w   %d6,%d5
    bgt.s   \lbl\()e
    add.w   %d5,%d5
    add.w   %d5,%d5
    and.l   0(%a4,%d5.w),%d0
    add.w   %d6,%d6
    add.w   %d6,%d6
    and.l   32(%a4,%d6.w),%d0
    move.l  %d0,(%a0)+
    dbra    %d1,\lbl\()r
    bra.w   cb_next
\lbl\()e:
    clr.l   (%a0)+
    dbra    %d1,\lbl\()r
    bra.w   cb_next
    .else
    move.l  %d0,(%a0)+
    dbra    %d1,\lbl\()r
    bra.w   cb_next
    .endif
.endm

cell_build:
    movem.l %d2-%d7/%a2-%a6,-(%sp)
    move.l  CB_D(%sp),%a0
    move.l  CB_CB(%sp),%a5
    lea     mask_tab(%pc),%a4
    moveq   #0,%d2
cb_tile:
    move.l  CB_DIRTY(%sp),%d0
    beq.w   cb_done
    move.l  CB_ST(%sp),%d1
    move.l  %d0,%d3
    lsr.l   #2,%d3
    move.l  %d3,CB_DIRTY(%sp)
    move.l  %d1,%d3
    lsr.l   #2,%d3
    move.l  %d3,CB_ST(%sp)
    btst    #0,%d0
    beq.w   cb_skip
    andi.w  #3,%d1
    bne.s   1f
    moveq   #0,%d0
    move.l  %d0,(%a0)+
    move.l  %d0,(%a0)+
    move.l  %d0,(%a0)+
    move.l  %d0,(%a0)+
    move.l  %d0,(%a0)+
    move.l  %d0,(%a0)+
    move.l  %d0,(%a0)+
    move.l  %d0,(%a0)+
    bra.w   cb_next
1:  move.w  %d1,-(%sp)
    move.w  %d2,%d0
    lsr.w   #3,%d0
    add.w   %d0,%d0
    move.w  %d2,%d3
    lsr.w   #1,%d3
    andi.w  #1,%d3
    add.w   %d3,%d0
    add.w   %d0,%d0
    move.l  CB_KEY+2(%sp),%a1
    move.w  0(%a1,%d0.w),%d6
    add.w   %d0,%d0
    move.l  0(%a5,%d0.w),%a1
    move.w  %d2,%d0
    lsr.w   #2,%d0
    andi.w  #1,%d0
    btst    #7,%d6
    beq.s   2f
    eori.w  #1,%d0
2:  add.w   %d0,%d0
    move.w  %d2,%d3
    andi.w  #1,%d3
    btst    #6,%d6
    beq.s   3f
    eori.w  #1,%d3
3:  or.w    %d3,%d0
    lsl.w   #5,%d0
    adda.w  %d0,%a1
    move.w  #4,%a6
    btst    #6,%d6
    beq.s   4f
    lea     28(%a1),%a1
    move.w  #-4,%a6
4:  move.w  %d2,%d0
    andi.w  #3,%d0
    lsl.w   #3,%d0
    move.l  CB_SL+2(%sp),%a2
    adda.w  %d0,%a2
    move.l  CB_SR+2(%sp),%a3
    adda.w  %d0,%a3
    move.w  %d2,%d7
    lsr.w   #2,%d7
    lsl.w   #3,%d7
    add.w   CB_X+2(%sp),%d7
    moveq   #-1,%d4
    moveq   #0,%d3
    btst    #9,%d6
    beq.s   5f
    move.l  #0xf0f0f0f0,%d4
    moveq   #-1,%d3
5:  move.w  (%sp)+,%d1
    btst    #7,%d6
    bne.w   cb_h
    cmp.w   #2,%d1
    beq.w   cb_nc
    CB_ROWS 0, 0, cbw
cb_nc:
    CB_ROWS 0, 1, cbc
cb_h:
    cmp.w   #2,%d1
    beq.w   cb_hc
    CB_ROWS 1, 0, cbhw
cb_hc:
    CB_ROWS 1, 1, cbhc
cb_skip:
cb_next:
    addq.w  #1,%d2
    cmp.w   #16,%d2
    blt.w   cb_tile
cb_done:
    movem.l (%sp)+,%d2-%d7/%a2-%a6
    rts

    .globl edge_tile
    .align 2
.macro ET_MASK lbl
    sub.w   %d7,%d5
    bpl.s   \lbl\()a
    moveq   #0,%d5
\lbl\()a:
    sub.w   %d7,%d6
    bmi.s   \lbl\()e
    cmp.w   #7,%d6
    ble.s   \lbl\()b
    moveq   #7,%d6
\lbl\()b:
    cmp.w   %d6,%d5
    bgt.s   \lbl\()e
    add.w   %d5,%d5
    add.w   %d5,%d5
    move.l  0(%a4,%d5.w),%d5
    add.w   %d6,%d6
    add.w   %d6,%d6
    and.l   32(%a4,%d6.w),%d5
    move.l  %d5,%a5
    bra.s   \lbl\()d
\lbl\()e:
    suba.l  %a5,%a5
\lbl\()d:
.endm
.macro ET_LINE hflip, first, lbl
    move.l  (%a1),%d0
    adda.l  %a6,%a1
    .if \hflip
    ror.w   #8,%d0
    swap    %d0
    ror.w   #8,%d0
    move.l  %d0,%d5
    andi.l  #0x0f0f0f0f,%d0
    lsl.l   #4,%d0
    lsr.l   #4,%d5
    andi.l  #0x0f0f0f0f,%d5
    or.l    %d5,%d0
    .endif
    and.l   %d4,%d0
    eor.l   %d3,%d4
    moveq   #0,%d5
    move.b  (%a2)+,%d5
    moveq   #0,%d6
    move.b  (%a3)+,%d6
    .if !\first
    cmp.b   -2(%a2),%d5
    bne.s   \lbl\()m
    cmp.b   -2(%a3),%d6
    beq.s   \lbl\()d
\lbl\()m:
    .endif
    ET_MASK \lbl\()k
    .if !\first
\lbl\()d:
    .endif
    move.l  %a5,%d5
    and.l   %d5,%d0
    move.l  %d0,(%a0)+
    or.l    %d0,%d2
.endm
.macro ET_ROWS hflip, lbl
    ET_LINE \hflip, 1, \lbl\()f
    moveq   #6,%d1
\lbl\()r:
    ET_LINE \hflip, 0, \lbl\()l
    dbra    %d1,\lbl\()r
    bra.w   et_done
.endm
edge_tile:
    movem.l %d2-%d7/%a2-%a6,-(%sp)
    move.l  48(%sp),%a0
    move.l  52(%sp),%a1
    move.w  58(%sp),%a6
    move.w  62(%sp),%d0
    move.l  64(%sp),%a2
    move.l  68(%sp),%a3
    move.w  74(%sp),%d7
    lea     mask_tab(%pc),%a4
    moveq   #0,%d2
    moveq   #-1,%d4
    moveq   #0,%d3
    btst    #1,%d0
    beq.s   1f
    move.l  #0xf0f0f0f0,%d4
    moveq   #-1,%d3
1:  btst    #0,%d0
    bne.w   et_h
    ET_ROWS 0, etn
et_h:
    ET_ROWS 1, eth
et_done:
    move.l  %d2,%d0
    movem.l (%sp)+,%d2-%d7/%a2-%a6
    rts
    .globl cut_same
    .align 2
.macro CS_CLIP l, r, lbl
    cmp.w   \r,\l
    bgt.s   \lbl\()e
    cmp.w   %d4,\r
    blt.s   \lbl\()e
    cmp.w   %d5,\l
    bgt.s   \lbl\()e
    cmp.w   %d4,\l
    bge.s   \lbl\()a
    move.w  %d4,\l
\lbl\()a:
    cmp.w   %d5,\r
    ble.s   \lbl\()d
    move.w  %d5,\r
    bra.s   \lbl\()d
\lbl\()e:
    move.w  #0x100,\l
    moveq   #0,\r
\lbl\()d:
.endm
cut_same:
    movem.l %d2-%d6/%a2,-(%sp)
    move.l  28(%sp),%a0
    move.l  32(%sp),%a1
    move.l  36(%sp),%a2
    move.w  42(%sp),%d4
    move.w  %d4,%d5
    addq.w  #7,%d5
    moveq   #7,%d6
cs_l:
    moveq   #0,%d0
    move.b  (%a0),%d0
    moveq   #0,%d1
    move.b  8(%a0),%d1
    addq.l  #1,%a0
    moveq   #0,%d2
    move.b  (%a1)+,%d2
    moveq   #0,%d3
    move.b  (%a2)+,%d3
    cmp.w   %d0,%d2
    bne.s   1f
    cmp.w   %d1,%d3
    beq.s   cs_n
1:  CS_CLIP %d0, %d1, csa
    CS_CLIP %d2, %d3, csb
    cmp.w   %d0,%d2
    bne.s   cs_no
    cmp.w   %d1,%d3
    bne.s   cs_no
cs_n:
    dbra    %d6,cs_l
    moveq   #1,%d0
    bra.s   cs_x
cs_no:
    moveq   #0,%d0
cs_x:
    movem.l (%sp)+,%d2-%d6/%a2
    rts

    .equ PR_GR, 0
    .equ PR_DR, 4
    .equ PR_SH, 8
    .equ PR_WL, 12
    .equ PR_WR, 16
    .equ PR_PS, 20
    .equ PR_CUR, 24
    .equ PR_CUR2, 28
    .equ PR_VT, 32
    .equ PF_ESLOTS, 192
    .equ PF_EWORDS, 6
    .equ PR_ET, 36
    .equ PR_EW, 40
    .equ PR_EU, 44
    .equ PR_STAGE, 48
    .equ PR_COMPOSED, 52
    .equ PR_CB, 56
    .equ PR_RS, 60
    .equ PR_ROOM, 64
    .equ PR_QROOM, 68
    .equ PR_RV, 70
    .equ PR_RN, 72
    .equ PR_CK, 74
    .equ PR_CGN, 76
    .equ PR_SU, 77
    .equ PR_ECUR, 78
    .equ PR_EN, 79
    .equ PR_ECELLS, 80
    .equ PR_EKEEP, 81
    .equ PR_ST, 82
    .equ PR_HXR, 84
    .equ PR_D, 86
    .equ PR_QY, 88
    .equ PR_JA, 90
    .equ PR_JB, 92
    .equ PR_WA, 94
    .equ PR_WZ, 96
    .equ PR_KA, 98
    .equ PR_KB, 100
    .equ PR_FL, 102
    .equ PR_ATTR, 104
    .equ PR_ECNT, 106
    .equ PR_CGEN, 108
    .equ PR_L, 112
    .equ PR_QT, 116
    .equ PR_KEY, 120
    .equ PR_K, 122
    .equ PR_S, 124
    .equ PR_CMAX, 126
    .equ PR_CBI, 128
    .equ PR_CKEY, 132
    .equ PR_CUSED, 136
    .equ PR_CANON0, 140
    .equ PR_LI6, 144
    .equ PR_FRAME, 146
    .equ PW_FULL, 1

.macro PM_M m, off, la=%a2, ra=%a6, xr=%d2
    moveq   #0,%d0
    move.b  \off(\la),%d0
    moveq   #0,%d1
    move.b  \off(\ra),%d1
    sub.w   \xr,%d1
    bmi.s   8f
    sub.w   \xr,%d0
    bgt.s   3f
    cmp.w   #7,%d1
    bge.s   7f
    add.w   %d1,%d1
    add.w   %d1,%d1
    move.l  32(%a4,%d1.w),\m
    bra.s   9f
3:  cmp.w   %d1,%d0
    bgt.s   8f
    cmp.w   #7,%d0
    bgt.s   8f
    add.w   %d0,%d0
    add.w   %d0,%d0
    move.l  0(%a4,%d0.w),\m
    cmp.w   #7,%d1
    bge.s   9f
    add.w   %d1,%d1
    add.w   %d1,%d1
    and.l   32(%a4,%d1.w),\m
    bra.s   9f
7:  moveq   #-1,\m
    bra.s   9f
8:  moveq   #0,\m
9:
.endm
.macro PM_CMP m, off, ne
    move.b  \off(%a2),%d0
    cmp.b   \off(%a0),%d0
    bne.s   5f
    move.b  \off(%a6),%d0
    cmp.b   \off(%a1),%d0
    beq.s   6f
5:  PM_M    %d0, \off
    cmp.l   \m,%d0
    bne.w   \ne
6:
.endm
.macro PM_ROW vf, hf, dith, even, m
    .if \vf
    move.l  -(%a1),%d0
    .else
    move.l  (%a1)+,%d0
    .endif
    .if \hf
    ror.w   #8,%d0
    swap    %d0
    ror.w   #8,%d0
    move.l  %d0,%d1
    andi.l  #0x0f0f0f0f,%d0
    lsl.l   #4,%d0
    lsr.l   #4,%d1
    andi.l  #0x0f0f0f0f,%d1
    or.l    %d1,%d0
    .endif
    .if \dith
    .if \even
    andi.l  #0xf0f0f0f0,%d0
    .else
    andi.l  #0x0f0f0f0f,%d0
    .endif
    .endif
    and.l   \m,%d0
    move.l  %d0,(%a0)+
    or.l    %d0,%d2
.endm
.macro PM_CUT vf, hf, dith
    PM_ROW  \vf, \hf, \dith, 1, %d3
    PM_ROW  \vf, \hf, \dith, 0, %d3
    PM_ROW  \vf, \hf, \dith, 1, %d4
    PM_ROW  \vf, \hf, \dith, 0, %d4
    PM_ROW  \vf, \hf, \dith, 1, %d5
    PM_ROW  \vf, \hf, \dith, 0, %d5
    PM_ROW  \vf, \hf, \dith, 1, %d6
    PM_ROW  \vf, \hf, \dith, 0, %d6
    bra.w   pr_cut_done
.endm

    .section .text.pf_rowasm,"ax",@progbits
    .weak   pf_acanon, pf_aflush, pf_aislow, pf_aeslow
    .globl pf_rowasm
    .align 2
pf_rowasm:
    movem.l %d2-%d7/%a2-%a6,-(%sp)
    move.l  48(%sp),%a5
    lea     mask_tab,%a4
    move.l  PR_DR(%a5),%a3
    move.w  PR_JA(%a5),%d7
pr_col:
    cmp.w   PR_JB(%a5),%d7
    bgt.w   pr_done
    cmp.w   PR_WA(%a5),%d7
    bne.s   pr_edge
    cmp.w   PR_WZ(%a5),%d7
    bgt.s   pr_edge
    bsr.w   pr_inside
    tst.w   %d0
    bne.w   pr_full
    bra.w   pr_next

pr_edge:
    move.w  %d7,%d0
    sub.w   PR_D(%a5),%d0
    andi.w  #31,%d0
    move.w  %d0,%d1
    andi.w  #1,%d1
    move.w  %d1,PR_K(%a5)
    lsr.w   #1,%d0
    btst    #0,PR_FL+1(%a5)
    beq.s   1f
    neg.w   %d0
    add.w   #15,%d0
1:  add.w   %d0,%d0
    move.l  PR_GR(%a5),%a0
    move.w  0(%a0,%d0.w),%d0
    beq.w   pr_next
    btst    #0,PR_FL+1(%a5)
    beq.s   2f
    eori.w  #0x80,%d0
2:  move.w  %d0,PR_KEY(%a5)
    addq.b  #1,PR_ECELLS(%a5)
    move.w  %d7,%d2
    lsl.w   #3,%d2
    add.w   PR_HXR(%a5),%d2
    move.l  PR_WL(%a5),%a2
    move.l  PR_WR(%a5),%a6
    btst    #5,PR_FL+1(%a5)
    bne.w   pr_edge8
    PM_M    %d3, 0
    PM_M    %d4, 2
    PM_M    %d5, 4
    PM_M    %d6, 6
    tst.b   PR_EKEEP(%a5)
    beq.w   pr_cutnew
    move.l  PR_PS(%a5),%a2
    lea     8(%a2),%a6
    move.l  PR_WL(%a5),%a0
    move.l  PR_WR(%a5),%a1
    PM_CMP  %d3, 0, pr_cutnew
    PM_CMP  %d4, 2, pr_cutnew
    PM_CMP  %d5, 4, pr_cutnew
    PM_CMP  %d6, 6, pr_cutnew
pr_same:
    move.w  %d7,%d1
    add.w   %d1,%d1
    move.l  PR_SH(%a5),%a0
    move.w  2(%a0,%d1.w),%d0
    move.w  %d0,2(%a3,%d1.w)
    beq.w   pr_next
    bsr.w   pr_eslot
    bra.w   pr_next

pr_edge8:
    move.w  %d2,%d4
    tst.b   PR_EKEEP(%a5)
    beq.w   pr_cutnew
    move.l  PR_PS(%a5),%a0
    lea     8(%a0),%a1
    moveq   #7,%d6
pr_e8l:
    PM_M    %d3, 0, %a2, %a6, %d4
    PM_M    %d5, 0, %a0, %a1, %d4
    cmp.l   %d3,%d5
    bne.w   pr_cutnew
    addq.l  #1,%a2
    addq.l  #1,%a6
    addq.l  #1,%a0
    addq.l  #1,%a1
    dbra    %d6,pr_e8l
    bra.w   pr_same
pr_cutnew:
    move.l  PR_COMPOSED(%a5),%a0
    move.b  (%a0),%d0
    cmp.b   PR_CMAX(%a5),%d0
    bcc.w   pr_slow
    tst.w   PR_QROOM(%a5)
    bmi.w   pr_slow
    moveq   #32,%d0
    cmp.l   PR_ROOM(%a5),%d0
    bgt.w   pr_slow
    moveq   #0,%d0
    move.b  PR_ECUR(%a5),%d0
    move.w  %d0,%d1
    andi.w  #31,%d1
    lsr.w   #5,%d0
3:  cmp.w   #PF_EWORDS,%d0
    bge.w   pr_slow
    move.w  %d0,%d2
    add.w   %d2,%d2
    add.w   %d2,%d2
    move.l  PR_EU(%a5),%a0
    move.l  0(%a0,%d2.w),%a1
    move.l  PR_EW(%a5),%a0
    move.l  0(%a0,%d2.w),%d2
    move.l  %a1,-(%sp)
    or.l    (%sp)+,%d2
    not.l   %d2
    lsr.l   %d1,%d2
    bne.s   4f
    addq.w  #1,%d0
    moveq   #0,%d1
    bra.s   3b
4:  btst    #0,%d2
    bne.s   5f
    lsr.l   #1,%d2
    addq.w  #1,%d1
    bra.s   4b
5:  lsl.w   #5,%d0
    add.w   %d1,%d0
    move.w  %d0,PR_S(%a5)
    move.w  PR_KEY(%a5),%d0
    andi.w  #0x3f,%d0
    cmp.w   PR_CK(%a5),%d0
    bne.s   6f
    move.l  PR_CGEN(%a5),%a0
    move.b  (%a0),%d1
    cmp.b   PR_CGN(%a5),%d1
    beq.s   7f
6:  move.l  PR_CBI(%a5),%a0
    moveq   #0,%d1
    move.b  0(%a0,%d0.w),%d1
    beq.s   8f
    subq.w  #1,%d1
    add.w   %d1,%d1
    move.l  PR_CKEY(%a5),%a0
    move.w  PR_LI6(%a5),%d2
    or.w    %d0,%d2
    cmp.w   0(%a0,%d1.w),%d2
    bne.s   8f
    move.l  PR_CUSED(%a5),%a0
    move.w  PR_FRAME(%a5),0(%a0,%d1.w)
    lsl.w   #6,%d1
    move.l  PR_CANON0(%a5),%a0
    adda.w  %d1,%a0
    move.l  %a0,PR_CB(%a5)
    move.w  %d0,PR_CK(%a5)
    move.l  PR_CGEN(%a5),%a0
    move.b  (%a0),PR_CGN(%a5)
    bra.s   7f
8:  move.l  %d0,-(%sp)
    jsr     pf_acanon
    addq.l  #4,%sp
7:  move.l  PR_CB(%a5),%a1
    move.w  PR_KEY(%a5),%d1
    move.w  PR_K(%a5),%d0
    btst    #7,%d1
    beq.s   1f
    eori.w  #1,%d0
1:  add.w   %d0,%d0
    move.w  PR_QY(%a5),%d2
    btst    #6,%d1
    beq.s   2f
    eori.w  #1,%d2
2:  or.w    %d2,%d0
    lsl.w   #5,%d0
    adda.w  %d0,%a1
    addq.w  #1,PR_ECNT(%a5)
    move.l  PR_COMPOSED(%a5),%a0
    moveq   #0,%d0
    move.b  (%a0),%d0
    lsl.w   #8,%d0
    moveq   #0,%d2
    move.b  PR_SU(%a5),%d2
    lsl.w   #5,%d2
    add.w   %d2,%d0
    move.l  PR_STAGE(%a5),%a0
    adda.w  %d0,%a0
    move.l  %a0,%a6
    btst    #5,PR_FL+1(%a5)
    bne.w   pr_cut8
    moveq   #0,%d0
    btst    #7,%d1
    beq.s   3f
    moveq   #4,%d0
3:  btst    #6,%d1
    beq.s   4f
    addq.w  #2,%d0
    lea     32(%a1),%a1
4:  btst    #1,PR_FL+1(%a5)
    beq.s   5f
    addq.w  #1,%d0
5:  moveq   #0,%d2
    add.w   %d0,%d0
    lea     pr_cuts(%pc),%a2
    move.w  0(%a2,%d0.w),%d0
    jmp     0(%a2,%d0.w)
pr_cuts:
    .word   pr_c0-pr_cuts, pr_c1-pr_cuts, pr_c2-pr_cuts, pr_c3-pr_cuts
    .word   pr_c4-pr_cuts, pr_c5-pr_cuts, pr_c6-pr_cuts, pr_c7-pr_cuts
pr_c0: PM_CUT 0, 0, 0
pr_c1: PM_CUT 0, 0, 1
pr_c2: PM_CUT 1, 0, 0
pr_c3: PM_CUT 1, 0, 1
pr_c4: PM_CUT 0, 1, 0
pr_c5: PM_CUT 0, 1, 1
pr_c6: PM_CUT 1, 1, 0
pr_c7: PM_CUT 1, 1, 1
pr_cut8:
    moveq   #0,%d2
    btst    #7,%d1
    bne.w   pr_cut8e
    btst    #1,PR_FL+1(%a5)
    bne.w   pr_cut8e
    move.l  %a6,-(%sp)
    move.l  PR_WL(%a5),%a2
    move.l  PR_WR(%a5),%a6
    moveq   #7,%d6
    btst    #6,%d1
    bne.s   pr_c8v
pr_c8n:
    PM_M    %d3, 0, %a2, %a6, %d4
    move.l  (%a1)+,%d0
    and.l   %d3,%d0
    move.l  %d0,(%a0)+
    or.l    %d0,%d2
    addq.l  #1,%a2
    addq.l  #1,%a6
    dbra    %d6,pr_c8n
    move.l  (%sp)+,%a6
    bra.w   pr_cut_done
pr_c8v:
    lea     32(%a1),%a1
pr_c8vl:
    PM_M    %d3, 0, %a2, %a6, %d4
    move.l  -(%a1),%d0
    and.l   %d3,%d0
    move.l  %d0,(%a0)+
    or.l    %d0,%d2
    addq.l  #1,%a2
    addq.l  #1,%a6
    dbra    %d6,pr_c8vl
    move.l  (%sp)+,%a6
    bra.w   pr_cut_done
pr_cut8e:
    move.w  %d4,%d0
    ext.l   %d0
    move.l  %d0,-(%sp)
    move.l  PR_WR(%a5),-(%sp)
    move.l  PR_WL(%a5),-(%sp)
    moveq   #0,%d0
    btst    #7,%d1
    beq.s   1f
    moveq   #1,%d0
1:  btst    #1,PR_FL+1(%a5)
    beq.s   2f
    addq.w  #2,%d0
2:  move.l  %d0,-(%sp)
    moveq   #4,%d0
    btst    #6,%d1
    beq.s   3f
    moveq   #-4,%d0
    lea     28(%a1),%a1
3:  move.l  %d0,-(%sp)
    move.l  %a1,-(%sp)
    move.l  %a0,-(%sp)
    jsr     edge_tile
    lea     28(%sp),%sp
    move.l  %d0,%d2
pr_cut_done:
    move.w  %d7,%d1
    add.w   %d1,%d1
    tst.l   %d2
    bne.s   1f
    clr.w   2(%a3,%d1.w)
    bra.w   pr_next
1:  move.w  PR_S(%a5),%d0
    move.w  %d0,%d1
    lsr.w   #5,%d1
    add.w   %d1,%d1
    add.w   %d1,%d1
    move.l  PR_EW(%a5),%a0
    adda.w  %d1,%a0
    move.l  (%a0),%d2
    bset    %d0,%d2
    move.l  %d2,(%a0)
    move.w  %d0,%d1
    addq.w  #1,%d1
    move.b  %d1,PR_ECUR(%a5)
    addq.b  #1,PR_EN(%a5)
    move.w  %d0,%d1
    lsr.w   #3,%d1
    add.w   %d1,%d1
    move.l  PR_ET(%a5),%a0
    move.w  0(%a0,%d1.w),%d3
    andi.w  #7,%d0
    add.w   %d0,%d3
    move.w  PR_RN(%a5),%d0
    beq.s   2f
    move.w  PR_RV(%a5),%d1
    add.w   %d0,%d1
    cmp.w   %d3,%d1
    bne.s   2f
    move.l  PR_RS(%a5),%a0
    lsl.w   #5,%d0
    adda.w  %d0,%a0
    cmpa.l  %a0,%a6
    bne.s   2f
    addq.w  #1,PR_RN(%a5)
    bra.s   3f
2:  jsr     pf_aflush
    move.l  %a6,PR_RS(%a5)
    move.w  %d3,PR_RV(%a5)
    move.w  #1,PR_RN(%a5)
3:  moveq   #32,%d0
    sub.l   %d0,PR_ROOM(%a5)
    addq.b  #1,PR_SU(%a5)
    cmp.b   #8,PR_SU(%a5)
    bne.s   4f
    clr.b   PR_SU(%a5)
    move.l  PR_COMPOSED(%a5),%a0
    addq.b  #1,(%a0)
4:  or.w    PR_ATTR(%a5),%d3
    move.w  %d7,%d1
    add.w   %d1,%d1
    move.w  %d3,2(%a3,%d1.w)
    bra.w   pr_next

pr_slow:
    move.w  %d7,%d0
    ext.l   %d0
    move.l  %d0,-(%sp)
    move.w  %d7,%d0
    lsl.w   #3,%d0
    add.w   PR_HXR(%a5),%d0
    ext.l   %d0
    move.l  %d0,-(%sp)
    moveq   #0,%d0
    move.w  PR_K(%a5),%d0
    move.l  %d0,-(%sp)
    moveq   #0,%d0
    move.w  PR_KEY(%a5),%d0
    move.l  %d0,-(%sp)
    jsr     pf_aeslow
    lea     16(%sp),%sp
    tst.w   %d0
    bne.s   pr_full
pr_next:
    addq.w  #1,%d7
    bra.w   pr_col
pr_full:
    ori.w   #PW_FULL,PR_ST(%a5)
pr_done:
    movem.l (%sp)+,%d2-%d7/%a2-%a6
    rts

pr_eslot:
    andi.w  #0x7ff,%d0
    move.l  PR_ET(%a5),%a0
    moveq   #0,%d1
1:  move.w  %d0,%d2
    sub.w   (%a0)+,%d2
    cmp.w   #8,%d2
    bcs.s   2f
    addq.w  #8,%d1
    cmp.w   #PF_ESLOTS,%d1
    blt.s   1b
    rts
2:  add.w   %d2,%d1
    move.w  %d1,%d0
    lsr.w   #5,%d0
    add.w   %d0,%d0
    add.w   %d0,%d0
    move.l  PR_EW(%a5),%a0
    adda.w  %d0,%a0
    move.l  (%a0),%d2
    bset    %d1,%d2
    move.l  %d2,(%a0)
    rts

pr_inside:
1:  cmp.w   PR_WZ(%a5),%d7
    bgt.w   pr_iend
    cmp.w   PR_KA(%a5),%d7
    bne.s   2f
    move.w  PR_KB(%a5),%d0
    sub.w   %d7,%d0
    move.w  %d7,%d1
    add.w   %d1,%d1
    move.l  PR_SH(%a5),%a0
    lea     2(%a0,%d1.w),%a0
    lea     2(%a3,%d1.w),%a1
3:  move.w  (%a0)+,(%a1)+
    dbra    %d0,3b
    move.w  PR_KB(%a5),%d7
    addq.w  #1,%d7
    bra.s   1b
2:  move.w  %d7,%d0
    sub.w   PR_D(%a5),%d0
    andi.w  #31,%d0
    move.w  %d0,%d6
    andi.w  #1,%d6
    lsr.w   #1,%d0
    btst    #0,PR_FL+1(%a5)
    beq.s   4f
    neg.w   %d0
    add.w   #15,%d0
4:  add.w   %d0,%d0
    move.l  PR_GR(%a5),%a0
    move.w  0(%a0,%d0.w),%d5
    bne.s   5f
    move.w  %d7,%d0
    addq.w  #2,%d0
    sub.w   %d6,%d0
    move.w  PR_KA(%a5),%d1
    cmp.w   %d7,%d1
    ble.s   6f
    cmp.w   %d0,%d1
    bge.s   6f
    move.w  %d1,%d7
    bra.s   1b
6:  move.w  %d0,%d7
    bra.w   1b
5:  btst    #0,PR_FL+1(%a5)
    beq.s   7f
    eori.w  #0x80,%d5
7:  moveq   #0,%d4
    move.l  PR_CUR(%a5),%a2
    btst    #1,PR_FL+1(%a5)
    beq.s   8f
    move.w  %d5,%d0
    add.w   %d0,%d0
    eor.w   %d5,%d0
    andi.w  #0x80,%d0
    beq.s   8f
    move.w  #0x0800,%d4
    move.l  PR_CUR2(%a5),%a2
8:  move.w  %d5,%d0
    andi.w  #0x3f,%d0
    add.w   %d0,%d0
    add.w   %d0,%d0
    adda.w  %d0,%a2
    move.w  %d5,%d0
    lsr.w   #6,%d0
    andi.w  #3,%d0
    add.w   %d0,%d0
    add.w   PR_QY(%a5),%d0
    add.w   %d0,%d0
    move.l  PR_QT(%a5),%a6
    adda.w  %d0,%a6
    move.w  %d5,%d0
    andi.w  #0x40,%d0
    lsl.w   #6,%d0
    move.w  %d5,%d1
    andi.w  #0x80,%d1
    lsl.w   #4,%d1
    or.w    %d1,%d0
    or.w    PR_ATTR(%a5),%d0
    eor.w   %d4,%d0
    move.w  %d0,%d3
9:  cmp.w   #2,%d6
    bge.w   1b
    cmp.w   PR_WZ(%a5),%d7
    bgt.w   1b
    cmp.w   PR_KA(%a5),%d7
    beq.w   1b
    moveq   #0,%d1
    move.b  0(%a6,%d6.w),%d1
    moveq   #0,%d0
    move.b  0(%a2,%d1.w),%d0
    bne.s   10f
    move.w  %d7,%d0
    ext.l   %d0
    move.l  %d0,-(%sp)
    moveq   #0,%d0
    move.w  %d4,%d0
    move.l  %d0,-(%sp)
    move.l  %d1,-(%sp)
    moveq   #0,%d0
    move.w  %d5,%d0
    move.l  %d0,-(%sp)
    jsr     pf_aislow
    lea     16(%sp),%sp
    cmp.w   #0x100,%d0
    beq.s   pr_ifull
    tst.w   %d0
    beq.s   11f
    moveq   #0,%d1
    move.b  0(%a6,%d6.w),%d1
    move.b  %d0,0(%a2,%d1.w)
10: cmp.b   #0xff,%d0
    beq.s   11f
    subq.w  #1,%d0
    move.w  %d0,%d1
    lsr.w   #3,%d1
    add.w   %d1,%d1
    move.l  PR_VT(%a5),%a0
    move.w  0(%a0,%d1.w),%d1
    andi.w  #7,%d0
    add.w   %d1,%d0
    or.w    %d3,%d0
    move.w  %d7,%d1
    add.w   %d1,%d1
    move.w  %d0,2(%a3,%d1.w)
11: addq.w  #1,%d6
    addq.w  #1,%d7
    bra.w   9b
pr_iend:
    move.w  PR_WZ(%a5),%d7
    moveq   #0,%d0
    rts
pr_ifull:
    moveq   #1,%d0
    rts

    .globl pf_rowdiff
    .align 2
pf_rowdiff:
    movem.l %d2-%d7/%a2-%a4,-(%sp)
    move.l  40(%sp),%a3
    move.l  44(%sp),%a0
    move.l  48(%sp),%a1
    move.w  54(%sp),%d2
    move.w  58(%sp),%d3
    move.w  62(%sp),%d4
    move.w  66(%sp),%d5
    move.l  #0x00010001,(%a3)
    clr.l   4(%a3)
    clr.w   8(%a3)
    tst.w   %d3
    beq.s   rd_nb
    move.w  %d5,%d6
    sub.w   %d4,%d6
    blt.s   rd_nb2
    move.w  %d4,%d7
    add.w   %d7,%d7
    lea     2(%a0,%d7.w),%a2
    lea     2(%a1,%d7.w),%a4
    moveq   #-1,%d0
rd_bf:
    move.w  %d0,(%a2)+
    move.w  %d0,(%a4)+
    dbra    %d6,rd_bf
rd_nb2:
    move.w  %d4,%d7
    moveq   #0,%d6
    bsr.s   rd_half
    move.w  %d5,%d2
    addq.w  #2,%d2
    moveq   #32,%d7
    moveq   #2,%d6
    bsr.s   rd_half
    moveq   #0,%d0
    move.l  44(%sp),%a0
    move.w  %d4,%d1
    bmi.s   rd_a2
rd_a1:
    or.w    (%a0)+,%d0
    dbra    %d1,rd_a1
rd_a2:
    move.w  %d5,%d1
    addq.w  #2,%d1
    move.l  44(%sp),%a0
    add.w   %d1,%d1
    add.w   %d1,%a0
    move.w  #32,%d2
    sub.w   %d5,%d2
    subq.w  #2,%d2
    blt.s   rd_ao
rd_a3:
    or.w    (%a0)+,%d0
    dbra    %d2,rd_a3
    bra.s   rd_ao
rd_nb:
    moveq   #32,%d7
    moveq   #0,%d6
    bsr.s   rd_half
    moveq   #0,%d0
    move.l  44(%sp),%a0
    moveq   #15,%d1
rd_a4:
    or.l    (%a0)+,%d0
    dbra    %d1,rd_a4
    move.l  %d0,%d1
    swap    %d1
    or.w    %d1,%d0
    or.w    (%a0),%d0
rd_ao:
    move.w  %d0,10(%a3)
    movem.l (%sp)+,%d2-%d7/%a2-%a4
    rts

rd_half:
    move.w  %d7,%d1
    sub.w   %d2,%d1
    blt.s   rdh_end
    move.w  %d2,%d0
    add.w   %d0,%d0
    lea     0(%a0,%d0.w),%a2
    lea     0(%a1,%d0.w),%a4
    move.w  %d1,%d0
rdh_f:
    cmpm.w  (%a2)+,(%a4)+
    dbne    %d1,rdh_f
    beq.s   rdh_end
    subq.l  #2,%a2
    move.l  %a2,%d1
    sub.l   %a0,%d1
    lsr.w   #1,%d1
    move.w  %d1,0(%a3,%d6.w)
    move.w  %d7,%d0
    add.w   %d0,%d0
    lea     0(%a0,%d0.w),%a2
    lea     0(%a1,%d0.w),%a4
rdh_b:
    move.w  (%a2),%d0
    cmp.w   (%a4),%d0
    bne.s   rdh_got
    subq.l  #2,%a2
    subq.l  #2,%a4
    bra.s   rdh_b
rdh_got:
    move.l  %a2,%d0
    sub.l   %a0,%d0
    lsr.w   #1,%d0
    move.w  %d0,4(%a3,%d6.w)
    sub.w   %d1,%d0
    addq.w  #1,%d0
    add.w   %d0,8(%a3)
rdh_end:
    rts

    .globl pf_rowcopy
    .align 2
pf_rowcopy:
    move.l  4(%sp),%a0
    move.l  8(%sp),%a1
    move.w  14(%sp),%d0
    subq.w  #1,%d0
1:  move.w  (%a1)+,(%a0)+
    dbra    %d0,1b
    rts

    .globl pearl_rows
    .align 2
pearl_rows:
    move.l  %d2,-(%sp)
    move.l  8(%sp),%a1
    move.l  12(%sp),%a0
    move.w  22(%sp),%d1
    move.w  #28,%d2
    move.l  %a2,-(%sp)
    move.l  20(%sp),%a2
    move.l  %d3,-(%sp)
    moveq   #18,%d3
pr_t:
    .rept 8
    move.b  (%a2)+,%d0
    add.b   %d1,%d0
    and.w   %d2,%d0
    move.l  0(%a0,%d0.w),(%a1)+
    .endr
    dbra    %d3,pr_t
    move.l  (%sp)+,%d3
    move.l  (%sp)+,%a2
    move.l  (%sp)+,%d2
    rts

    .globl pf_hsfill
    .align 2
pf_hsfill:
    move.l  4(%sp),%a0
    move.w  10(%sp),%d0
    move.l  12(%sp),%a1
    move.w  18(%sp),%d1
    and.w   #31,%d1
    tst.w   22(%sp)
    beq.s   hf_line
    moveq   #75,%d2
hf_p:
    move.b  0(%a1,%d1.w),%d3
    ext.w   %d3
    neg.w   %d3
    add.w   %d0,%d3
    move.w  %d3,(%a0)+
    move.w  %d3,(%a0)+
    addq.w  #2,%d1
    and.w   #31,%d1
    dbra    %d2,hf_p
    rts
hf_line:
    move.w  #151,%d2
hf_l:
    move.b  0(%a1,%d1.w),%d3
    ext.w   %d3
    neg.w   %d3
    add.w   %d0,%d3
    move.w  %d3,(%a0)+
    addq.w  #1,%d1
    and.w   #31,%d1
    dbra    %d2,hf_l
    rts
