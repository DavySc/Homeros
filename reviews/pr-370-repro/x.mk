rvbin:
	gcc $(WARN) $(CPPFLAGS) $(SAN) -o build/san/test_rv tests/test_rv.c $(call o,san,$(SRCS)) $(OBJS) $(LIBS)
