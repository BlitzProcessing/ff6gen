include $(GDK)/makefile.gen
out/src/menu.o: CFLAGS = $(FLAGS) -Os
out/src/intro.o: CFLAGS = $(FLAGS) -Os
out/src/sysfont.o: CFLAGS = $(FLAGS) -Os
out/src/battle.o: CFLAGS = $(FLAGS) -O2
out/src/btlcore.o: CFLAGS = $(FLAGS) -Os
out/src/field.o: CFLAGS = $(FLAGS) -Os
out/src/event.o: CFLAGS = $(FLAGS) -Os
out/src/world.o: CFLAGS = $(FLAGS) -Os
out/src/march.o: CFLAGS = $(FLAGS) -Os
out/src/sfx.o: CFLAGS = $(FLAGS) -Os
out/src/obj.o: CFLAGS = $(FLAGS) -O2
out/src/dlg.o: CFLAGS = $(FLAGS) -O2
out/src/music_bank.o: CFLAGS = $(FLAGS) -fno-lto
out/src/sfx_spc.o: CFLAGS = $(FLAGS) -fno-lto

release: LIBMD = out/libmd_ff6.a
out/rom.out: out/libmd_ff6.a
out/libmd_ff6.a: $(LIB)/libmd.a ../tools/sgdk_lib.py $(wildcard ../tools/sgdk_patch/xgm2/*)
	python ../tools/sgdk_lib.py $(GDK) out/libmd_ff6.a
INCS := -Iout/sgdk_lib/inc $(INCS)
$(OBJS): | out/libmd_ff6.a
out/sega.o: | out/libmd_ff6.a

LDSCRIPT ?= md.ld
$(OUT)/rom.out: $(OUT)/sega.o $(OUT)/cmd_ $(LIBMD) $(LDSCRIPT)
	$(MKDIR) -p $(dir $@)
	$(CC) -m68000 -B$(BIN) -n -T $(LDSCRIPT) -nostdlib $(OUT)/sega.o @$(OUT)/cmd_ $(LIBMD) $(LIBGCC) -o $(OUT)/rom.out -Wl,--gc-sections -Wl,--no-check-sections -Wl,--enable-non-contiguous-regions -ffunction-sections -flto -flto=auto -ffat-lto-objects -save-temps
	$(CP) $(OUT)/cmd_ $(OUT)/short_objs.txt
	$(RM) $(OUT)/cmd_
