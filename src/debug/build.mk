# The engine thread (DESIGN.md "The one exception"): pthreads, also for the
# Windows link (mingw's winpthreads, through zig cc)
LIBS += -pthread
# homeros-clr, the .NET engine (src/debug/clr/): a program of its own beside
# the editor, as homeros-infoview, so ICorDebug's threads and the runtime it
# loads stay out of the editor; dlopen for dbgshim, -rdynamic for its
# waitpid (clr.c)
CLR = src/debug/clr/clr.c src/debug/engine/ppdb.c $(call pick,uni)
CLR_FLAGS = -D_GNU_SOURCE -rdynamic
CLR_LIBS = -ldl -pthread
homeros: homeros-clr
homeros-clr: $(CLR)
	$(CC) $(WARN) $(CLR_FLAGS) $(CFLAGS) -o $@ $^ $(CLR_LIBS)
compilers: build/gcc/homeros-clr build/clang/homeros-clr
build/gcc/homeros-clr: $(CLR) | build/gcc
	gcc $(WARN) $(CLR_FLAGS) -O2 -o $@ $^ $(CLR_LIBS)
build/clang/homeros-clr: $(CLR) | build/clang
	clang $(WARN) $(CLR_FLAGS) -O2 -o $@ $^ $(CLR_LIBS)
test flows: build/san/homeros-clr
build/san/homeros-clr: $(CLR) | build/san
	gcc $(WARN) $(CLR_FLAGS) $(SAN) -o $@ $^ $(CLR_LIBS)
