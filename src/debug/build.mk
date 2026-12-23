# The engine thread (DESIGN.md "The one exception"): pthreads, also for the
# Windows link (mingw's winpthreads, through zig cc)
LIBS += -pthread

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
