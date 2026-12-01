bench: $(OBJS)
	gcc $(WARN) -O2 $(CPPFLAGS) -I. -o build/bench /tmp/rv/repro/bench.c $(LIB_SRCS) $(OBJS) $(LIBS)
