rvobjs: $(OBJS)
	@mkdir -p build/rvo
	@for f in $(SRCS); do echo $$f; done > build/rvo/list
	@xargs -P4 -n1 sh /home/claude/rv/cc1.sh "gcc $(WARN) $(CPPFLAGS) -O2 -c" < build/rvo/list
rv-%:
	gcc $(WARN) -Wno-error $(CPPFLAGS) -Itests -O2 -o build/rv_$* /home/claude/rv/$*.c build/rvo/*.o $(OBJS) $(LIBS)
