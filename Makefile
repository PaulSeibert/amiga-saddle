# Saddle - Makefile for vbcc (m68k-amigaos target), GNU make or vmake. 68000, Kickstart 1.3+.
# Also see: smakefile (SAS/C), build.sh (bebbo GCC in Docker, also writes the test disks).
#
# Needs: vbcc with the +aos68k config (env var VBCC set as vbcc requires), vasm (vasmm68k_mot) and the AmigaOS
# NDK headers vbcc ships. On a PC: `make`. On an Amiga with vmake: `vmake`; set MKDIR = makedir and RM = delete quiet.
# Output: build/saddle (copy it and saddle.info anywhere; it needs no libraries beyond the ROM ones).
CC      = vc
AS      = vasmm68k_mot
CFLAGS  = +aos68k -cpu=68000 -c99 -O2 -DUSE_ASM_PROJECT -Isrc
ASFLAGS = -quiet -Fhunk -m68000 -x
MKDIR   = mkdir -p
RM      = rm -f

OBJS = build/main.o build/mesh.o build/fast.o build/sintab.o build/project.o build/blitline.o build/opaque.o build/opaquec.o

all: build/saddle

build/saddle: $(OBJS)
	$(CC) +aos68k -cpu=68000 -o build/saddle $(OBJS) -lamiga

build/main.o: src/main.c src/mesh.h src/fast.h
	-@$(MKDIR) build
	$(CC) $(CFLAGS) -c -o build/main.o src/main.c

build/mesh.o: src/mesh.c src/mesh.h
	-@$(MKDIR) build
	$(CC) $(CFLAGS) -c -o build/mesh.o src/mesh.c

build/fast.o: src/fast.c src/fast.h src/mesh.h
	-@$(MKDIR) build
	$(CC) $(CFLAGS) -c -o build/fast.o src/fast.c

build/sintab.o: src/sintab.c
	-@$(MKDIR) build
	$(CC) $(CFLAGS) -c -o build/sintab.o src/sintab.c

build/project.o: src/project.s
	-@$(MKDIR) build
	$(AS) $(ASFLAGS) -o build/project.o src/project.s

build/opaquec.o: src/opaque.c src/mesh.h
	-@$(MKDIR) build
	$(CC) $(CFLAGS) -c -o build/opaquec.o src/opaque.c

build/opaque.o: src/opaque.s
	-@$(MKDIR) build
	$(AS) $(ASFLAGS) -o build/opaque.o src/opaque.s

build/blitline.o: src/blitline.s
	-@$(MKDIR) build
	$(AS) $(ASFLAGS) -o build/blitline.o src/blitline.s

# src/sintab.c is committed so no Python is needed; this regenerates it (identical output).
sintab:
	python3 tools/mksin.py src/sintab.c

clean:
	$(RM) build/*.o build/saddle

.PHONY: all clean sintab
