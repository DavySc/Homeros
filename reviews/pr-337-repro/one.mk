include Makefile
one: $(OBJS) san-objs ; $(call tests,$(TESTS),$(SAN),san)
