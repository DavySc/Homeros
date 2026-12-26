# Package 18: Bombus at the commit src/sqlfmt/bombus.nix pins, fetched once
# per commit and built as a library with our compiler but outside our
# warnings, since it is third-party code; build/bombus-win/ is the Windows
# twin (tools/winpass.sh, the trial build).
BOMBUS = build/bombus/src
CPPFLAGS += -I$(BOMBUS)/include
OBJS += build/bombus/libbombus.a
wincc: | $(BOMBUS)

$(BOMBUS): src/sqlfmt/bombus.nix
	rm -rf build/bombus/src
	mkdir -p build/bombus
	cp -r $$(nix eval --raw -f $< outPath) build/bombus/src
	chmod -R u+w build/bombus/src

build/bombus/libbombus.a build/bombus-win/libbombus.a: $(BOMBUS)
	@mkdir -p $(@D)/o
	rm -f $@
	for f in $(BOMBUS)/src/*.c $(BOMBUS)/tools/config.c; do o=$(@D)/o/$$(basename $$f .c).o; \
	  $(if $(findstring win,$@),zig cc -target x86_64-windows-gnu,$(CC)) -std=c17 -O2 -I$(BOMBUS)/include -c $$f -o $$o && ar rcs $@ $$o || exit 1; \
	done
