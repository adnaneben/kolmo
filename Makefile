# kolmo — structure-aware compressor.  make -> build/kolmo, build/kolmobench, build/libkolmo.a
UNAME_S := $(shell uname -s)
ifeq ($(UNAME_S),Darwin)
CC      ?= clang
ARCH    ?= -mcpu=native
CFLAGS  ?= -O3 $(ARCH)
else
CC      ?= gcc
ARCH    ?= -march=native
CFLAGS  ?= -O3 $(ARCH) -fno-plt
endif
FPFLAGS := -ffp-contract=off
# No floating-point contraction anywhere: Kolmo's encoders decide some choices with float costs (context mixing,
# the planner's estimates); with -mfma, -march=native or on arm64 the compiler would otherwise fuse those into FMA and
# could choose differently on different builds, so the frames would differ. Whatever CFLAGS says.
override CFLAGS += $(FPFLAGS)
# Every coder is Kolmo's own: no vendored or system codec library is built or linked (zstd, Brotli, LZ4, liblzma and
# xxHash were removed with container version 12).
INC     := -Isrc
DEFS    :=
VSECT   :=
UNAME_M := $(shell uname -m)
ifeq ($(UNAME_S),Darwin)
LDGC    := -Wl,-dead_strip
else
LDGC    := -Wl,--gc-sections
endif
LIBS    := $(LDGC) -lpthread -lm
BLIBS   := $(LIBS)

# Library sources (docs/LAYOUT.md). src/kolmo.c includes the parts below into one translation unit, so they are listed
# by directory as its prerequisites. Compiled on their own and archived with it: the assembly kernels of
# this machine's ISA, src/arch/<isa>/*.S (NO_ASM=1 drops them and builds the C references only). The GPU
# worker of the rc3 gpu lane is not built (see below).
LIBDIRS := api core plan transforms codecs algo arch arch/x86_64 arch/aarch64
KOLMO_INCLUDES := src/kolmo.h $(foreach d,$(LIBDIRS),$(wildcard src/$(d)/*.c src/$(d)/*.h)) src/plan/target_table.inc src/codecs/cm_prior.inc src/codecs/mp3_tables.inc
ifeq ($(UNAME_M),x86_64)
ASM_ISA := x86_64
else ifneq ($(filter arm64 aarch64,$(UNAME_M)),)
ASM_ISA := aarch64
endif
ifeq ($(NO_ASM),1)
DEFS    += -DKOLMO_NO_ASM
ASMSRC  :=
else
ASMSRC  := $(if $(ASM_ISA),$(wildcard src/arch/$(ASM_ISA)/*.S))
endif
# GPU worker (Metal) from the rc3 gpu lane: research code, not built. Its BWT path plugged into libbsc's GPU hook,
# which rc3 removed together with libbsc, so GPU=1 needs a port to src/algo/sais first. The lane measured no gain
# from running GPU and CPU together on the M5, and 0.8 ms more per process start from linking Metal
# (benchmark/rc3/gpu/RESULTS.md). The sources stay in src/arch/metal and src/core/hetero.c.
GPUSRC  :=
ifeq ($(GPU),1)
$(error GPU=1 is not available in rc3: the Metal BWT hook targeted libbsc, which rc3 removed; see benchmark/rc3/gpu/RESULTS.md)
endif
# Kernels called through the dispatch table of src/arch/cpu.c (arch/kernels.h), each object on its own: the C
# references in src/algo, and on x86-64 the SSE2/SSE4.1/AVX2 versions (intrinsics with target attributes, chosen by
# CPUID at first use). NO_ASM=1 keeps the references only.
KSRC    := src/arch/cpu.c src/algo/predict.c src/algo/planes.c src/algo/mixer.c src/algo/video.c
ifeq ($(ASM_ISA)$(NO_ASM),x86_64)
KSRC    += src/arch/x86_64/med8_sse2.c src/arch/x86_64/planes_sse2.c src/arch/x86_64/mixer_avx2.c src/arch/x86_64/video_sse2.c \
           src/arch/x86_64/img16_sse2.c src/arch/x86_64/med8f_avx2.c
endif
KHDR    := src/arch/kernels.h src/algo/predict.h src/algo/planes.h src/algo/mixer.h src/algo/video.h $(wildcard src/arch/x86_64/*.h)
# The block-sorting pipeline (LZP, QLFC, the libsais subset, the fork-join helper, the BWT stream formats) is compiled
# on its own too: these files have public kolmo_* entry points and are not included by src/kolmo.c.
BWTSRC  := src/algo/lzp.c src/algo/qlfc.c src/algo/par.c $(wildcard src/algo/sais/*.c) src/codecs/bwt_stream.c
# Kolmo's own LZ, Huffman, LZMA-class coders and block hash (codecs 24, 27-29, 32; kolmo_khash64), compiled on their
# own like the block-sorting files and listed with them so every build and test that links those links these.
NATSRC  := src/algo/khuf.c src/algo/krans.c src/algo/klz.c src/algo/klzma.c src/algo/khash.c
BWTSRC  += $(NATSRC)
# Stream rebuilds (codec 58): the file scanner and SRB1 layout, bzip2 (which sorts with the libsais subset), LZW and
# PackBits (src/algo/srb.h)
SRBSRC  := src/algo/srb.c src/algo/kbz2.c src/algo/klzw.c src/algo/kpackbits.c
BWTSRC  += $(SRBSRC)
# The zlib transcription of PDF frames (plan type 12, tflag 15; kolmo_pdfd_*) and kreflate, compiled on their own
# as well (klzw.c is in SRBSRC above).
BWTSRC  += src/algo/pdfflate.c src/algo/kreflate.c
BWTHDR  := $(wildcard src/algo/*.h src/algo/sais/*.h) src/codecs/bwt_stream.h
ARCHSRC := $(KSRC) $(BWTSRC) $(ASMSRC) $(GPUSRC)
ARCHOBJ := $(addprefix build/obj/,$(addsuffix .o,$(basename $(ARCHSRC))))
ARCHPIC := $(addprefix build/pic/,$(addsuffix .o,$(basename $(ARCHSRC))))
$(ARCHOBJ): VSECT := -ffunction-sections -fdata-sections   # Kolmo's coders: unused functions are dropped at link time

all: build/kolmo build/kolmobench build/kolmotest build/kolmoparallel build/kolmoresource build/test-levels

build/obj/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(VSECT) $(DEFS) $(INC) -c $< -o $@
build/obj/%.o: %.S
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(DEFS) $(INC) -c $< -o $@
build/obj/%.o: %.m
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(DEFS) $(INC) -fobjc-arc -c $< -o $@

build/kolmo.o: src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES)
	@mkdir -p build
	$(CC) $(CFLAGS) $(FPFLAGS) $(DEFS) $(INC) -c src/kolmo.c -o $@
$(ARCHOBJ) $(ARCHPIC): $(KHDR)
$(patsubst %.c,build/obj/%.o,$(BWTSRC)) $(patsubst %.c,build/pic/%.o,$(BWTSRC)): $(BWTHDR)
build/libkolmoarch.a: $(ARCHOBJ)
	ar rcs $@ $^
build/libkolmo.a: build/kolmo.o $(ARCHOBJ)
	ar rcs $@ $^
build/kolmo: src/cli/cli.c src/cli/train.c src/cli/features.c build/libkolmo.a
	$(CC) $(CFLAGS) $(INC) $(filter-out src/cli/train.c,$^) -o $@ $(LIBS)
build/kolmobench: bench/kolmobench.c build/libkolmo.a
	$(CC) $(CFLAGS) $(DEFS) $(INC) $^ -o $@ $(BLIBS)
build/kolmotest: tests/kolmotest.c build/libkolmo.a
	$(CC) $(CFLAGS) $(INC) $^ -o $@ $(LIBS)
build/test-levels: tests/test_levels.c build/libkolmo.a
	$(CC) $(CFLAGS) $(INC) $^ -o $@ $(LIBS)
build/mkarchive: tests/mkarchive.c build/libkolmo.a
	$(CC) $(CFLAGS) $(INC) $^ -o $@ $(LIBS)
build/test-levels-asan: tests/test_levels.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch.a
	$(CC) $(SANFLAGS) $(FPFLAGS) $(DEFS) $(INC) tests/test_levels.c src/kolmo.c build/libkolmoarch.a -o $@ $(LIBS)
build/kolmoparallel: tests/kolmoparallel.c build/libkolmo.a
	$(CC) $(CFLAGS) $(INC) $^ -o $@ $(LIBS)
build/kolmoresource: tests/kolmoresource.c tests/legacy_frames.h src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch.a
	$(CC) $(CFLAGS) $(FPFLAGS) $(DEFS) $(INC) tests/kolmoresource.c build/libkolmoarch.a -o $@ $(LIBS)
# Research harness of the impact matrix (benchmark/impact/): the CLI with -DKOLMO_IMPACT (src/core/impact.c), which
# can force a codec or drop a transform per block through KOLMO_IMPACT_* variables. Not part of `all`; never shipped.
kolmo-impact: build/kolmo-impact
build/kolmo-impact: src/cli/cli.c src/cli/train.c src/core/impact.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch.a
	$(CC) $(CFLAGS) $(FPFLAGS) $(DEFS) -DKOLMO_IMPACT $(INC) src/cli/cli.c src/cli/features.c src/kolmo.c build/libkolmoarch.a -o $@ $(LIBS)
# Research build of the PDF route (benchmark/pdf/sweep.py): the gate, the keep-smaller trial and the settings mask from
# the environment (KOLMO_PDF_GATE, KOLMO_PDF_TRIAL, KOLMO_PDF_KINDS), stream statistics on stderr (KOLMO_PDF_STATS).
build/kolmo-pdftune: src/cli/cli.c src/cli/train.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch.a
	$(CC) $(CFLAGS) $(FPFLAGS) $(DEFS) -DKOLMO_PDF_TUNE $(INC) src/cli/cli.c src/cli/features.c src/kolmo.c build/libkolmoarch.a -o $@ $(LIBS)
build/kolmo-profile: src/cli/cli.c src/cli/train.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch.a
	$(CC) $(CFLAGS) $(FPFLAGS) $(DEFS) -DKOLMO_TIMING $(INC) src/cli/cli.c src/cli/features.c src/kolmo.c build/libkolmoarch.a -o $@ $(LIBS)

# PDF FlateDecode rebuild (algo/pdfflate.c): zlib streams re-created byte for byte. PDFD_CHECK makes every encoder
# run verify that it left its hash heads cleared (the next run depends on it).
build/test-pdfflate: tests/test_pdfflate.c src/algo/pdfflate.c src/algo/pdfflate.h src/algo/kreflate.c src/algo/kreflate.h src/algo/klzw.c src/algo/klzw.h src/algo/par.c src/algo/par.h
	$(CC) $(CFLAGS) $(FPFLAGS) -DPDFD_CHECK $(INC) tests/test_pdfflate.c src/algo/pdfflate.c src/algo/kreflate.c src/algo/klzw.c src/algo/par.c -o $@ $(LIBS)
build/test-pdfflate-asan: tests/test_pdfflate.c src/algo/pdfflate.c src/algo/pdfflate.h src/algo/kreflate.c src/algo/kreflate.h src/algo/klzw.c src/algo/klzw.h src/algo/par.c src/algo/par.h
	$(CC) $(SANFLAGS) $(FPFLAGS) -DPDFD_CHECK $(INC) tests/test_pdfflate.c src/algo/pdfflate.c src/algo/kreflate.c src/algo/klzw.c src/algo/par.c -o $@ $(LIBS)
# PDF frames (plan type 12, tflag 15): the route through the library, on the same fixtures
build/test-pdfroute: tests/test_pdfroute.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch.a
	$(CC) $(CFLAGS) $(FPFLAGS) $(DEFS) $(INC) tests/test_pdfroute.c build/libkolmoarch.a -o $@ $(LIBS)
build/test-pdfroute-asan: tests/test_pdfroute.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) $(ARCHSRC)
	$(CC) $(SANFLAGS) $(FPFLAGS) $(DEFS) -DPDFD_CHECK $(INC) tests/test_pdfroute.c $(ARCHSRC) -o $@ $(LIBS)
check-pdfflate: build/test-pdfflate build/test-pdfflate-asan build/test-pdfroute build/test-pdfroute-asan
	./build/test-pdfroute
	./build/test-pdfroute-asan
	./build/test-pdfflate tests/pdfflate/zlib_settings.pdf tests/pdfflate/zlib_strategies.pdf tests/pdfflate/other_encoders.pdf
	./build/test-pdfflate-asan tests/pdfflate/zlib_settings.pdf tests/pdfflate/zlib_strategies.pdf tests/pdfflate/other_encoders.pdf
.PHONY: check-pdfflate

check: all build/test-decoder-hardening build/test-harden build/test-v12-corpus build/mkarchive build/test-elastic build/test-rebuild-merge build/test-bigmem-race build/test-mp3 build/test-memlimit-roundtrip build/test-kjpg build/test-sqlite-net build/test-font build/test-srb-threads build/test-weights check-pdfflate build/test-kreflate build/test-stream-index build/test-stream-zero
	./build/test-mp3
	./build/test-levels
	./build/test-kreflate
	python3 benchmark/pdf/sweep.py selftest
	./build/test-kjpg tests/jpeg/*.jpg
	sh tests/test_kjpg.sh build/kolmo tests/jpeg
	./build/test-font
	sh tests/check_no_abort.sh
	./build/test-elastic
	./build/test-stream-index
	./build/test-stream-zero
	./build/test-rebuild-merge
	TSAN_OPTIONS=halt_on_error=1 ./build/test-bigmem-race
	./build/test-memlimit-roundtrip
	python3 tests/test_cli.py build/kolmo
	python3 tests/test_rebuild_switch.py build/kolmo
	python3 tests/test_kcol.py build/kolmo
	sh tests/test_archive_safety.sh build/kolmo build/mkarchive
	sh tests/test_filter.sh build/kolmo
	python3 tests/test_fast_file.py
	python3 tests/test_bounded_cli.py build/kolmo
	python3 tests/test_sqlite.py build/kolmo
	./build/test-sqlite-net fuzz/corpus/sqlite/p512.db fuzz/corpus/sqlite/blobs.db tests/sqlite/adv-*.db tests/sqlite/adv-*.wal
	python3 tests/test_srb.py build/kolmo
	./build/test-srb-threads fuzz/corpus/srb/fwd_s.bz2
	./build/test-v12-corpus tests/v12
	python3 tests/check_v12_pinned.py
	python3 tests/check_v12_frames.py build/kolmo tests/v12
	python3 tests/format_reference.py tests/v12
	python3 tests/coder_reference.py tests/v12
	python3 tests/bwt_reference.py tests/v12
	python3 tests/kimg_reference.py tests/v12
	python3 tests/kmp3_reference.py tests/v12
	python3 tests/sqlite_reference.py --kolmo build/kolmo tests/v12
	python3 tests/kcol_reference.py tests/v12 build/kolmo
	python3 tests/cm_reference.py tests/v12
	python3 tests/kjpg_reference.py tests/v12
	./build/test-harden
	./build/kolmoresource
	./build/kolmoparallel
	./build/kolmotest
	./build/test-decoder-hardening
	./build/test-weights

# decoder memory-safety and DoS regressions (review r1 of 0.0.1). The ASan build compiles the separately built coders
# (qlfc, khuf, klzma, ...) with the sanitizers instead of taking them from libkolmoarch.a.
build/test-decoder-hardening: tests/test_decoder_hardening.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch.a
	$(CC) $(CFLAGS) $(FPFLAGS) $(DEFS) $(INC) tests/test_decoder_hardening.c build/libkolmoarch.a -o $@ $(LIBS)
build/test-decoder-hardening-asan: tests/test_decoder_hardening.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) $(BWTSRC) $(BWTHDR) build/libkolmoarch.a
	$(CC) $(SANFLAGS) $(FPFLAGS) $(DEFS) $(INC) tests/test_decoder_hardening.c $(BWTSRC) build/libkolmoarch.a -o $@ $(LIBS)
build/test-kjpg-asan: tests/test_kjpg.c src/codecs/kjpg.c src/codecs/kjpg_prime.inc
	@mkdir -p build
	$(CC) $(SANFLAGS) $(FPFLAGS) tests/test_kjpg.c -o $@
check-kjpg: build/test-kjpg-asan
	./build/test-kjpg-asan tests/jpeg/*.jpg

check-decoder-hardening: build/test-decoder-hardening-asan
	./build/test-decoder-hardening-asan

# columnar route (codec 57): the fuzz target under ASan/UBSan with the local driver (seeds: tests/kcol), and the
# page statistics tool (benchmark/columnar)
build/fuzz-kcol-asan: fuzz/fuzz_kcol.c fuzz/run_local.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch-asan.a
	$(CC) $(SANFLAGS) $(FPFLAGS) $(DEFS) $(INC) -Ifuzz -DKOLMO_FUZZ_NO_CM fuzz/fuzz_kcol.c fuzz/run_local.c build/libkolmoarch-asan.a -o $@ $(LIBS)
check-fuzz-kcol: build/fuzz-kcol-asan
	UBSAN_OPTIONS=halt_on_error=1 ./build/fuzz-kcol-asan 2000 tests/kcol/seed_*
build/kcol-stats: benchmark/columnar/kcol_stats.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch.a
	$(CC) $(CFLAGS) $(FPFLAGS) $(DEFS) $(INC) benchmark/columnar/kcol_stats.c build/libkolmoarch.a -o $@ $(LIBS)

build/test-harden: tests/test_harden.c build/libkolmo.a
	$(CC) $(CFLAGS) $(INC) $^ -o $@ $(LIBS)
build/test-sqlite-net: tests/test_sqlite_net.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch.a
	$(CC) $(CFLAGS) $(FPFLAGS) $(DEFS) $(INC) tests/test_sqlite_net.c build/libkolmoarch.a -o $@ $(LIBS)
# codec 53: every frozen SQLite frame decoded in Python, the context-mixing blocks of its nested frame too (FORMAT.md 7.5, 24)
check-sqlite-reference:
	python3 tests/sqlite_reference.py --full tests/v12
.PHONY: check-sqlite-reference
# weights lane (#133): the level-2 tensor route's marks, thread-count identity and level order
build/test-weights: tests/test_weights.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch.a
	$(CC) $(CFLAGS) $(FPFLAGS) $(DEFS) $(INC) tests/test_weights.c build/libkolmoarch.a -o $@ $(LIBS)
build/test-elastic: tests/test_elastic.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch.a
	$(CC) $(CFLAGS) $(FPFLAGS) $(DEFS) $(INC) tests/test_elastic.c build/libkolmoarch.a -o $@ $(LIBS)
build/test-rebuild-merge: tests/test_rebuild_merge.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch.a
	$(CC) $(CFLAGS) $(FPFLAGS) $(DEFS) $(INC) tests/test_rebuild_merge.c build/libkolmoarch.a -o $@ $(LIBS)
# A frame written under an explicit memory limit decodes under the same limit: non-step limits at ultra, 8 and 9
build/test-memlimit-roundtrip: tests/test_memlimit_roundtrip.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch.a
	$(CC) $(CFLAGS) $(FPFLAGS) $(DEFS) $(INC) tests/test_memlimit_roundtrip.c build/libkolmoarch.a -o $@ $(LIBS)
build/test-stream-index: tests/test_stream_index.c build/libkolmo.a
	$(CC) $(CFLAGS) $(INC) $^ -o $@ $(LIBS)
build/test-stream-index-asan: tests/test_stream_index.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch-asan.a
	$(CC) $(SANFLAGS) -fno-sanitize-recover=undefined $(FPFLAGS) $(DEFS) $(INC) tests/test_stream_index.c src/kolmo.c build/libkolmoarch-asan.a -o $@ $(LIBS)
# zero-length blocks: the stream decoder accepts and refuses the frames the buffer and file decoders do (review A1)
build/test-stream-zero: tests/test_stream_zero.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch.a
	$(CC) $(CFLAGS) $(FPFLAGS) $(DEFS) $(INC) tests/test_stream_zero.c build/libkolmoarch.a -o $@ $(LIBS)
build/test-stream-zero-asan: tests/test_stream_zero.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch-asan.a
	$(CC) $(SANFLAGS) -fno-sanitize-recover=undefined $(FPFLAGS) $(DEFS) $(INC) tests/test_stream_zero.c build/libkolmoarch-asan.a -o $@ $(LIBS)
# bigmem.h's once-per-process policy under concurrent first use, under ThreadSanitizer (a fresh process each run)
build/test-bigmem-race: tests/test_bigmem_race.c src/algo/bigmem.h
	$(CC) -O1 -g -fsanitize=thread -Isrc tests/test_bigmem_race.c -o $@ -lpthread
# bzip2 rebuild (codec 58): first use from 16 threads in each of many fresh processes; the TSan build looks for races
build/test-srb-threads: tests/test_srb_threads.c build/libkolmoarch.a
	$(CC) $(CFLAGS) $(FPFLAGS) $(DEFS) $(INC) tests/test_srb_threads.c build/libkolmoarch.a -o $@ $(LIBS)
TSANFLAGS ?= -O1 -g -fsanitize=thread -fno-omit-frame-pointer
build/test-srb-threads-tsan: tests/test_srb_threads.c $(ARCHSRC)
	@mkdir -p build
	$(CC) $(TSANFLAGS) $(FPFLAGS) $(DEFS) $(INC) tests/test_srb_threads.c $(ARCHSRC) -o $@ $(LIBS)
check-srb-threads-tsan: build/test-srb-threads-tsan
	TSAN_OPTIONS=halt_on_error=1 ./build/test-srb-threads-tsan fuzz/corpus/srb/fwd_s.bz2
build/test-v12-corpus: tests/test_v12_corpus.c build/libkolmo.a
	$(CC) $(CFLAGS) $(INC) $^ -o $@ $(LIBS)
# kjpg (codec 52): the JPEG variants of tests/jpeg; the codec is self-contained
build/test-kjpg: tests/test_kjpg.c src/codecs/kjpg.c src/codecs/kjpg_prime.inc
	@mkdir -p build
	$(CC) $(CFLAGS) $(FPFLAGS) tests/test_kjpg.c -o $@

SANFLAGS ?= -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer
override SANFLAGS += $(FPFLAGS)
# The coders compiled on their own (ARCHSRC: KLZ, KLZH2, KLZMA, khuf, krans, the block-sorting pipeline, the kernels)
# are instrumented too in every sanitizer build: they are archived from objects built with SANFLAGS, not CFLAGS.
ARCHASAN := $(addprefix build/asan/,$(addsuffix .o,$(basename $(ARCHSRC))))
build/asan/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(SANFLAGS) $(DEFS) $(INC) -c $< -o $@
build/asan/%.o: %.S
	@mkdir -p $(dir $@)
	$(CC) $(SANFLAGS) $(DEFS) $(INC) -c $< -o $@
$(ARCHASAN): $(KHDR)
$(patsubst %.c,build/asan/%.o,$(BWTSRC)): $(BWTHDR)
build/libkolmoarch-asan.a: $(ARCHASAN)
	ar rcs $@ $^
build/kolmoparallel-asan: tests/kolmoparallel.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch-asan.a
	$(CC) $(SANFLAGS) $(FPFLAGS) $(DEFS) $(INC) tests/kolmoparallel.c src/kolmo.c build/libkolmoarch-asan.a -o $@ $(LIBS)
build/kolmoresource-asan: tests/kolmoresource.c tests/legacy_frames.h src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch-asan.a
	$(CC) $(SANFLAGS) $(FPFLAGS) $(DEFS) $(INC) tests/kolmoresource.c build/libkolmoarch-asan.a -o $@ $(LIBS)
build/test-lines-asan: tests/test_lines.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch-asan.a
	$(CC) $(SANFLAGS) $(FPFLAGS) $(DEFS) $(INC) tests/test_lines.c build/libkolmoarch-asan.a -o $@ $(LIBS)
check-lines: build/test-lines-asan
	./build/test-lines-asan
# the font table transform (route R19, codec 54): synthetic fonts round-trip, damaged layouts decode safely; with
# FONTS=dir the files there too (make check-font FONTS=/System/Library/Fonts)
build/test-font: tests/test_font.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch.a
	$(CC) $(CFLAGS) $(FPFLAGS) $(DEFS) $(INC) tests/test_font.c build/libkolmoarch.a -o $@ $(LIBS)
build/test-font-asan: tests/test_font.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch-asan.a
	$(CC) $(SANFLAGS) $(FPFLAGS) $(DEFS) $(INC) tests/test_font.c build/libkolmoarch-asan.a -o $@ $(LIBS)
check-font: build/test-font-asan
	./build/test-font-asan $(if $(FONTS),$(wildcard $(FONTS)/*.ttf $(FONTS)/*.otf $(FONTS)/*.ttc))
# fuzz_font under ASan/UBSan with the local driver (fuzz/run_local.c): make fuzz-font [SECS=600] [SEEDS="files..."]
build/fuzz-font-asan: fuzz/fuzz_font.c fuzz/run_local.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch-asan.a
	$(CC) $(SANFLAGS) $(FPFLAGS) $(DEFS) $(INC) -DKOLMO_FUZZ_NO_CM fuzz/fuzz_font.c fuzz/run_local.c build/libkolmoarch-asan.a -o $@ $(LIBS)
fuzz-font: build/fuzz-font-asan
	./build/fuzz-font-asan -$(or $(SECS),60) $(SEEDS)
build/test-dec64-asan: tests/test_dec64.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch-asan.a
	$(CC) $(SANFLAGS) $(FPFLAGS) $(DEFS) $(INC) tests/test_dec64.c build/libkolmoarch-asan.a -o $@ $(LIBS)
check-dec64: build/test-dec64-asan
	./build/test-dec64-asan
build/test-fastint-asan: tests/test_fastint.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch-asan.a
	$(CC) $(SANFLAGS) $(FPFLAGS) $(DEFS) $(INC) tests/test_fastint.c build/libkolmoarch-asan.a -o $@ $(LIBS)
# The same test in the optimised build (the loops a release runs), and in the control build that sends every program
# to the generic inverse (-DKOLMO_FORCE_GENERIC_INT_INV).
build/test-fastint: tests/test_fastint.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch.a
	$(CC) $(CFLAGS) $(FPFLAGS) $(DEFS) $(INC) tests/test_fastint.c build/libkolmoarch.a -o $@ $(LIBS)
build/test-fastint-generic: tests/test_fastint.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch.a
	$(CC) $(CFLAGS) $(FPFLAGS) $(DEFS) -DKOLMO_FORCE_GENERIC_INT_INV $(INC) tests/test_fastint.c build/libkolmoarch.a -o $@ $(LIBS)
check-fastint: build/test-fastint-asan build/test-fastint build/test-fastint-generic
	./build/test-fastint-asan
	./build/test-fastint
	./build/test-fastint-generic
build/test-planner-ownership-asan: tests/test_planner_ownership.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch-asan.a
	$(CC) $(SANFLAGS) $(FPFLAGS) $(DEFS) $(INC) tests/test_planner_ownership.c build/libkolmoarch-asan.a -o $@ $(LIBS)
check-planner-ownership: build/test-planner-ownership-asan
	./build/test-planner-ownership-asan
build/test-cmimg-asan: tests/test_cmimg.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch-asan.a
	$(CC) $(SANFLAGS) $(FPFLAGS) $(DEFS) $(INC) tests/test_cmimg.c build/libkolmoarch-asan.a -o $@ $(LIBS)
check-cmimg: build/test-cmimg-asan
	./build/test-cmimg-asan
# codec 56 (kmp3): round trips of the MP3 lane corpus or any files given in MP3=..., then damaged payloads, under ASan/UBSan
build/test-mp3: tests/test_mp3.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch.a
	$(CC) $(CFLAGS) $(FPFLAGS) $(DEFS) $(INC) tests/test_mp3.c build/libkolmoarch.a -o $@ $(LIBS)
build/test-mp3-asan: tests/test_mp3.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch-asan.a
	$(CC) $(SANFLAGS) $(FPFLAGS) $(DEFS) $(INC) tests/test_mp3.c build/libkolmoarch-asan.a -o $@ $(LIBS)
build/fuzz-mp3-local: fuzz/fuzz_mp3.c fuzz/run_local.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch-asan.a
	$(CC) $(SANFLAGS) $(FPFLAGS) $(DEFS) $(INC) fuzz/fuzz_mp3.c fuzz/run_local.c build/libkolmoarch-asan.a -o $@ $(LIBS)
check-mp3: build/test-mp3-asan
	K3_DAMAGE=200 ./build/test-mp3-asan $(MP3)
	./build/test-mp3-asan
build/test-cmpar-asan: tests/test_cmpar.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch-asan.a
	$(CC) $(SANFLAGS) $(FPFLAGS) $(DEFS) $(INC) tests/test_cmpar.c build/libkolmoarch-asan.a -o $@ $(LIBS)
check-cmpar: build/test-cmpar-asan
	./build/test-cmpar-asan
build/test-cm4-asan: tests/test_cm4.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch-asan.a
	$(CC) $(SANFLAGS) $(FPFLAGS) $(DEFS) $(INC) tests/test_cm4.c build/libkolmoarch-asan.a -o $@ $(LIBS)
check-cm4: build/test-cm4-asan
	./build/test-cm4-asan
# FORMAT.md section 24 in Python: every codec 7, 17 and 25 stream of the corpus decoded whole (about 20 minutes;
# make check decodes the first 1024 bytes of each).
check-cm-reference:
	python3 tests/cm_reference.py --full tests/v12
.PHONY: check-cm-reference
# Opt-in --typed-huf route (ported from the RC1 integration, PR #10): round trips, header parsing, and agreement of
# the typed route's predictor choice with the graph planner's.
build/test-rc-options: tests/test_rc_options.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch.a
	$(CC) $(CFLAGS) $(FPFLAGS) $(DEFS) $(INC) $< build/libkolmoarch.a -o $@ $(LIBS)
build/test-rc-options-asan: tests/test_rc_options.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch-asan.a
	$(CC) $(SANFLAGS) $(FPFLAGS) $(DEFS) $(INC) $< build/libkolmoarch-asan.a -o $@ $(LIBS)
check-rc-options: build/test-rc-options build/test-rc-options-asan
	./build/test-rc-options
	./build/test-rc-options-asan
.PHONY: check-rc-options
# FASTQ family blocks (codec 16): container round trips at ultra, the modes that must not write it, damaged payloads
build/test-fqfam-asan: tests/test_fqfam.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch-asan.a
	$(CC) $(SANFLAGS) $(FPFLAGS) $(DEFS) $(INC) tests/test_fqfam.c build/libkolmoarch-asan.a -o $@ $(LIBS)
check-fqfam: build/test-fqfam-asan
	./build/test-fqfam-asan
# Component tests of the features merged for the release candidate. `make check` does not run them; CI does.
# Runtime ISA dispatch (x86-64): CRC32C against a scalar reference, kolmo_khash64 independent of alignment; optimised
# and with sanitizers.
build/test-dispatch: tests/test_dispatch.c build/libkolmo.a
	$(CC) $(CFLAGS) $(INC) $^ -o $@ $(LIBS)
build/test-dispatch-asan: tests/test_dispatch.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) $(KSRC) $(KHDR)
	$(CC) $(SANFLAGS) $(FPFLAGS) $(DEFS) $(INC) tests/test_dispatch.c src/kolmo.c $(KSRC) $(BWTSRC) $(ASMSRC) -o $@ $(LIBS)
check-dispatch: build/test-dispatch build/test-dispatch-asan
	./build/test-dispatch
	./build/test-dispatch-asan
# Dispatched kernels (src/arch) against their C references (src/algo), at every ISA level of this CPU; also with
# sanitizers.
build/test-kernels: tests/test_kernels.c build/libkolmoarch.a
	$(CC) $(CFLAGS) $(DEFS) $(INC) $^ -o $@ -lpthread -lm
build/test-kernels-asan: tests/test_kernels.c $(KSRC) $(KHDR)
	$(CC) $(SANFLAGS) $(DEFS) $(INC) tests/test_kernels.c $(KSRC) -o $@ -lpthread -lm
check-kernels: build/test-kernels build/test-kernels-asan
	./build/test-kernels
	./build/test-kernels-asan
# Scanner helpers of the table and log transforms (population counts, SWAR decimal parser) against references.
build/test-scan-asan: tests/test_scan.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch-asan.a
	$(CC) $(SANFLAGS) $(FPFLAGS) $(DEFS) $(INC) tests/test_scan.c build/libkolmoarch-asan.a -o $@ $(LIBS)
check-scan: build/test-scan-asan
	./build/test-scan-asan
.PHONY: check-kernels check-scan
# Block-sorting codec: codec 5 bytes against libbsc's (golden hashes), round trips at 1 and 4 threads, damaged streams.
build/test-bwt: tests/test_bwt.c tests/test_bwt_golden.h $(BWTSRC) $(BWTHDR)
	$(CC) $(CFLAGS) -Isrc tests/test_bwt.c $(BWTSRC) -o $@ -lpthread
build/test-bwt-asan: tests/test_bwt.c tests/test_bwt_golden.h $(BWTSRC) $(BWTHDR)
	$(CC) $(SANFLAGS) -Isrc tests/test_bwt.c $(BWTSRC) -o $@ -lpthread
# Kolmo's own coders (codecs 24, 27-29, 32, src/algo/k*.c): round trips, corrupt payloads under ASan/UBSan, pinned hash
# values; then every mode through the CLI: version 12, no retired codec id, 1 and 4 threads alike, KOLMO_NATIVE ignored.
build/test-native: tests/test_native.c $(NATSRC) $(wildcard src/algo/k*.h)
	$(CC) $(CFLAGS) -Isrc -DKOLMO_KLZMA_TESTHOOK tests/test_native.c $(NATSRC) src/algo/par.c -o $@ -lpthread
build/test-native-asan: tests/test_native.c $(NATSRC) $(wildcard src/algo/k*.h)
	$(CC) $(SANFLAGS) -fno-sanitize-recover=undefined -Isrc -DKOLMO_KLZMA_TESTHOOK tests/test_native.c $(NATSRC) src/algo/par.c -o $@ -lpthread
check-native: build/test-native build/test-native-asan build/kolmo
	./build/test-native 3
	./build/test-native-asan
	python3 tests/test_native_modes.py build/kolmo build/native-modes
.PHONY: check-native
check-bwt: build/test-bwt build/test-bwt-asan
	./build/test-bwt
	./build/test-bwt-asan
.PHONY: check-bwt
# Native algorithm independence (docs/independence/BASELINE.md): round trip, determinism at 1-16 threads, hostile
# input and A/B sizes of a candidate implementation of the block-sorting stages against the frozen baseline vectors
# and the live reference. INDEP_IMPL picks the candidate's adapter (default: the reference against itself),
# INDEP_SRC its sources; INDEP_REF=0 builds without the reference (once the derived files are gone); INDEP_PYCHECK=0
# skips the cross-check with tests/bwt_reference.py (only meaningful while streams keep the FORMAT 22 layout).
# `make independence-vectors` regenerates tests/independence/vectors/v1.txt from the reference (on purpose only).
INDEP_DIR     := tests/independence
INDEP_IMPL    ?= $(INDEP_DIR)/impl_self.c
INDEP_SRC     ?=
INDEP_REF     ?= 1
INDEP_PYCHECK ?= 1
INDEP_HDR     := $(INDEP_DIR)/indep.h $(INDEP_DIR)/vectors_common.h
INDEP_COMMON  := $(INDEP_DIR)/inputs.c $(INDEP_DIR)/oracle.c
ifeq ($(INDEP_REF),1)
INDEP_LINK    := $(INDEP_DIR)/impl_ref.c $(INDEP_IMPL) $(INDEP_SRC) $(BWTSRC)
INDEP_DEFS    :=
else
INDEP_LINK    := $(INDEP_IMPL) $(INDEP_SRC) $(BWTSRC)
INDEP_DEFS    := -DINDEP_NO_REF
endif
build/indep-gen-vectors: $(INDEP_DIR)/gen_vectors.c $(INDEP_COMMON) $(INDEP_DIR)/impl_ref.c $(INDEP_HDR) $(BWTSRC) $(BWTHDR)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc -I$(INDEP_DIR) $(INDEP_DIR)/gen_vectors.c $(INDEP_COMMON) $(INDEP_DIR)/impl_ref.c $(BWTSRC) -o $@ -lpthread
build/indep-conform: $(INDEP_DIR)/conform.c $(INDEP_COMMON) $(INDEP_LINK) $(INDEP_HDR) $(BWTHDR)
	@mkdir -p build
	$(CC) $(CFLAGS) $(INDEP_DEFS) -Isrc -I$(INDEP_DIR) $(INDEP_DIR)/conform.c $(INDEP_COMMON) $(INDEP_LINK) -o $@ -lpthread
build/indep-conform-asan: $(INDEP_DIR)/conform.c $(INDEP_COMMON) $(INDEP_LINK) $(INDEP_HDR) $(BWTHDR)
	@mkdir -p build
	$(CC) $(SANFLAGS) $(INDEP_DEFS) -Isrc -I$(INDEP_DIR) $(INDEP_DIR)/conform.c $(INDEP_COMMON) $(INDEP_LINK) -o $@ -lpthread
build/indep-membench: $(INDEP_DIR)/membench.c $(INDEP_COMMON) $(INDEP_LINK) $(INDEP_HDR) $(BWTHDR)
	@mkdir -p build
	$(CC) $(CFLAGS) $(INDEP_DEFS) -Isrc -I$(INDEP_DIR) $(INDEP_DIR)/membench.c $(INDEP_COMMON) $(INDEP_LINK) -o $@ -lpthread
build/indep-stats: $(INDEP_DIR)/stats.c $(INDEP_COMMON) $(INDEP_DIR)/impl_ref.c $(INDEP_HDR) $(BWTSRC) $(BWTHDR)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc -I$(INDEP_DIR) $(INDEP_DIR)/stats.c $(INDEP_COMMON) $(INDEP_DIR)/impl_ref.c $(BWTSRC) -o $@ -lpthread -lm
check-independence: build/indep-conform build/indep-conform-asan
	./build/indep-conform
	./build/indep-conform-asan --quick --random 25 --hostile 6
ifeq ($(INDEP_PYCHECK),1)
	rm -rf build/indep-dump && ./build/indep-conform --dump build/indep-dump
	python3 $(INDEP_DIR)/check_vectors.py $(INDEP_DIR)/vectors/v1.txt build/indep-dump
endif
independence-vectors: build/indep-gen-vectors
	./build/indep-gen-vectors > $(INDEP_DIR)/vectors/v1.txt.new && mv $(INDEP_DIR)/vectors/v1.txt.new $(INDEP_DIR)/vectors/v1.txt
.PHONY: check-independence independence-vectors

# Suffix sorting on the crew under ThreadSanitizer: BWT and indexes at 2-16 threads equal to one thread, exact inverse,
# and no TSan report beyond the benign libsais races named (with the reasoning) in tests/tsan.supp. The optimised build
# repeats the determinism check 20 times.
TSANFLAGS ?= -O1 -g -fsanitize=thread -fno-omit-frame-pointer
SAISTSAN  := tests/test_sais_tsan.c src/algo/sais/sais.c src/algo/sais/sais.h src/algo/par.c src/algo/par.h
build/test-sais-tsan: $(SAISTSAN)
	$(CC) $(TSANFLAGS) -Isrc tests/test_sais_tsan.c src/algo/sais/sais.c src/algo/par.c -o $@ -lpthread
build/test-sais-threads: $(SAISTSAN)
	$(CC) $(CFLAGS) -Isrc tests/test_sais_tsan.c src/algo/sais/sais.c src/algo/par.c -o $@ -lpthread
check-tsan: build/test-sais-tsan build/test-sais-threads
	TSAN_OPTIONS="halt_on_error=1 suppressions=$(CURDIR)/tests/tsan.supp" ./build/test-sais-tsan
	./build/test-sais-threads 20
.PHONY: check-tsan
# Assembly kernels (src/arch/<isa>/*.S) against their C references, optimised and with sanitizers; with NO_ASM=1 the
# references only.
build/test-asm: tests/test_asm.c src/kolmo.c $(KOLMO_INCLUDES) build/libkolmoarch.a
	$(CC) $(CFLAGS) $(FPFLAGS) $(DEFS) $(INC) $< build/libkolmoarch.a -o $@ $(LIBS)
build/test-asm-asan: tests/test_asm.c src/kolmo.c $(KOLMO_INCLUDES) $(ARCHSRC)
	$(CC) $(SANFLAGS) $(FPFLAGS) $(DEFS) $(INC) $< $(ARCHSRC) -o $@ $(LIBS)
check-asm: build/test-asm build/test-asm-asan
	./build/test-asm
	./build/test-asm-asan
# CPU kernels (src/arch) against their C references, and whole frames with the kernels on and off; optimised and
# with sanitizers.
build/test-arch: tests/test_arch.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch.a
	$(CC) $(CFLAGS) $(FPFLAGS) $(DEFS) $(INC) $< build/libkolmoarch.a -o $@ $(LIBS)
build/test-arch-asan: tests/test_arch.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch-asan.a
	$(CC) $(SANFLAGS) $(FPFLAGS) $(DEFS) $(INC) $< build/libkolmoarch-asan.a -o $@ $(LIBS)
check-arch: build/test-arch build/test-arch-asan
	./build/test-arch
	./build/test-arch-asan
# Format 2 (codecs 19-21, 23; 22 refused): leaves, audio and video blocks, damaged payloads, file API
build/test-format2: tests/test_format2.c src/kolmo.c $(KOLMO_INCLUDES) build/libkolmoarch.a
	$(CC) $(CFLAGS) $(FPFLAGS) $(DEFS) $(INC) $< build/libkolmoarch.a -o $@ $(LIBS)
build/test-format2-asan: tests/test_format2.c src/kolmo.c $(KOLMO_INCLUDES) $(ARCHSRC)
	$(CC) $(SANFLAGS) $(FPFLAGS) $(DEFS) $(INC) $< $(ARCHSRC) -o $@ $(LIBS)
check-format2: build/test-format2 build/test-format2-asan
	./build/test-format2
	./build/test-format2-asan
# Metadata (plan/meta.c: header parsers on valid and mutated files) and the ARM64 branch transform
build/test-meta: tests/test_meta.c src/kolmo.c $(KOLMO_INCLUDES) build/libkolmoarch.a
	$(CC) $(CFLAGS) $(FPFLAGS) $(DEFS) $(INC) $< build/libkolmoarch.a -o $@ $(LIBS)
build/test-meta-asan: tests/test_meta.c src/kolmo.c $(KOLMO_INCLUDES) $(ARCHSRC)
	$(CC) $(SANFLAGS) $(FPFLAGS) $(DEFS) $(INC) $< $(ARCHSRC) -o $@ $(LIBS)
check-meta: build/test-meta build/test-meta-asan
	./build/test-meta
	./build/test-meta-asan
# --target (features-a): parsing, calibration, chunk merging; trained profiles and dictionaries report
# KOLMO_ERR_UNSUPPORTED (not available without library codecs).
build/test-profile: tests/test_profile.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch.a
	$(CC) $(CFLAGS) $(FPFLAGS) $(DEFS) $(INC) $< build/libkolmoarch.a -o $@ $(LIBS)
build/test-profile-asan: tests/test_profile.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch-asan.a
	$(CC) $(SANFLAGS) $(FPFLAGS) $(DEFS) $(INC) $< build/libkolmoarch-asan.a -o $@ $(LIBS)
check-profile: build/test-profile build/test-profile-asan
	./build/test-profile
	KOLMO_SKIP_CALIBRATE=1 ./build/test-profile-asan
.PHONY: check-profile
# Queryable archives (IDX1, column-split table blocks) and deduplicating archives (DDP1), with sanitizers and optimised
build/test-features-b-asan: tests/test_features_b.c src/kolmo.c $(KOLMO_INCLUDES) $(ARCHSRC)
	$(CC) $(SANFLAGS) $(FPFLAGS) $(DEFS) $(INC) tests/test_features_b.c src/kolmo.c $(ARCHSRC) -o $@ $(LIBS)
build/test-features-b: tests/test_features_b.c build/libkolmo.a
	$(CC) $(CFLAGS) $(INC) $^ -o $@ $(LIBS)
check-features-b: build/test-features-b build/test-features-b-asan build/kolmo
	./build/test-features-b
	./build/test-features-b-asan 7
	sh tests/test_features_b_cli.sh build/kolmo
.PHONY: check-features-b
# The memory model (docs/MEMORY-MODEL.md): frame declaration, governor, budgets mid-run, forced budgets, forged frames
build/test-memdyn: tests/test_memdyn.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch.a
	$(CC) $(CFLAGS) $(FPFLAGS) $(DEFS) $(INC) $< build/libkolmoarch.a -o $@ $(LIBS)
build/test-memdyn-asan: tests/test_memdyn.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch-asan.a
	$(CC) $(SANFLAGS) $(FPFLAGS) $(DEFS) $(INC) $< build/libkolmoarch-asan.a -o $@ $(LIBS)
check-memdyn: build/test-memdyn build/test-memdyn-asan
	./build/test-memdyn
	./build/test-memdyn-asan --quick
.PHONY: check-memdyn check-srb-threads-tsan
# kreflate (src/algo/kreflate.c): exact reconstruction of deflate streams from their content plus a diff. A standalone
# module, not yet part of the library (the PDF lane will call it). The unit test makes its own deflate streams; the
# fuzz target runs under ASan/UBSan with the local driver for a few seconds over fuzz/corpus/kreflate.
KRFSRC := src/algo/kreflate.c src/algo/kreflate.h
build/test-kreflate: tests/test_kreflate.c $(KRFSRC)
	@mkdir -p build
	$(CC) $(CFLAGS) $(INC) tests/test_kreflate.c src/algo/kreflate.c -o $@
build/test-kreflate-asan: tests/test_kreflate.c $(KRFSRC)
	@mkdir -p build
	$(CC) $(SANFLAGS) $(FPFLAGS) $(INC) tests/test_kreflate.c src/algo/kreflate.c -o $@
build/fuzz-kreflate-asan: fuzz/fuzz_kreflate.c fuzz/run_local.c $(KRFSRC)
	@mkdir -p build
	$(CC) $(SANFLAGS) $(FPFLAGS) $(INC) -Ifuzz fuzz/fuzz_kreflate.c fuzz/run_local.c src/algo/kreflate.c -o $@
check-kreflate: build/test-kreflate build/test-kreflate-asan build/fuzz-kreflate-asan
	./build/test-kreflate
	./build/test-kreflate-asan
	./build/fuzz-kreflate-asan -20 fuzz/corpus/kreflate/*
.PHONY: check-kreflate
check-rc: check-kreflate check-decoder-hardening check-kjpg check-meta check-memdyn check-features-b check-native check-bwt check-kernels check-scan check-lines check-dec64 check-fastint check-planner-ownership check-cmimg check-cmpar check-cm4 check-rc-options check-fqfam check-dispatch check-asm check-arch check-format2 check-profile
.PHONY: check-meta check-rc check-features-b check-bwt check-kernels check-scan check-lines check-dec64 check-fastint check-planner-ownership check-cmimg check-cmpar check-cm4 check-fqfam check-dispatch check-asm check-arch check-format2
# size ledger and level-order gate on the committed corpus (benchmark/ledger/ledger.py; --write to refresh)
check-ledger: build/kolmo
	python3 benchmark/ledger/ledger.py build/kolmo

check-sanitizers: build/kolmoparallel-asan build/kolmoresource-asan build/test-levels-asan build/test-harden-asan build/test-v12-corpus-asan build/test-stream-zero-asan build/test-stream-index-asan
	./build/test-levels-asan
	./build/test-v12-corpus-asan tests/v12
	./build/test-harden-asan
	./build/test-stream-zero-asan
	./build/test-stream-index-asan
	./build/kolmoresource-asan
	./build/kolmoparallel-asan
build/test-harden-asan: tests/test_harden.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch-asan.a
	$(CC) $(SANFLAGS) $(FPFLAGS) $(DEFS) $(INC) tests/test_harden.c src/kolmo.c build/libkolmoarch-asan.a -o $@ $(LIBS)
build/test-v12-corpus-asan: tests/test_v12_corpus.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch-asan.a
	$(CC) $(SANFLAGS) $(FPFLAGS) $(DEFS) $(INC) tests/test_v12_corpus.c src/kolmo.c build/libkolmoarch-asan.a -o $@ $(LIBS)

# Shared library for language bindings (Python, Rust): everything rebuilt -fPIC into build/pic.
SOEXT := $(if $(filter Darwin,$(UNAME_S)),dylib,so)
build/pic/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -fPIC $(DEFS) $(INC) -c $< -o $@
build/pic/%.o: %.S
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -fPIC $(DEFS) $(INC) -c $< -o $@
build/pic/%.o: %.m
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -fPIC $(DEFS) $(INC) -fobjc-arc -c $< -o $@
lib: build/libkolmo.$(SOEXT)
build/libkolmo.$(SOEXT): src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) $(ARCHPIC)
	@mkdir -p build
	$(CC) $(CFLAGS) $(FPFLAGS) -fPIC -shared $(DEFS) $(INC) src/kolmo.c $(ARCHPIC) -o $@ $(LIBS)

clean:
	rm -rf build
.PHONY: all clean lib check check-sanitizers

# Optional lower-memory archive encoder.
build/kolmo-cm20: src/cli/cli.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch.a
	$(CC) $(CFLAGS) $(FPFLAGS) -DCM_BB_MAX=20 $(DEFS) $(INC) src/cli/cli.c src/cli/features.c src/kolmo.c build/libkolmoarch.a -o $@ $(LIBS)

# The compact variant retains the standard Ultra bitstream and table sizes elsewhere.
build/kolmo-cm-compact: src/cli/cli.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) build/libkolmoarch.a
	$(CC) $(CFLAGS) $(FPFLAGS) -DKOLMO_CM_COMPACT $(DEFS) $(INC) src/cli/cli.c src/cli/features.c src/kolmo.c build/libkolmoarch.a -o $@ $(LIBS)

build/cm-reference.o: tests/test_cm_compact.c src/codecs/cm.c $(KHDR)
	@mkdir -p build
	$(CC) $(CFLAGS) -c $< -o $@

build/cm-compact-test: tests/test_cm_compact.c src/codecs/cm.c build/cm-reference.o build/libkolmoarch.a
	$(CC) $(CFLAGS) -DKOLMO_CM_COMPACT $< build/cm-reference.o build/libkolmoarch.a -lpthread -lm -o $@

check-cm-compact: build/cm-compact-test
	./build/cm-compact-test
.PHONY: check-cm-compact

# Research build (-DKOLMO_FRONTIER, not part of `make all`). Its experimental table/lag blocks are coded with R_LZH
# (KLZH2, codec 32) since version 12; nothing in it needs a codec library.
FRONTIER_SRC := src/experimental/frontier_dna.c src/experimental/frontier_table.c src/experimental/frontier_prefix.c src/experimental/frontier_pcm.c src/experimental/frontier_lag.c src/experimental/frontier_shuffle.c src/experimental/frontier_runs.c
FRONTIER_HDR := src/experimental/frontier_dna.h src/experimental/frontier_table.h src/experimental/frontier_prefix.h src/experimental/frontier_pcm.h src/experimental/frontier_lag.h src/experimental/frontier_shuffle.h src/experimental/frontier_runs.h
build/kolmo-frontier: src/cli/cli.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) $(FRONTIER_SRC) $(FRONTIER_HDR) build/libkolmoarch.a
	$(CC) $(CFLAGS) $(FPFLAGS) $(DEFS) -DKOLMO_FRONTIER $(INC) src/cli/cli.c src/cli/features.c src/kolmo.c $(FRONTIER_SRC) build/libkolmoarch.a -o $@ $(LIBS)

build/kolmo-tar-file-test: tests/test_tar_file.c src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) $(FRONTIER_SRC) $(FRONTIER_HDR) build/libkolmoarch.a
	$(CC) $(CFLAGS) $(FPFLAGS) $(DEFS) -DKOLMO_FRONTIER $(INC) $< $(FRONTIER_SRC) build/libkolmoarch.a -o $@ $(LIBS)

check-tar-files: build/kolmo-tar-file-test
	./build/kolmo-tar-file-test
.PHONY: check-tar-files

check-frontier-dna: build/kolmo build/kolmo-frontier
	python3 tests/test_frontier_dna.py $^
.PHONY: check-frontier-dna

build/frontier-test: tests/frontier.c $(FRONTIER_SRC) $(FRONTIER_HDR)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SANFLAGS) tests/frontier.c $(FRONTIER_SRC) -o $@


build/libkolmo-frontier.$(SOEXT): src/kolmo.c src/kolmo.h $(KOLMO_INCLUDES) $(FRONTIER_SRC) $(FRONTIER_HDR) $(ARCHPIC)
	$(CC) $(CFLAGS) $(FPFLAGS) -fPIC -shared $(DEFS) -DKOLMO_FRONTIER $(INC) src/kolmo.c $(FRONTIER_SRC) $(ARCHPIC) -o $@ $(LIBS)

# Standalone research codecs (not part of kolmo): see experimental.mk. None of them uses a codec library. Bench tools
# that compare against zstd, LZ4, Brotli or xz (benchmark/rc3w2/native/natbench.c and other benchmark/ sources) are
# not built by this Makefile and are left as they were; they need those libraries from the system to build.
include experimental.mk
