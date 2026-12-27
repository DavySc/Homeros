include Makefile
rvprobe: $(OBJS) san-objs | build/san
	gcc $(WARN) $(CPPFLAGS) $(SAN) -Itests -o $(OUT) /home/claude/rv/p.c $(call o,san,$(SRCS)) $(OBJS) $(LIBS)
