# The port's rules: Clang's objects for 32-bit x86, stage 0 of the port to
# the Xbox (XBOX.md#how-the-port-is-made). The Makefile reads this file for
# XBOX_GOALS alone, after dc.mk, whose lists and macros it takes: the routes,
# make dc's composition, the play sources and the body sources. No SHC or
# GCC object depends on it.
#
# make xbox-pc-test compiles the C make dc compiles, by the same routes,
# include directories and float pass, to build/pc/ at each source's path.
# Clang compiles a source with inline bodies whole: without DREAMCAST, a
# guard's other side stands in for each body, and a body with none leaves
# its function undefined, for stage 1. It assembles no .src file. It links
# nothing yet. build/pc/report.txt lists the sources that fail to compile,
# and why, so a failure doesn't stop the others
include config/pc.mk
PC_LACKS := $(shell command -v $(PC_CC) > /dev/null || echo $(PC_CC))
ifneq ($(PC_LACKS),)
$(error $(PC_LACKS): not found; the port needs Clang 21 or later)
endif

# PC_PLAY is the C sources tools/parts.py classes as play: those whose
# floats a game step reads, which keep the console's bits. PC_FLOATS is the
# float pass, which each of their objects runs, and the modules it imports.
# both were make dc's until upstream moved it to fast math
PC_PLAY := $(shell python3 -c 'import sys; sys.path[:0] = ["tools"]; import parts; found = parts.rows(); \
	print(*(s for s in sys.argv[1:] if parts.part(found, s).bin == parts.PLAY))' $(C_SOURCES))
ifneq ($(.SHELLSTATUS),0)
$(error tools/parts.py: no bin for each C source of the routes)
endif
PC_FLOATS := tools/floats.py $(wildcard tools/float_*.py) tools/csource.py tools/layout.py tools/inline.py \
	tools/config.py

# PC_SIDES holds the sources whose #ifdef NONMATCHING sides hold a speed-up
# of the Dreamcast port's, cut to the side the Xbox port takes
# (tools/xbox_sides.py), and the overlay by which Clang reads each in its
# original's place. PC_SIDES_NEW is the tool's text, its table and each
# source's, so a change of any runs it again. it leaves a file that stands,
# and an object depends on the sources its .d names, as ever
PC_SIDES := build/pc/side
PC_SIDES_STAMP := $(PC_SIDES)/stamp
PC_SIDE_SOURCES := $(shell find src sdk modules engine -name '*.[ch]')
$(PC_SIDES_STAMP): tools/xbox_sides.py config/xbox_sides.txt $(PC_SIDE_SOURCES)
	@$(call status,sides,$(PC_SIDES))
	$(Q)mkdir -p $(PC_SIDES) && python3 tools/xbox_sides.py --overlay $(PC_SIDES) && touch $@
PCFLAGS += -ivfsoverlay $(PC_SIDES)/overlay.yaml

# build/pc/P.o for each C source P.c of each route, and for each object of
# make dc's composition, its replacements' and additions', but those
# PC_DC_LEFT leaves out
PC_ROUTED_OBJ := $(patsubst build/dc/%,build/pc/%,$(DC_C_OBJ) $(DC_INLINE_OBJ))
pc_dc_from = $(word 1,$(subst :, ,$1))
pc_dc_to = $(word 2,$(subst :, ,$1))
PC_DC_PAIRS := $(foreach p,$(DC_PAIRS),$(if $(filter $(PC_DC_LEFT),$(call pc_dc_to,$p)),,$(patsubst \
	build/dc/%,build/pc/%,$(call pc_dc_from,$p)):$(call pc_dc_to,$p)))
PC_DC_OBJ := $(foreach p,$(PC_DC_PAIRS),$(call pc_dc_from,$p))

# xbox/ holds C that only the port compiles. xbox/P.c compiles to
# build/pc/P.o, in place of what any rule above would build there: P.src's
# assembly, a C source whose inline bodies have no C side, or the C make
# dc's composition puts there. The tests, the port layer, the hosts,
# xbox/engine/'s headers and the vendored libraries have rules of their own
PC_XBOX_C := $(shell find xbox \( -path xbox/test -o -path xbox/port -o -path xbox/host -o -path xbox/third_party \
	-o -path xbox/engine \) -prune -o -name '*.c' -print 2> /dev/null)
# the port layer, xbox/port/, which takes the place of PC_DROPPED's sources
# and links into 1ST_READ.BIN's image
PC_PORT_C := $(wildcard xbox/port/*.c)
PC_PORT_OBJ := $(PC_PORT_C:xbox/port/%.c=build/pc/port/%.o)
PC_XBOX_OBJ := $(PC_XBOX_C:xbox/%.c=build/pc/%.o)
PC_ROUTED_OBJ := $(filter-out $(PC_XBOX_OBJ),$(PC_ROUTED_OBJ))
PC_DC_OBJ := $(filter-out $(PC_XBOX_OBJ),$(PC_DC_OBJ))
# Stop on a source in xbox/ that replaces nothing: its object would be no
# image's
PC_UNREPLACED := $(filter-out $(ASM_SOURCES:%.src=xbox/%.c) $(C_SOURCES:%=xbox/%) \
	$(foreach p,$(DC_PAIRS),$(patsubst build/dc/%.o,xbox/%.c,$(call pc_dc_from,$p))),$(PC_XBOX_C))
ifneq ($(PC_UNREPLACED),)
$(error $(PC_UNREPLACED): replaces no .src file, C source or C make dc adds)
endif
PC_SH2C_SRC_OBJ := $(filter-out $(PC_XBOX_OBJ),$(PC_SH2C_SRC:%.src=build/pc/%.o))
PC_OBJ := $(PC_ROUTED_OBJ) $(PC_DC_OBJ) $(PC_XBOX_OBJ) $(PC_SH2C_SRC_OBJ)

# The root, searched last, lets a source of xbox/ name a header by its path
# from the root, as dc.mk's DC_INC does
PORT_INC := sdk/include,src,modules

# $(call pc,INCLUDES,FLAGS,RELEASE) compiles $< to $@ as dc.mk's gcc and
# play macros do, with Clang and PCFLAGS. Given RELEASE, the source is a
# play source: the preprocessor writes the .i, the float pass gives it SHC's
# grouping and constants for RELEASE and FLAGS, and Clang compiles the .i.
# Where -optimize=0 is among FLAGS, Clang compiles at -O0. A body source's
# polygon list declarations, dc_lists, follow its C, as under make dc. A
# compile that fails writes $@.failed, holding its log, and no object, and
# the run goes on: build/pc/report.txt gathers the failures.
# double is float where SHC's flags make it so, -fpu=single, and in the C of
# make dc's composition and xbox/, which take no SHC flags and keep make
# dc's -m4-single-only, whose double is float. runtime64 keeps its 64-bit
# double
pc_double = $(if $(or $(filter -fpu=single,$1),$(if $(strip $1),,none)),-Ddouble=float)
pc_flags = $(PCFLAGS) $(if $(filter -optimize=0,$1),-O0,$(call pc_optimize,$<)) $(call pc_double,$1) $(call gcc_defines,$1)
pc_diag := -fno-color-diagnostics -fno-caret-diagnostics
pc_unit = $(if $(dc_lists),-include $< $(dc_lists),$<)
pc = mkdir -p $(@D) && rm -f $@.failed && (LC_ALL=C $(PC_CC) $(call pc_flags,$2) $(addprefix -I,$(subst \
	$(comma), ,$1) .) $(pc_diag) -MD -MP -MT $@ -MF $(@:.o=.d) $(if $3,-E -o $(@:.o=.i) $< && python3 \
	tools/floats.py $(strip --shc $(subst R,r,$3) $(filter -fpu=single -aggressive=2,$2)) --system xbox/include \
	--system $(SH4ZAM_INCLUDE) $(@:.o=.i) $(if $(dc_lists),&& cat $(dc_lists) >> $(@:.o=.i)) && LC_ALL=C $(PC_CC) \
	$(call pc_flags,$2) $(pc_diag) -c -o $@ $(@:.o=.i),-c -o $@ $(pc_unit))) > $@.log 2>&1 || \
	(mv $@.log $@.failed; rm -f $@; true)

$(PC_OBJ): pc.mk config/pc.mk tools/xbox_sides.py config/xbox_sides.txt | $(PC_SIDES_STAMP)
-include $(PC_OBJ:.o=.d)

# Each route's C sources, by its include directories and flags, the play
# sources through the float pass
PC_XBOX_REPLACED := $(PC_XBOX_C:xbox/%=%)
define pc_route
$(patsubst %.c,build/pc/%.o,$(filter-out $(PC_PLAY) $(PC_SH2C) $(PC_XBOX_REPLACED),$($1.sources))): build/pc/%.o: %.c
	@$$(call status,clang,$$<)
	$$(Q)$$(call pc,$$($1.includes)$$(dc_body_search),$$($1.flags))
$(patsubst %.c,build/pc/%.o,$(filter-out $(PC_SH2C) $(PC_XBOX_REPLACED),$(filter $(PC_PLAY),$($1.sources)))): build/pc/%.o: \
		%.c $$(PC_FLOATS)
	@$$(call status,clang,$$< (play))
	$$(Q)$$(call pc,$$($1.includes)$$(dc_body_search),$$($1.flags),$$($1.release))
$(patsubst %.c,build/pc/%.o,$(filter $(PC_SH2C),$($1.sources))): build/pc/%.o: build/pc/sh2c/%.c
	@$$(call status,clang,$$< (sh2c))
	$$(Q)$$(call pc,$$($1.includes),$$($1.flags))
endef
$(foreach r,$(ROUTES),$(eval $(call pc_route,$r)))
# The region route's source holds REGION's value (config/compilers.mk), so
# its object is made again where the build's region changes
$(region.sources:%.c=build/pc/%.o): build/region.txt

# A source of config/pc.mk's PC_SH2C compiles from build/pc/sh2c/: its
# shipped side, which tools/shc_side.py cuts from its guards, but where
# the non-matching side is C of its own (--plain), split by
# tools/split.py, whose bodies become declarations, and then each body as
# tools/sh2c.py translates it, which writes the split C first (--split). a call's template comes from the prototypes
# of the source and the SDK's headers. njLtSrcs3.c's light loop calls
# through _nj_chunk_rgb_lt_func_, whose functions take a light
SH2C_PROTOTYPES := $(wildcard sdk/include/*.h)
SH2C_DYNAMIC := '((void (*)(NJS_LIGHT *))CALLEE)((NJS_LIGHT *)R4)'
# the store queues' area registers, QACR0 and QACR1 4 bytes on, which a
# body loads from its pool at 0xff000038, where the Xbox's flash ROM lies:
# the port's port_qacr (nj_km.h's XBOX side)
SH2C_QACR := --literal "H'FF000038=&port_qacr[0]" --declare 'extern volatile Uint32 port_qacr[2];'
$(PC_SH2C:%=build/pc/sh2c/%): build/pc/sh2c/%: % tools/xbox_sides.py config/xbox_sides.txt tools/shc_side.py tools/split.py tools/sh2c.py $(SH2C_PROTOTYPES)
	@$(call status,sh2c,$<)
	$(Q)mkdir -p $(@D)
	$(Q)python3 tools/xbox_sides.py --print $< > $(@:.c=.side.c) && \
		python3 tools/shc_side.py --plain $(@:.c=.side.c) > $(@:.c=.shc.c)
	$(Q)python3 tools/split.py $(@:.c=.shc.c) $(@:.c=.split.c) $(@:.c=_inline.src)
	$(Q)python3 tools/sh2c.py $(@:.c=.shc.c) --split $(@:.c=.split.c) --skip-defined $(@:.c=.split.c) \
		--prototypes $(@:.c=.shc.c) $(SH2C_PROTOTYPES:%=--prototypes %) --dynamic $(SH2C_DYNAMIC) \
		$(SH2C_QACR) > $@.tmp
	$(Q)mv $@.tmp $@

# A .src file of config/pc.mk's PC_SH2C_SRC compiles from build/pc/sh2c/
# too: tools/src2inline.py writes it as a C source of inline bodies, one a
# function it exports, each under its prototype from the SDK's headers, and
# tools/sh2c.py translates those. it takes no SHC flags, and the game's
# include directories, as make dc's composition does
$(PC_SH2C_SRC:%.src=build/pc/sh2c/%.c): build/pc/sh2c/%.c: %.src tools/src2inline.py tools/sh2c.py $(SH2C_PROTOTYPES)
	@$(call status,sh2c,$<)
	$(Q)mkdir -p $(@D)
	$(Q)python3 tools/src2inline.py $< $(@:.c=.inline.c) $(SH2C_PROTOTYPES:%=--header %)
	$(Q)python3 tools/sh2c.py $(@:.c=.inline.c) $(SH2C_PROTOTYPES:%=--prototypes %) $(SH2C_QACR) > $@.tmp
	$(Q)mv $@.tmp $@
$(PC_SH2C_SRC_OBJ): build/pc/%.o: build/pc/sh2c/%.c
	@$(call status,clang,$< (sh2c))
	$(Q)$(call pc,$(DC_INC))

# A body source reads its generated includes and its polygon lists as
# under make dc (dc.mk's dc_body)
define pc_body
build/pc/$(1:.c=.o): private dc_body_search := $(comma)$(call body_root,$1,build/gen)
build/pc/$(1:.c=.o): private dc_lists := build/dc/$(1:.c=.lists.c)
build/pc/$(1:.c=.o): $(call body_includes,$1,build/gen) build/dc/$(1:.c=.lists.c)
endef
$(foreach s,$(filter $(PC_ROUTED_OBJ),$(DC_BODY_OBJ:build/dc/%.o=build/pc/%.o)),$(eval $(call \
	pc_body,$(s:build/pc/%.o=%.c))))

# make dc's composition takes no SHC flags or float pass, each object from
# its own C, with the game's include directories
define pc_dc_rule
$1: $2
	@$$(call status,clang,$2)
	$$(Q)$$(call pc,$$(DC_INC))
endef
$(foreach p,$(PC_DC_PAIRS),$(if $(filter $(PC_XBOX_OBJ),$(call pc_dc_from,$p)),,$(eval $(call \
	pc_dc_rule,$(call pc_dc_from,$p),$(call pc_dc_to,$p)))))

# A source in xbox/ takes no SHC flags or float pass, as make dc's
# composition doesn't
$(PC_XBOX_OBJ): build/pc/%.o: xbox/%.c
	@$(call status,clang,$<)
	$(Q)$(call pc,$(PORT_INC))

# the port layer's objects, compiled as xbox/'s other sources are
$(PC_PORT_OBJ): build/pc/port/%.o: xbox/port/%.c xbox/port/host.h xbox/port/port.h pc.mk config/pc.mk | $(PC_SIDES_STAMP)
	@$(call status,clang,$<)
	$(Q)$(call pc,$(PORT_INC))
-include $(PC_PORT_OBJ:.o=.d)

# build/pc/report.txt counts the objects that compiled and lists each that
# failed with its first error, then the errors by kind
PC_FAILED := $(PC_OBJ:=.failed)
build/pc/report.txt: $(PC_OBJ)
	@$(call status,report,$@)
	$(Q){ echo "compiled $(words $(wildcard $(PC_OBJ))) of $(words $(PC_OBJ)) objects"; echo; \
		echo "errors by kind:"; cat /dev/null $(wildcard $(PC_FAILED)) | grep -oE 'error: .*' | \
		sed -E "s/'[^']*'/'X'/g" | sort | uniq -c | sort -rn; echo; echo "failed objects:"; \
		for f in $(wildcard $(PC_FAILED)); do echo "$${f%.failed}: $$(grep -m1 -E 'error:' $$f)"; done; } > $@
	@head -1 $@

xbox-pc-test: build/pc/report.txt

# A stage's content, which tools/content.py writes for GNU as on the SH-4,
# assembles for x86 once tools/pccontent.py takes the SH-4's leading
# underscore off its names. Its .incbin reads the disc's file from the root
PC_CONTENT_OBJ := $(CONTENT_IMAGES:%=build/pc/content/%.o)
$(PC_CONTENT_OBJ): build/pc/content/%.o: build/dc/content/%.s tools/pccontent.py pc.mk
	@$(call status,as,$@)
	$(Q)mkdir -p $(@D) && python3 tools/pccontent.py $< $(@:.o=.s) && \
		$(PC_CC) --target=i386-elf -c -o $@ $(@:.o=.s)

# CHAO's banks: the archives' objects at their fixed addresses, which
# tools/pclink.py places by build/dc/census/chao-bank-objects.ld
PC_CHAO_BANKS := build/pc/census/chao-bank-objects.o
$(PC_CHAO_BANKS): build/dc/census/chao-bank-objects.c pc.mk config/pc.mk | $(PC_SIDES_STAMP)
	@$(call status,clang,$<)
	$(Q)mkdir -p $(@D) && $(PC_CC) $(call pc_flags,) -Isdk/include -c -o $@ $<

# libmpeg2's decoder (xbox/third_party/libmpeg2/), the movies' MPEG video
# (xbox/port/movie.c), which links into 1ST_READ.BIN's image with the port
# layer. vendored C, at -O2 and without the game's warnings, as freestanding
# as the port: the SDK's stdlib.h and string.h, with NONMATCHING's size_t,
# and port/'s inttypes.h
PC_MPEG2_C := $(addprefix xbox/third_party/libmpeg2/,alloc.c header.c decode.c slice.c motion_comp.c idct.c \
	motion_comp_mmx.c idct_mmx.c cpu_accel.c cpu_state.c)
PC_MPEG2_OBJ := $(PC_MPEG2_C:xbox/third_party/%.c=build/pc/third_party/%.o)
$(PC_MPEG2_OBJ): build/pc/third_party/%.o: xbox/third_party/%.c $(wildcard xbox/third_party/libmpeg2/*.h) pc.mk | $(PC_SIDES_STAMP)
	@$(call status,clang,$<)
	$(Q)mkdir -p $(@D) && $(PC_CC) $(call pc_flags,) -O2 -w -Ixbox/third_party/libmpeg2/port -Isdk/include -c -o $@ $<

# make xbox-pc-test-link links every image for x86 by make dc's inputs, with
# tools/pclink.py, under build/pc/link/, which build/pc/link/report.txt
# sums up. It reads make dc's images for their bases, which make dc-images
# writes
PC_DC_ELF := $(wildcard build/dc/images/*.elf)
build/pc/link/report.txt: $(PC_OBJ) $(PC_CONTENT_OBJ) $(PC_CHAO_BANKS) $(PC_PORT_OBJ) $(PC_MPEG2_OBJ) $(PC_DC_ELF) tools/pclink.py \
		tools/sh_elf.py
	$(Q)[ -n "$(PC_DC_ELF)" ] || { echo "build/dc/images/ is empty: run make dc-images first"; exit 1; }
	@$(call status,link,build/pc/link/)
	$(Q)python3 tools/pclink.py build/pc/link $(PC_DROPPED:%='--drop=%') $(PC_PORT_OBJ:%=--add 1st_read=%) \
		$(PC_MPEG2_OBJ:%=--add 1st_read=%) --stubs
xbox-pc-test-link: build/pc/link/report.txt

# build/pc/disc/: the x86 images as the disc's files, by tools/pcdisc.py,
# which the PC host reads in the disc's place
build/pc/disc/images.txt: build/pc/link/report.txt tools/pcdisc.py tools/config.py build/prskit
	@$(call status,disc,build/pc/disc/)
	$(Q)python3 tools/pcdisc.py build/pc/link build/pc/disc

# the whole disc, build/disc/, which the PC host reads, extracted once from
# orig/'s .gdi by the tree's gdi
build/disc/.extracted: | build/gdi
	$(Q)[ -n $(call quoted,$(GDI_IMAGE)) ] || { echo "orig/ has no .gdi: copy your disc's .gdi and tracks there"; exit 1; }
	@$(call status,gdi,build/disc)
	$(Q)rm -rf build/disc && build/gdi extract $(call quoted,$(GDI_IMAGE)) build/disc && touch $@

# the host's sound: Flycast's AICA, DSP and ARM7 (xbox/third_party/flycast,
# GPL-2.0), with the DSP's recompiler for 32-bit x86 and Xbyak (BSD-3), and
# sound.cpp, its glue, in C++. -DFLYCAST_AICA_ONLY leaves out the SH-4's
# side of aica_if.cpp, its G2 DMA and RTC, which the port serves.
# PC_SOUND_FLAGS=-DFLYCAST_DSP_INTERPRETER interprets the DSP instead
PC_FLYCAST := xbox/third_party/flycast
PC_FLYCAST_SOURCES := $(addprefix $(PC_FLYCAST)/core/hw/,aica/aica.cpp aica/aica_if.cpp aica/aica_mem.cpp \
	aica/sgc_if.cpp aica/dsp.cpp aica/dsp_interp.cpp aica/dsp_x86.cpp arm7/arm7.cpp arm7/arm_mem.cpp) \
	xbox/host/pc/sound.cpp
PC_FLYCAST_OBJECTS := $(patsubst %.cpp,build/pc/host_sound/%.o,$(PC_FLYCAST_SOURCES))
PC_CXX ?= clang++
build/pc/host_sound/%.o: %.cpp $(wildcard $(PC_FLYCAST)/shim/*.h $(PC_FLYCAST)/shim/*/*.h $(PC_FLYCAST)/shim/*/*/*.h \
		$(PC_FLYCAST)/core/hw/aica/*.h $(PC_FLYCAST)/core/hw/arm7/*.h) xbox/host/pc/sound.h pc.mk
	@$(call status,c++,$<)
	@mkdir -p $(@D)
	$(Q)$(PC_CXX) -m32 -std=c++17 -fno-pie -O2 -g -w -DFLYCAST_AICA_ONLY $(PC_SOUND_FLAGS) -I$(PC_FLYCAST)/shim \
		-I$(PC_FLYCAST)/core -I$(PC_FLYCAST)/core/deps/xbyak -Ixbox/host/pc -c -o $@ $<

# the PC's host, a 32-bit Linux program, with the system's C compiler. the
# game calls it with the 4-byte stack alignment config/pc.mk builds for, so
# each of its functions aligns its own stack
PC_HOST_C := xbox/host/pc/host.c xbox/host/pc/video.c
build/pc/host: $(PC_HOST_C) xbox/host/pc/video.h xbox/host/pc/sound.h xbox/port/host.h xbox/port/port.h pc.mk \
		$(PC_FLYCAST_OBJECTS)
	@$(call status,cc,$@)
	$(Q)mkdir -p build/pc/host_sound
	$(Q)$(CC) -m32 -fno-pie -mstackrealign -O1 -g -Wall -c -o build/pc/host_sound/host.o xbox/host/pc/host.c
	$(Q)$(CC) -m32 -fno-pie -mstackrealign -O1 -g -Wall -c -o build/pc/host_sound/video.o xbox/host/pc/video.c
	$(Q)$(PC_CXX) -m32 -fno-pie -no-pie -o $@ build/pc/host_sound/host.o build/pc/host_sound/video.o \
		$(PC_FLYCAST_OBJECTS) -lSDL2 -lGL -lrt -lpthread
xbox-pc-test-host: build/pc/host

# make xbox-pc-test-run runs the game on the PC, from build/disc/, the
# disc's files, and build/pc/disc/, the x86 images'
xbox-pc-test-run: build/pc/disc/images.txt build/pc/host build/disc/.extracted
	$(Q)build/pc/host build/pc/link build/pc/disc build/disc
# make sndreplay builds the sound core's test, xbox/host/pc/sndreplay.cpp:
# the core as the Xbox host builds it (FLYCAST_APU), with the driver's code
# translated (build/sound/driver.inc, tools/arm2c.py), run against a
# recording of the game's side (HOST_SOUND_RECORD). it lists the driver's
# places the translation lacks, which xbox/host/xbox/driver_roots.txt
# collects. SNDREPLAY_FLAGS are the core's switches, and
# build/pc/sndreplay$(SNDREPLAY_NAME) the program, so that two builds can be
# compared
SNDREPLAY_SOURCES := $(addprefix $(PC_FLYCAST)/core/hw/,aica/aica.cpp aica/aica_if.cpp aica/aica_mem.cpp \
	aica/sgc_if.cpp aica/dsp.cpp aica/dsp_interp.cpp arm7/arm7.cpp arm7/arm_mem.cpp) xbox/host/pc/sndreplay.cpp \
	$(SNDREPLAY_EXTRA)
build/pc/sndreplay$(SNDREPLAY_NAME): $(SNDREPLAY_SOURCES) xbox/host/xbox/aica_channel.h pc.mk \
		$(wildcard build/sound/driver.inc $(PC_FLYCAST)/core/hw/arm7/*.h $(PC_FLYCAST)/core/hw/aica/*.h)
	@$(call status,c++,$@)
	$(Q)$(PC_CXX) -m32 -std=c++17 -fno-pie -no-pie -O2 -g -w -DFLYCAST_AICA_ONLY -DFLYCAST_APU -DFLYCAST_PROFILE \
		-DFLYCAST_DSP_INTERPRETER -DFLYCAST_TRACE $(SNDREPLAY_FLAGS) -I$(PC_FLYCAST)/shim -I$(PC_FLYCAST)/core \
		-Ixbox/host/pc -Ixbox/host/xbox -o $@ $(SNDREPLAY_SOURCES)
sndreplay: build/pc/sndreplay$(SNDREPLAY_NAME)
# the sound driver's code translated, as the Xbox host's Makefile makes it
build/sound/driver.inc: tools/arm2c.py xbox/host/xbox/driver_roots.txt build/disc/.extracted
	@$(call status,arm2c,$@)
	$(Q)mkdir -p $(@D)
	$(Q)python3 tools/arm2c.py build/disc/SONIC2/MANATEE.DRV $@ --idle 0x194 --roots xbox/host/xbox/driver_roots.txt
# and build/pc/sndreplay_static, the same with the driver's code translated
# (ARM_STATIC, build/sound/driver.inc), as the Xbox host runs it, which lists
# the places the translation lacks
build/pc/sndreplay_static: $(SNDREPLAY_SOURCES) xbox/host/xbox/aica_channel.h pc.mk build/sound/driver.inc \
		$(wildcard $(PC_FLYCAST)/core/hw/arm7/*.h $(PC_FLYCAST)/core/hw/aica/*.h)
	@$(call status,c++,$@)
	$(Q)$(PC_CXX) -m32 -std=c++17 -fno-pie -no-pie -O2 -g -w -DFLYCAST_AICA_ONLY -DFLYCAST_APU -DFLYCAST_PROFILE \
		-DFLYCAST_DSP_INTERPRETER -DFLYCAST_TRACE -DARM_STATIC -Ibuild/sound -I$(PC_FLYCAST)/shim -I$(PC_FLYCAST)/core \
		-Ixbox/host/pc -Ixbox/host/xbox -o $@ $(SNDREPLAY_SOURCES)

# make xbox builds the Xbox's host and the console's folder, build/xbox/iso/,
# for a transfer to a console's hard disk: default.xbe, host.txt and the
# packs, of which a build changes modules.pak alone (xbox/host/xbox/run.sh,
# pack.py). make xbox-disc makes build/xbox/sonic2.iso from it as well.
# XBOX_SETTINGS="KEY=VALUE ..." are host.txt's lines. each builds what it
# needs: make dc's images, the x86 images and the extracted disc, one make
# after another, since make dc and the x86 images both write build/gen/
## XBOX_SETTINGS="KEY=VALUE ...": make xbox's lines of the console's host.txt
XBOX_SETTINGS ?=
## make the Xbox's console folder, build/xbox/iso/ (xbox-disc: and its ISO)
xbox xbox-disc:
	$(Q)$(MAKE) --no-print-directory dc-images
	$(Q)$(MAKE) --no-print-directory build/pc/disc/images.txt build/disc/.extracted
	$(Q)xbox/host/xbox/run.sh $(if $(filter xbox-disc,$@),iso,stage) $(XBOX_SETTINGS)
.PHONY: xbox-pc-test xbox-pc-test-link xbox-pc-test-host xbox-pc-test-run xbox xbox-disc sndreplay
