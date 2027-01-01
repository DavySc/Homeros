# The engine thread (DESIGN.md "The one exception"): pthreads, also for the
# Windows link (mingw's winpthreads, through zig cc)
LIBS += -pthread
# homeros-clr, the .NET engine (src/debug/clr/): a program of its own beside
# the editor, as homeros-infoview, so ICorDebug's threads and the runtime it
# loads stay out of the editor; dlopen for dbgshim, -rdynamic for its
# waitpid (clr.c)
CLR = src/debug/clr/clr.c src/debug/engine/ppdb.c $(call pick,uni)
CLR_FLAGS = -D_GNU_SOURCE -rdynamic
CLR_LIBS = -ldl -pthread -Wl,-rpath,'$$ORIGIN'
homeros: homeros-clr
homeros-clr: $(CLR)
	$(CC) $(WARN) $(CLR_FLAGS) $(CFLAGS) -o $@ $^ $(CLR_LIBS)
compilers: build/gcc/homeros-clr build/clang/homeros-clr
build/gcc/homeros-clr: $(CLR) | build/gcc
	gcc $(WARN) $(CLR_FLAGS) -O2 -o $@ $^ $(CLR_LIBS)
build/clang/homeros-clr: $(CLR) | build/clang
	clang $(WARN) $(CLR_FLAGS) -O2 -o $@ $^ $(CLR_LIBS)
# libasan linked in: a shared one's dlopen looks from its own RUNPATH, not this program's $ORIGIN (test_debug_clr)
test flows tsan: build/san/homeros-clr
build/san/homeros-clr: $(CLR) | build/san
	gcc $(WARN) $(CLR_FLAGS) $(SAN) -static-libasan -o $@ $^ $(CLR_LIBS)
# its link for make unused: main, and waitpid, which the runtime's debugging code calls
UNUSED_PROGS += homeros-clr
UNUSED_homeros-clr = $(CLR)
UNUSED_LIBS_homeros-clr = $(CLR_LIBS) -Wl,-u,waitpid
build/unused/o/src/debug/clr/clr.o: UNUSED += -D_GNU_SOURCE

# The Disassembly window's decoder and formatter: Zydis at the release
# src/debug/zydis.nix pins, fetched once per release, built as a library
# with our compiler but outside our warnings (third-party code, as Bombus
# in src/sqlfmt/build.mk); the encoder is left out, and the linker takes
# only the objects used (each named by its package: both have a String.c).  build/zydis-win/ is the Windows twin.
ZYDIS = build/zydis/src
ZYDIS_FLAGS = -DZYDIS_STATIC_BUILD -DZYCORE_STATIC_BUILD -I$(ZYDIS)/include -I$(ZYDIS)/dependencies/zycore/include
CPPFLAGS += $(ZYDIS_FLAGS)
OBJS += build/zydis/libzydis.a
wincc: | $(ZYDIS)

$(ZYDIS): src/debug/zydis.nix
	rm -rf build/zydis/src
	mkdir -p build/zydis
	cp -r $$(nix eval --raw -f $< outPath) build/zydis/src
	chmod -R u+w build/zydis/src

build/zydis/libzydis.a build/zydis-win/libzydis.a: $(ZYDIS)
	@mkdir -p $(@D)/o
	rm -f $@
	for f in $$(ls $(ZYDIS)/src/*.c | grep -v /Encoder) $(ZYDIS)/dependencies/zycore/src/*.c; do o=$(@D)/o/$$(basename $$(dirname $$(dirname $$f)))-$$(basename $$f .c).o; \
	  $(if $(findstring win,$@),zig cc -target x86_64-windows-gnu,$(CC)) -std=c17 -O2 $(ZYDIS_FLAGS) -I$(ZYDIS)/src -c $$f -o $$o && ar rcs $@ $$o || exit 1; \
	done
