include Makefile
sanbin: $(OBJS) | build/san
	gcc $(WARN) $(CPPFLAGS) $(SAN) -o build/san/homeros $(call o,san,$(SRCS)) src/main.c $(OBJS) $(LIBS)
onetest:
	gcc $(WARN) $(CPPFLAGS) $(SAN) -o build/san/test_$(T) $(TSRC) $(call o,san,$(SRCS)) $(OBJS) $(LIBS)
# an -O2 binary of a repro against the gcc -O2 objects
o2: 
	gcc $(WARN) $(CPPFLAGS) -O2 -o $(OUT) $(TSRC) $(SRCS) $(OBJS) $(LIBS)
