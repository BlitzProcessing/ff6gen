OUTPUT_ARCH(m68k)
SEARCH_DIR(.)
__DYNAMIC  =  0;

MEMORY
{
	rom_lo (rx) : ORIGIN = 0x00000000, LENGTH = 0x0003F7F6
	rom (rx) : ORIGIN = 0x00040000, LENGTH = 0xDFFC0000
	ram : ORIGIN = 0xFFFF0000, LENGTH = 0x0000FFFE
}

PROVIDE (__stack = 0);

SECTIONS
{
  .text_lo 0x00000000:
  {
    KEEP(*(.text.keepboot)) *(.text) *(.text.[!z]*) *(.text.z) *(.text.z[!8]*) *(.text.z8[!0]*) *(.text.z80?*)
    _text_lo_end = .;
  } > rom_lo
  .text 0x00040000:
  {
    KEEP(*(.text.keepboot)) *(.text) *(.text.[!z]*) *(.text.z) *(.text.z[!8]*) *(.text.z8[!0]*) *(.text.z80?*)
    _dbg_text = .;
    *(.text_dbg) KEEP(*(.rodata_dbg))
    _dbg_text_end = .;
    _code_end = .;
    KEEP(*music_bank.o(.text.z80))
    KEEP(*(.sfxblob))
    *(.text.z80)
    . = ALIGN(0x4);
     __CTOR_LIST__ = .;
    LONG((__CTOR_END__ - __CTOR_LIST__) / 4 - 2)
    *(.ctors)
    LONG(0)
    __CTOR_END__ = .;
    __DTOR_LIST__ = .;
    LONG((__DTOR_END__ - __DTOR_LIST__) / 4 - 2)
    *(.dtors)
     LONG(0)
    __DTOR_END__ = .;

    *(.rodata .rodata.*)
    *(.gcc_except_table .gcc_except_table.*)

    . = ALIGN(0x4);
    __INIT_SECTION__ = . ;
    *(.init)
    SHORT (0x4E75)

    __FINI_SECTION__ = . ;
    *(.fini)
    SHORT (0x4E75)

    _etext = .;
    *(.lit)

    *(.rodata_bin)
    *(.rodata_binf)
  } > rom
  _stext = ADDR (.text) + SIZEOF (.text);

  .bss_low 0xFFFF0000 (NOLOAD) :
  {
    *(.bss.low)
    _low_end = .;
  } > ram
  ASSERT(_low_end <= 0xFFFF8000, "RAM's lower half is over 32 KB: take a buffer out of .bss_low")

  .data 0xFFFF8000 :
  AT ( ADDR (.text) + SIZEOF (.text) )
  {
    *(.got.plt) *(.got)
    *(.shdata)
    *(.data .data.*)
    *(.ramprog .ramprog.*)
    _edata = .;
  } > ram
  _sdata = SIZEOF (.data);

  .bss 0xFFFF8000 + SIZEOF (.data) :
  {
    _start = . ;
    *(.shbss)
    *(.bss .bss.[!l]*)
    *(COMMON)
  } > ram
  .bss_dbg (NOLOAD) :
  {
    _dbg_start = . ;
    *(.bss_dbg)
    _bend = . ;
  } > ram

  .pages ADDR(.text) + SIZEOF(.text) + SIZEOF(.data) : AT(ADDR(.text) + SIZEOF(.text) + SIZEOF(.data))
  {
    KEEP(*(.page7 .page7.*)) KEEP(*(.page8 .page8.*)) KEEP(*(.page9 .page9.*)) KEEP(*(.page10 .page10.*)) KEEP(*(.page11 .page11.*))
  } > rom
  ASSERT(ADDR(.pages) + SIZEOF(.pages) <= 0x400000, "the demo's ROM is over 4 MB")

  .stab 0 (NOLOAD) :
  {
    *(.stab)
  }

  .stabstr 0 (NOLOAD) :
  {
    *(.stabstr)
  }

  .eh_frame 0 (NOLOAD) :
  {
    *(.eh_frame)
  }
}

ASSERT(sfx_blob % 32768 == sfx_blob_wofs, "sfx_blob moved in its Z80 bank window: rerun tools/music/sfx_render.py")
