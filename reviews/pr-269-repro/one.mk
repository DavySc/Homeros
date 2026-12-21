include Makefile
one:
	$(call tests,$(T),$(SAN),san)
.DEFAULT_GOAL := one
