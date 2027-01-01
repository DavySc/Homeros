include Makefile
probe-link:
	gcc $(CPPFLAGS) $(SAN) -Isrc/sql -Iinclude -o $(OUT) $(IN) $(call o,san,$(SRCS)) $(OBJS) $(LIBS)
