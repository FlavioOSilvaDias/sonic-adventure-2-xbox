# The port's compiler: Clang's flags for the tree's C, for 32-bit x86, as
# nxdk compiles for the Xbox, so that the PC build and the Xbox build
# compile the same C the same way (XBOX.md#how-the-port-is-made). pc.mk
# reads this file for the port's goals alone, and no SHC or GCC object
# depends on it

# PC_CC is the compiler. Only Clang is supported: nxdk builds with it
PC_CC ?= clang
# Clang's own headers, stddef.h and stdarg.h among them, which -nostdinc
# leaves out
PC_RESOURCE := $(shell $(PC_CC) -print-resource-dir 2> /dev/null)/include

# PC_TARGET is the Xbox's CPU, the Pentium III, and the images' format.
# Floating arithmetic takes SSE, not x87, whose wider registers would give
# other values than the SH-4's single precision (XBOX.md#architecture)
PC_TARGET := --target=i386-elf -march=pentium3 -msse -mfpmath=sse
# The images are ELF, which ld.lld links at fixed addresses, as make dc
# links its own. The host that loads them on the Xbox is nxdk's PE, which
# calls them by cdecl and keeps its stack 4-byte aligned, so their code
# assumes no more and realigns where it needs to
PC_TARGET += -mstack-alignment=4 -mstackrealign
# C17 with GNU's extensions, as make dc reads it
PC_TARGET += -std=gnu17
# No host header and no library function for a builtin, as nxdk compiles:
# the C library is the SDK's, and the port's
PC_TARGET += -ffreestanding -fno-builtin -nostdinc -isystem $(PC_RESOURCE)
# the port's headers, xbox/include/, which machine.h and ninja.h take under
# XBOX, as system headers, which tools/floats.py leaves as they are
PC_TARGET += -isystem xbox/include
# a long double is 8 bytes, as on runtime64's route (sdk/include/multiprec.h)
PC_TARGET += -mlong-double-64
# DWARF, for the tools and a debugger
PC_TARGET += -g -gdwarf-4 $(call quoted,-fdebug-prefix-map=$(CURDIR)=.)
# NONMATCHING's guards hold the ports' side of the C, so the x86 build takes
# each of them, and XBOX the port's own. It takes no DREAMCAST, whose guards
# hold the SH-4's instructions: their other side, the C, is the port's
# (PORTS.md#switches). pc.mk's pc_double defines double as float where
# SHC's flags make it a float; clang's stddef.h would then define
# max_align_t with "long float", so its guard is set
PC_TARGET += -DNONMATCHING -DXBOX -DNDEBUG -D__CLANG_MAX_ALIGN_T_DEFINED
# Clang reads the tree as make dc's GCC does: __clang__ undefined, since the
# tree's #ifdef __clang__ declarations serve clang-tidy's reading of the
# shipped side, and a GNU C compiler
PC_TARGET += -U__clang__ -fgnuc-version=4.2.1

# PC_ZEROS_IN_DATA and PC_AS_SHC keep what config/gcc.mk's GCC_ZEROS_IN_DATA
# and GCC_AS_SHC keep, each for the reason config/gcc.mk gives it
PC_ZEROS_IN_DATA := -fno-zero-initialized-in-bss
PC_AS_SHC := -fno-strict-aliasing -fno-delete-null-pointer-checks -fwrapv -fno-math-errno -frounding-math
# The Pentium III has no fused multiply-add, so no product fuses into a sum
# where SHC's FMAC does: a known difference from the console's values
PC_AS_SHC += -ffp-contract=off

# PC_LAYOUT keeps SHC's member layout, as config/gcc.mk's GCC_LAYOUT does,
# and GCC's bitfields
PC_LAYOUT := -fpack-struct=4 -mno-ms-bitfields -ffunction-sections

# Stage 0 reports warnings without failing on them. The link's unresolved
# names, not warnings, are its list
PC_WARNINGS := -Wall -Wno-unused -Wno-missing-braces -Wno-address -Wno-int-in-bool-context -Wno-switch \
	-Wno-unknown-pragmas -Wno-c23-extensions

# -Os, as config/gcc.mk's gcc_optimize, which keeps the images' data where
# the console has it, and -O2 for its GCC_HOT and the port's PC_PORT_HOT
PC_PORT_HOT :=
pc_optimize = $(if $(filter $(GCC_HOT) $(PC_PORT_HOT),$1),-O2,-Os)
PCFLAGS = $(PC_TARGET) $(PC_ZEROS_IN_DATA) $(PC_AS_SHC) $(PC_LAYOUT) $(PC_WARNINGS)

# PC_DC_LEFT is the C make dc's composition adds that the port leaves out:
# the SH-4's crash screen and hang watch, whose handlers and frame buffer
# the port's hosts take the place of
PC_DC_LEFT := engine/dc/crash.c engine/dc/crash_report.c engine/dc/crash_watch.c
# and SH4ZAM's own: its splash, and the turns that only the sides
# tools/xbox_sides.py leaves out call
PC_DC_LEFT += engine/dc/sh4zam_splash.c engine/dc/turn.c

# PC_SH2C is the Ninja sources whose shipped bodies have no C side the port
# compiles: the Chunk drawers, Direct, the 3D polygons and textures, the
# particles and the chunk lights. tools/sh2c.py translates each body to C
# (pc.mk), so that the port draws through Kamui's lists as the console
# does, until stage 3's renderer takes the models (XBOX.md#plan)
PC_SH2C := sdk/ninja/njCnkEasyMultiPolygon.c sdk/ninja/njCnkEasyMultiPolygonClip.c \
	sdk/ninja/njCnkEasyMultiTexture.c sdk/ninja/njCnkEasyMultiTextureClip.c sdk/ninja/njCnkEasyMultiVertexVN.c \
	sdk/ninja/njCnkEasyMultiVertexVND8.c sdk/ninja/njCnkEasyMultiVertexVND8DepthQueue.c \
	sdk/ninja/njCnkEasyMultiVertexVNDepthQueue.c sdk/ninja/njCnkEasyMultiVertexVNNF.c \
	sdk/ninja/njCnkEasyMultiVertexVNNFDepthQueue.c sdk/ninja/njCnkEasyPolygon.c sdk/ninja/njCnkEasyPolygonClip.c \
	sdk/ninja/njCnkEasyTexture.c sdk/ninja/njCnkEasyTextureClip.c sdk/ninja/njCnkEasyVertexSHV.c \
	sdk/ninja/njCnkEasyVertexSHVN.c sdk/ninja/njCnkEasyVertexV.c sdk/ninja/njCnkEasyVertexV1.c \
	sdk/ninja/njCnkEasyVertexVD8.c sdk/ninja/njCnkEasyVertexVI.c sdk/ninja/njCnkEasyVertexVN.c \
	sdk/ninja/njCnkEasyVertexVN1.c sdk/ninja/njCnkEasyVertexVND8.c sdk/ninja/njCnkEasyVertexVNNF.c \
	sdk/ninja/njCnkEasyVertexVNX.c sdk/ninja/njCnkEasyVertexVNX1.c sdk/ninja/njCnkModVertex.c \
	sdk/ninja/njCnkModelClip.c sdk/ninja/njCnkSimpleMultiPolygon.c sdk/ninja/njCnkSimpleMultiPolygonEnv.c \
	sdk/ninja/njCnkSimpleMultiTexture.c sdk/ninja/njCnkSimpleMultiTextureEnv.c \
	sdk/ninja/njCnkSimpleMultiVertexVN.c sdk/ninja/njCnkSimpleMultiVertexVND8.c \
	sdk/ninja/njCnkSimpleMultiVertexVND8DepthQueue.c sdk/ninja/njCnkSimpleMultiVertexVNDepthQueue.c \
	sdk/ninja/njCnkSimpleMultiVertexVNNF.c sdk/ninja/njCnkSimpleMultiVertexVNNFDepthQueue.c \
	sdk/ninja/njCnkSimplePolygon.c sdk/ninja/njCnkSimplePolygonClip.c sdk/ninja/njCnkSimplePolygonDb.c \
	sdk/ninja/njCnkSimplePolygonDbClip.c sdk/ninja/njCnkSimplePolygonEnv.c sdk/ninja/njCnkSimplePolygonEnvClip.c \
	sdk/ninja/njCnkSimplePolygonEnvDb.c sdk/ninja/njCnkSimplePolygonEnvDbClip.c sdk/ninja/njCnkSimpleTexture.c \
	sdk/ninja/njCnkSimpleTextureClip.c sdk/ninja/njCnkSimpleTextureD8.c sdk/ninja/njCnkSimpleTextureD8Env.c \
	sdk/ninja/njCnkSimpleTextureDb.c sdk/ninja/njCnkSimpleTextureDbClip.c sdk/ninja/njCnkSimpleTextureEnv.c \
	sdk/ninja/njCnkSimpleTextureEnvClip.c sdk/ninja/njCnkSimpleTextureEnvDb.c \
	sdk/ninja/njCnkSimpleTextureEnvDbClip.c sdk/ninja/njCnkSimpleVertexSHV.c sdk/ninja/njCnkSimpleVertexSHVN.c \
	sdk/ninja/njCnkSimpleVertexV.c sdk/ninja/njCnkSimpleVertexV1.c sdk/ninja/njCnkSimpleVertexVD8.c \
	sdk/ninja/njCnkSimpleVertexVI.c sdk/ninja/njCnkSimpleVertexVN.c sdk/ninja/njCnkSimpleVertexVN1.c \
	sdk/ninja/njCnkSimpleVertexVND8.c sdk/ninja/njCnkSimpleVertexVNI.c sdk/ninja/njCnkSimpleVertexVNNF.c \
	sdk/ninja/njCnkSimpleVertexVNS4.c sdk/ninja/njCnkSimpleVertexVNS5.c sdk/ninja/njCnkSimpleVertexVNX.c \
	sdk/ninja/njCnkSimpleVertexVNX1.c sdk/ninja/njCnkSimpleVertexVNXD8.c sdk/ninja/njCnkSimpleVertexVS4.c \
	sdk/ninja/njCnkSimpleVertexVS5.c sdk/ninja/njDCalcPoint3D2.c sdk/ninja/njDirectClipLit.c sdk/ninja/njDraw.c \
	sdk/ninja/njDrawPolygon3.c sdk/ninja/njDrawPolygon3D.c sdk/ninja/njDrawTexture3.c sdk/ninja/njLtSrcs3.c \
	sdk/ninja/njPtclPolygon.c sdk/ninja/njPtclSprite.c

# PC_SH2C_SRC is Ninja's .src files of drawers, which tools/src2inline.py
# and tools/sh2c.py translate (pc.mk): the direct drawers, the sprites and
# the store-queue copies
PC_SH2C_SRC := sdk/ninja/njDirectDraw.src sdk/ninja/njDirectDrawClip.src sdk/ninja/njMem.src sdk/ninja/njSprite.src

# PC_DROPPED is the SDK's sources that the port layer, xbox/port/, takes the
# place of, which tools/pclink.py leaves out of every image: Shinobi but its
# overlay library and the G2 bus's sources, whose reads, writes and DMA
# xbox/sdk/shinobi/'s sy_g2_*.c replace, so that the sound library,
# sdk/sound/, reaches the host's AICA; and Kamui, the PowerVR's driver,
# but the sources that build the polygon headers' words and set the
# renderer's state, which the port keeps, as xbox/port/kamui.c says
PC_KAMUI_KEPT := sdk/ninja/kmvertex_kamui_lib.c sdk/ninja/kmglobal_kamui_lib.c sdk/ninja/bgplane_kamui_lib.c \
	sdk/ninja/kmtex_kamui_lib.c sdk/ninja/fballoc_kamui_lib.c sdk/ninja/inifile_kamui_lib.c \
	sdk/ninja/kmvtxlst_kamui_lib.c
PC_SHINOBI_KEPT := sdk/shinobi/ov_main.c $(wildcard sdk/shinobi/sy_g2_*.c)
# Sofdec's player, its SFD stream and its MPEG-1 video decoder, which
# xbox/port/movie.c takes the place of. the ADX library, its sound output
# (mw_rna*), the ring joints and AHX's MPEG audio (mpeg_*) stay: the music
# and the voices play through them
PC_SOFDEC_DROPPED := $(wildcard $(addprefix sdk/sofdec/,sfd_*.c sfh_*.c mps_*.c mpv*.c mpv*.src dct*.c dct*.src \
	yuv_conv.c mwsfdip.c comb_lct.src sh_push.src muldiv.c cmptime.c sh_dmul.c) \
	$(addprefix sdk/middleware/,mwsfd*.c mwply.c rnv2*.c mwrnv2.c))
# a source xbox/ replaces, as sg_syRtc.c, stays: its object is xbox/'s
PC_DROPPED = $(filter-out $(PC_XBOX_C:xbox/%.c=%.o),$(PC_DROPPED_SDK))
PC_DROPPED_SDK := $(patsubst %.c,%.o,$(patsubst %.src,%.o,$(filter-out $(PC_SHINOBI_KEPT),$(wildcard sdk/shinobi/*.c \
	sdk/shinobi/*.src)) $(filter-out $(PC_KAMUI_KEPT),$(wildcard sdk/ninja/*_kamui_lib.c sdk/ninja/*_kamui_lib.src)) \
	$(PC_SOFDEC_DROPPED)))

# the port layer's sources, each compiled at -O2 where PC_PORT_HOT names it:
# its renderer, which reads every list a frame
PC_PORT_HOT += xbox/port/render.c
# and the Direct drawer's runs, which write the land's vertices each frame
PC_PORT_HOT += xbox/port/direct.c
# and its movie player, whose YUV422 rows are written per pixel, each
# picture
PC_PORT_HOT += xbox/port/movie.c
# the drawers, Ninja's bodies as tools/sh2c.py translates them from the
# SH-4's registers, which run for each vertex a frame: -O2 keeps those
# registers in the x86's and inlines their small callees (the console's
# samples: njDirectDrawD8 and its clipping 10 to 19% of the game's thread in
# City Escape, the Chunk kernels some 10% more)
PC_PORT_HOT += $(PC_SH2C:%=build/pc/sh2c/%) $(PC_SH2C_SRC:%.src=build/pc/sh2c/%.c)
# the placements' pass, set_step, which tests each of a stage's placements
# against the player every frame (3 to 8% in City Escape), and the world's
# draw and its collection of the land near the players
PC_PORT_HOT += src/object/set.c src/collision/world.c
