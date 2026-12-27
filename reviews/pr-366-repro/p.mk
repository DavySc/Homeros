include Makefile
RS = $(filter-out %/x.o,$(call o,rel,$(SRCS)))
RELF = -O1 -g -fsanitize=address,undefined
$(eval $(call objects,rel,gcc,RELF))
probe: $(OBJS) $(RS)
	gcc -g $(RELF) $(CPPFLAGS) -Iinclude -I$(CURDIR)/tests/x -o /tmp/w/probe /tmp/w/probe.c $(RS) $(OBJS) $(LIBS)
