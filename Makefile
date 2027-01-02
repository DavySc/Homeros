# Homeros.  `make` builds the editor; `make check` runs every check
# (CLAUDE.md: "Every merge runs the whole check"); `make planted` shows that
# each check fails on a planted bug.
#
# A module comes from src/<module>/ once its package exists there, else from
# the reference implementation in ref/.  Package 6 owns both grid and tty.
# Modules, tests, fuzzers and plants are found by name, so a package adds
# files in its own places and never edits this one.

SHELL = /bin/bash
# crash journals and in-place backups of test runs (file.h) stay out of $HOME,
# and one left by a crashed run never reaches the next: each target that
# opens files starts with none (override, and the rm names the path: a
# value from the command line or make -e never points it at a real one)
override export XDG_STATE_HOME := $(CURDIR)/build/state

BASE = text undo uni core keys grid tty loop file syntax theme tools git lsp infoview kitten debug
# src/win/ (package 9) is the Windows build's, cross-compiled on its own
MODULES = $(BASE) $(filter-out $(BASE) win,$(patsubst src/%/,%,$(wildcard src/*/)))
# the debugger's engine thread has its own directory (DESIGN.md "The one
# exception", rule 4; debug-dirs below)
pick = $(if $(wildcard src/$(1)/*.c),$(wildcard src/$(1)/*.c),ref/$(1).c) $(wildcard src/$(1)/engine/*.c)
SRCS := $(foreach m,$(MODULES),$(call pick,$(m)))

# A package that needs a library or code outside our warnings (FreeType,
# Wayland, tree-sitter's runtime and grammars) says so in src/<module>/build.mk:
# it adds to CPPFLAGS and LIBS, and to OBJS objects built by its own rules
# (into build/<module>/).  The window backend (src/wl/) adds -DHOMEROS_WL.
CPPFLAGS =
LIBS =
OBJS =
.DEFAULT_GOAL := homeros
-include $(wildcard src/*/build.mk)

# the unit tests link everything (a test may include src/main.c, which
# names the window backend); the fuzzers and drivers everything but the
# terminal and the window (the tools and git spawn through the loop)
LIB_SRCS := $(filter-out $(call pick,tty) $(call pick,wl),$(SRCS))

CC ?= cc
CFLAGS ?= -O2
WARN = -std=c17 -D_DEFAULT_SOURCE -Wall -Wextra -Werror -Iinclude
SAN = -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all
FUZZ = -O1 -g -fsanitize=fuzzer-no-link,address,undefined -fno-sanitize-recover=all
TSAN = -O1 -g -fsanitize=thread -fno-omit-frame-pointer
FUZZ_SECONDS ?= 30
CONFORM_N ?= 2000
UNDO_N ?= 5000

homeros: $(SRCS) $(OBJS) src/main.c include/*.h
	$(CC) $(WARN) $(CPPFLAGS) $(CFLAGS) -o $@ $(SRCS) src/main.c $(OBJS) $(LIBS)

# SRCS compiled once for each set of flags, into build/<dir>/o/ (-MMD lists
# each object's headers), so a test, a driver and the editor only link:
# each of them compiled every source again before
o = $(patsubst %.c,build/$(1)/o/%.o,$(2))
define objects
build/$(1)/o/%.o: %.c
	@mkdir -p $$(@D)
	$(2) $$(WARN) $$(CPPFLAGS) $$($(3)) -MMD -MP -c -o $$@ $$<
-include $$(wildcard $$(patsubst %.c,build/$(1)/o/%.d,$$(SRCS)))
endef
$(eval $(call objects,san,gcc,SAN))
$(eval $(call objects,fuzz,clang,FUZZ))
$(eval $(call objects,tsan,gcc,TSAN))
STACK = -O2 -fcallgraph-info=su
$(eval $(call objects,stack,gcc,STACK))
UNUSED = -O0 -ffunction-sections
$(eval $(call objects,unused,gcc,UNUSED))
MCDC = -O0 -g --coverage -fcondition-coverage
$(eval $(call objects,mcdc,gcc-14,MCDC))
# in parallel, as they are independent; the checks that use them stay in order
J ?= $(shell nproc)
san-objs fuzz-objs tsan-objs: $(OBJS) ; @$(MAKE) -s -j$(J) $(call o,$(@:-objs=),$(SRCS))

build:
	@mkdir -p $@
build/%:
	@mkdir -p $@

# both compilers, warnings as errors
compilers: $(OBJS) | build/gcc build/clang
	gcc $(WARN) $(CPPFLAGS) -O2 -o build/gcc/homeros $(SRCS) src/main.c $(OBJS) $(LIBS)
	clang $(WARN) $(CPPFLAGS) -O2 -o build/clang/homeros $(SRCS) src/main.c $(OBJS) $(LIBS)

# unit tests and the recorded Neovim traces, under ASan and UBSan
TESTS = $(patsubst tests/test_%.c,%,$(wildcard tests/test_*.c))
# $(call tests,names,sanitizer flags,build directory): each test linked with
# that directory's objects
tests = @for t in $(1); do \
	  gcc $(WARN) $(CPPFLAGS) $(2) -o build/$(3)/test_$$t tests/test_$$t.c $(call o,$(3),$(SRCS)) $(OBJS) $(LIBS) || exit 1; \
	  ./build/$(3)/test_$$t || { echo "FAIL test_$$t"; exit 1; }; done
test: build/san/homeros build/san/conform_drv
	@rm -rf build/state
	$(call tests,$(TESTS),$(SAN),san)
	python3 tools/conform.py build/san/conform_drv --replay tests/conform-recorded.json
	python3 tools/conform.py build/san/conform_drv --replay tests/conform-mc-recorded.json
	@python3 tests/paste.py build/san/homeros -t 40000 || { echo "FAIL paste"; exit 1; }
	@python3 tests/paste.py -b build/san/homeros -t 10000000 || { echo "FAIL paste -b"; exit 1; }
	@python3 tests/hup.py build/san/homeros || { echo "FAIL hup"; exit 1; }
	@python3 tests/start.py build/san/homeros || { echo "FAIL start"; exit 1; }
	@python3 tests/ctrlz.py build/san/homeros || { echo "FAIL ctrlz"; exit 1; }
	@python3 tests/watch.py build/san/homeros || { echo "FAIL watch"; exit 1; }

# the editor under ASan and UBSan, for the tests that drive the binary
build/san/homeros: $(OBJS) san-objs | build/san
	gcc $(WARN) $(CPPFLAGS) $(SAN) -o $@ $(call o,san,$(SRCS)) src/main.c $(OBJS) $(LIBS)

# the conformance driver, for test, conform and commands
build/san/conform_drv: $(OBJS) san-objs | build/san
	gcc $(WARN) $(CPPFLAGS) $(SAN) -o $@ tests/conform_drv.c $(call o,san,$(LIB_SRCS)) $(OBJS) $(LIBS)

# end-to-end flows (tests/flow.c): the editor in a terminal, used as Davy
# uses it, across every module a task touches; a big feature adds its flow
# as tests/flow_<name>.txt (CLAUDE.md, "The check")
FLOWS = $(wildcard tests/flow_*.txt)
flows: build/san/homeros
	gcc $(WARN) $(CPPFLAGS) $(SAN) -o build/san/flow tests/flow.c $(call o,san,$(call pick,uni))
	@for f in $(FLOWS); do ./build/san/flow build/san/homeros $$f || { echo "FAIL $$f"; exit 1; }; done

# libFuzzer, each target against a simple model, FUZZ_SECONDS each; an input
# that runs 20 s is a hang and fails (a planted bug once spun 20 min).  A
# directory tests/fuzz_<name>/ holds seed inputs, copied so a run never
# changes them: a resumable wire reader's plant survived 8.0 million runs
# from empty in 300 s (package 22, measured).  Seeded runs take any length:
# -max_len=256 cut a 400-byte seed and its bug at byte 300 went unfound in
# 19.4 million runs (PR 114 review)
FUZZERS = $(patsubst tests/fuzz_%.c,%,$(wildcard tests/fuzz_*.c))
fuzz: $(OBJS) fuzz-objs | build/fuzz
	@rm -rf build/state
	@for f in $(FUZZERS); do \
	  clang $(WARN) $(subst -no-link,,$(FUZZ)) $(CPPFLAGS) -o build/fuzz/fuzz_$$f tests/fuzz_$$f.c $(call o,fuzz,$(LIB_SRCS)) $(OBJS) $(LIBS) || exit 1; \
	  c=-max_len=256; if [ -d tests/fuzz_$$f ]; then c=build/fuzz/$$f.seeds; rm -rf $$c; cp -r tests/fuzz_$$f $$c; fi; \
	  ./build/fuzz/fuzz_$$f -max_total_time=$(FUZZ_SECONDS) -timeout=20 -artifact_prefix=build/fuzz/ $$c 2>build/fuzz/$$f.log \
	    || { tail -40 build/fuzz/$$f.log; echo "FAIL fuzz_$$f"; exit 1; }; \
	  echo "fuzz_$$f: $$(grep -m1 -o 'Done [0-9]* runs in [0-9]* second(s)' build/fuzz/$$f.log)"; done

# Vim keys against nvim --headless on random sequences.  The random checks
# (conform, org-conform, undo-conform) take SEED, 1 by default, so a pull
# request's check is the same each run; CI's nightly run (nightly.yml) takes a
# fresh SEED, and what it finds is reduced, then fixed or listed
# (tests/conform-known.json)
conform: build/san/conform_drv
	@rm -rf build/state
	python3 tools/conform.py build/san/conform_drv $(CONFORM_N) $${SEED:-1}

# which commands of Neovim's own index Homeros lacks (tools/commands.py)
commands: build/san/conform_drv
	@rm -rf build/state
	@python3 tools/commands.py $<

# Org's parser and colours against Org itself (package 16): fresh random org
# texts fed to src/org and to emacs -Q --batch (org-element in
# tools/org_dump.el, font-lock in tools/org_faces.el, org-todo in
# tools/org_todo.el, what each line shows in tools/org_show.el, where
# org-open-at-point goes in tools/org_open.el)
ORG_N ?= 2000
org-conform: $(OBJS) san-objs | build/san
ifneq ($(wildcard src/org/*.c),)
	gcc $(WARN) $(CPPFLAGS) $(SAN) -o build/san/org_drv tests/org_drv.c $(call o,san,$(LIB_SRCS)) $(OBJS) $(LIBS)
	python3 tools/org_conform.py build/san/org_drv $(ORG_N) $${SEED:-1}
	python3 tools/org_conform.py -f build/san/org_drv $(ORG_N) $${SEED:-1}
	python3 tools/org_conform.py -t build/san/org_drv $$(($(ORG_N) / 2)) $${SEED:-1}
	python3 tools/org_conform.py -s build/san/org_drv $(ORG_N) $${SEED:-1}
	python3 tools/org_conform.py -o build/san/org_drv $(ORG_N) $${SEED:-1}
endif

# Neovim's undo tree against UndoTree.tla's rules (package 2's oracle);
# then the undo package against live nvim on one fake clock: short sequences
# with the real cap and with a cap of 3 that they reach, and long ones that
# reach the real cap (tools/undo_conform.py comes with package 2)
UNDO_CONFORM = python3 tools/undo_conform.py "gcc $(WARN) $(SAN)" $(call pick,text) $(call pick,undo) $(call pick,str) --
undo-diff: | build
	python3 design/ref/undo/undo_diff.py $(UNDO_N) 30 $${SEED:-2} | tee build/undo-diff.log
	grep -q ": 0 differ" build/undo-diff.log
ifneq ($(wildcard tools/undo_conform.py),)
	@seed=$${SEED:-1}; $(UNDO_CONFORM) $(UNDO_N) 60 1000 $$seed && \
	  $(UNDO_CONFORM) $(UNDO_N) 60 3 $$seed && $(UNDO_CONFORM) 10 4000 1000 $$seed
endif

# the debugger's tests again under ThreadSanitizer (DESIGN.md "The one
# exception", rule 6); a race report fails the run (exit status 66)
tsan: $(OBJS) tsan-objs | build/tsan
	$(call tests,$(filter debug%,$(TESTS)),$(TSAN),tsan)

# rule 4: the engine thread's code includes nothing from outside its own
# directory (a name with no path), and the editor's side reaches it only
# through the queue and the two message headers (types only).  Includes
# alone miss a prototype written by hand (PR 183's review, S1), so each
# file is compiled ($(CC), into build/debug-dirs) and nm -u lists what it
# calls: the engine's readers (all but the files that drive a target) call
# no target_, engine_, eval_, view_ or ask_ function, and debug.c none of
# those and no reader (rdi_, pdb_, ...): it has queue_* and session_start.
# And no engine file, the targeters too, uses a function or a variable of
# the editor's, nor the editor one of the engine's but queue_*, session_*
# and ask_*
DEBUG_TARGETERS = $(patsubst %,src/debug/engine/%.c,engine session eval view ask target)
debug-dirs: $(OBJS) san-objs | build/debug-dirs
	@bad=$$( (grep -HoE '# *include *"[^"]*"' src/debug/engine/*.[ch] | while IFS='"' read -r f h _; do \
	  case $$h in */*) echo "$$f$$h";; *) [ -e src/debug/engine/$$h ] || echo "$$f$$h";; esac; done; \
	  grep -Ho '#include "engine/[^"]*"' src/debug/*.[ch] | grep -v -E '"engine/(queue|session|ask)\.h"'; \
	  for f in $(filter-out $(DEBUG_TARGETERS),$(wildcard src/debug/engine/*.c)) src/debug/debug.c; do \
	    p='target|engine|eval|view|ask'; [ $$f = src/debug/debug.c ] && p="$$p|rdi|pdb|msf|conv|unwind|x64|load"; \
	    $(CC) $(WARN) $(CPPFLAGS) -c -o build/debug-dirs/o.o $$f || echo "$$f: does not compile"; \
	    nm -u build/debug-dirs/o.o | grep -o -E "U ($$p)_[a-z_0-9]+$$" | sed "s|^U |$$f: |"; done; \
	  u() { nm -u $$@ | sed -n 's/^ *U //p' | sort -u; }; d() { nm -g --defined-only $$@ | sed -n 's/.* [A-Z] //p' | sort -u; }; \
	  eng="$(filter build/san/o/src/debug/engine/%,$(call o,san,$(SRCS)))"; ed="$(filter-out build/san/o/src/debug/engine/%,$(call o,san,$(SRCS)))"; \
	  comm -12 <(u $$eng) <(d $$ed); comm -12 <(u $$ed) <(d $$eng) | grep -v -E '^(queue|session|ask)_') 2>/dev/null); \
	[ -z "$$bad" ] || { echo "FAIL debug-dirs: across the engine thread's wall: $$bad"; exit 1; }

# every TLA+ configuration; each .cfg's first line says pass or fail
specs:
	bash design/specs/check.sh

# what the C did must be what the models allow: the drivers log the steps of
# their runs, TLC checks that each history is a path of Save, SaveInPlace and
# FileReload, Lean that each undo gives the text Undo.lean's `jump` gives, and
# that sql.c sends what SqlRun.lean's `step` and Split.lean's `batches` send.
# The .cfg's number of states says the histories are as long as before: some
# bugs only cut them short.  FileReload's also moves when an edit reads more
# or fewer keys (every 32nd polls the watch), Follows does not.  Not told apart
# here, test_file_save does: Save's "nofsync", SaveInPlace's "reuse"
follow: $(OBJS) san-objs
	@mkdir -p build/follow
	cp $(addprefix design/specs/,check.sh Save.tla SaveInPlace.tla FileReload.tla Journal.tla) $(wildcard tests/follow/*.tla tests/follow/*.cfg) build/follow
	@for t in test_file_save follow/reload follow/journal follow/undo; do \
	  gcc $(WARN) $(CPPFLAGS) -Itests $(SAN) -o build/follow/$${t##*/} tests/$$t.c $(call o,san,$(SRCS)) $(OBJS) $(LIBS) || exit 1; done
	@TRACE=/dev/fd/3 build/follow/test_file_save 3>build/follow/save.log >build/follow/save.out || { cat build/follow/save.out; exit 1; }
	@for m in Save SaveInPlace; do python3 tests/follow/save.py $$m build/follow/save.log >build/follow/$${m}T.tla || exit 1; done
	build/follow/reload 600 1 >build/follow/FileReloadT.tla
	build/follow/journal 60 1 >build/follow/JournalT.tla
	bash build/follow/check.sh
	build/follow/undo 200 1 >build/follow/undo.log
	cat design/proofs/Undo.lean tests/follow/UndoFollow.lean >build/follow/Undo.lean
	lean --run build/follow/Undo.lean build/follow/undo.log
	gcc $(WARN) $(CPPFLAGS) -Itests $(SAN) -o build/follow/sql tests/follow/sql.c $(call o,san,$(filter-out src/sql/sql.c src/sql/db.c,$(SRCS))) $(OBJS) $(LIBS)
	build/follow/sql 600 4 >build/follow/sql.log
	sed '/^\/-! # What the user/,$$d' design/proofs/c/HomerosProof/Split.lean | cat - <(echo end Homeros.Split) design/proofs/SqlRun.lean tests/follow/SqlFollow.lean >build/follow/Sql.lean
	lean --run build/follow/Sql.lean build/follow/sql.log

# a proof with sorry only warns, so look for it
lean: | build
	for f in design/proofs/*.lean; do lean $$f || exit 1; done 2>&1 | tee build/lean.log; test $${PIPESTATUS[0]} -eq 0
	! grep -q "sorry" build/lean.log

# the proofs down to machine code (design/proofs/c/README.md); not part of check
proofs:
	sh design/proofs/c/check.sh

# kernels with result contracts: every goal must prove, and the number of goals
# and the contracts' text stay as they are until a change says otherwise.  A
# meant change (or a merge of two): `make contracts` writes the new sum, and the
# four counts below are the ones `make frama` prints.  The counts hold for the
# Frama-C and provers nixpkgs.nix pins; a bump of the pin counts them again.
# mcdc exempts PROVED_TEXT (DO-333), not uni, whose contract admits prop's result
FRAMA_FILES = $(call pick,uni)
PROVED_TEXT = nls,nl_split,sum,spread,lens_up,find,text_len,text_lines,same,copied,text_read,text_chunk,text_line_start,text_line_of
CONTRACTS = cat include/*.h $(FRAMA_FILES) src/text/text.c $(wildcard src/lsp/u16.c) src/debug/engine/ppdb.c | grep -ozP '(?s)/\*@.*?\*/|//@[^\n]*' | sha256sum
contracts:
	$(CONTRACTS) > tests/contracts.sha256
frama: | build
	$(CONTRACTS) | cmp - tests/contracts.sha256 || { echo "WRONG: a contract's text changed; if meant, run make contracts"; exit 1; }
	why3 config detect >/dev/null
	frama-c -wp -wp-rte -wp-prover z3,cvc5 -wp-timeout 20 \
	  -cpp-extra-args="-Iinclude" $(FRAMA_FILES) | tee build/frama.log
	grep -qE "Proved goals: +270 / 270$$" build/frama.log
	frama-c -wp -wp-rte -wp-model Typed+ref -wp-check-memory-model -wp-prover z3,cvc5 -wp-timeout 40 \
	  -wp-fct $(PROVED_TEXT) \
	  -cpp-extra-args="-Iinclude -D_DEFAULT_SOURCE" src/text/text.c | tee build/frama-text.log
	grep -qE "Proved goals: +326 / 326$$" build/frama-text.log
ifneq ($(wildcard src/lsp/u16.c),)
	frama-c -wp -wp-rte -wp-prover z3,cvc5 -wp-timeout 20 -wp-fct lsp_u16,lsp_u16_byte,step \
	  -cpp-extra-args="-Iinclude" src/lsp/u16.c | tee build/frama-lsp.log
	grep -qE "Proved goals: +57 / 57$$" build/frama-lsp.log
endif
	frama-c -wp -wp-rte -wp-prover z3,cvc5 -wp-timeout 20 -wp-fct cu,cs \
	  -cpp-extra-args="-Iinclude" src/debug/engine/ppdb.c | tee build/frama-ppdb.log
	grep -qE "Proved goals: +77 / 77$$" build/frama-ppdb.log

# the Windows builds (packages 9 and 11): each package's src/<module>/check.sh
# cross-builds its tests with zig cc and runs them under Wine (package 9's on
# a virtual X display); a plant names the one module whose check can catch it
# (make win WIN=file), so it does not run the others' slow tests too
WIN = $(patsubst src/%/check.sh,%,$(wildcard src/*/check.sh))
win: wincc
	@for m in $(WIN); do echo "win: src/$$m/check.sh"; bash src/$$m/check.sh || exit 1; done

# every file of the Windows editor compiles for Windows under our warnings,
# so a POSIX call in a shared module fails here, not first in a trial build.
# Not the Wayland window (POSIX only).  It compiles only, so the distribution's
# FreeType and HarfBuzz headers in $(CPPFLAGS) serve (the Windows build links
# src/font/windows.nix's), OpenSSL's are openssl.nix's (src/sql), and it
# needs the sources, not $(OBJS)
WIN_SRCS = $(foreach m,$(filter-out wl,$(MODULES)),$(call pick,$(m))) $(wildcard src/win/*.c) src/main.c
wincc: build/openssl-win/lib/libssl.a | $(SYN)/src build/win
	@for f in $(WIN_SRCS); do zig cc -target x86_64-windows-gnu $(WARN) -Ibuild/openssl-win/include $(CPPFLAGS) -c -o build/win/cc.o $$f || exit 1; done
	zig rc /fo build/win/homeros.res assets/homeros.rc
	@echo "wincc: $(words $(WIN_SRCS)) files and the icon resource compile for Windows"
build/win:
	mkdir -p $@

check: compilers test flows tsan debug-dirs win fuzz conform commands org-conform undo-diff lean frama specs follow dupes unused stack cost mcdc trace
	@echo "check: all passed"

# copied code fails (CLAUDE.md: no duplication)
dupes:
	@python3 tools/dupes.py

# a function no path from a program's main reaches, though its own tests
# pass: finished work nobody wired in, or dead code.  Each program's links
# find them: the editor's, and each program of its own beside it, which its
# src/<module>/build.mk adds to UNUSED_PROGS with its sources (UNUSED_<p>)
# and libraries (UNUSED_LIBS_<p>); a function is unused when every link
# that holds its file drops it (a function whose address is in a file's data
# counts as reached when anything of that data is, since -fdata-sections is
# off); tests/unused-known.txt lists them exactly
UNUSED_PROGS += homeros
UNUSED_homeros = $(SRCS) src/main.c
UNUSED_LIBS_homeros = $(OBJS) $(LIBS)
unused: $(OBJS)
	@$(MAKE) -s -j$(J) $(sort $(foreach p,$(UNUSED_PROGS),$(call o,unused,$(UNUSED_$(p)))))
	@$(foreach p,$(UNUSED_PROGS),LC_ALL=C gcc -Wl,--gc-sections,--print-gc-sections -o build/unused/$(p) $(call o,unused,$(UNUSED_$(p))) $(UNUSED_LIBS_$(p)) 2>build/unused/$(p).log || { cat build/unused/$(p).log; exit 1; };)
	@python3 tools/unused.py $(foreach p,$(UNUSED_PROGS),$(p) $(call o,unused,$(filter-out src/main.c,$(UNUSED_$(p)))) --)

# every requirement in design/FEATURES.md has a test that names its id, or
# is on tests/trace-known.txt, which only shrinks (DO-178C's traceability)
trace:
	@python3 tools/trace.py

# MC/DC (DO-178C level A's structural coverage) of the modules whose fault
# loses or corrupts text or misreads a server: their tests, and their
# fuzzers on their committed seeds, each decision's conditions shown to act
# alone; tools/mcdc.py lists the gaps, which tests/mcdc-known.txt holds and
# which only shrink.  gcc 14's condition coverage, as clang 18's MC/DC
# leaves out a decision with a nested one or over 6 conditions.  Only what
# is the same for any build: not test_sql (a live server's timing moved one
# gap in 6 runs) and no random fuzz run (libFuzzer's mutations follow
# addresses: 400 unrelated functions linked in moved json.c's gaps, review
# of PR 194, measured); tests run with SEED=1
LEVEL_A = src/text/text.c src/undo/undo.c src/file/file.c src/file/load.c src/file/journal.c src/uni/uni.c src/sql/tds.c src/sql/tds_send.c src/sql/pg.c src/lsp/json.c
MCDC_TESTS = text text_rope undo undo_file undo_span file file_save file_eol file_journal file_core core_nomem uni uni_nvim lsp sql_send
MCDC_FUZZ = sql_tds sql_pg
# (umask 0 and a writable build/mcdc: under root test_file_save's child
# runs as nobody, and its counters count too)
mcdc: $(OBJS) | build/mcdc
	@$(MAKE) -s -j$(J) $(call o,mcdc,$(SRCS))
	@rm -rf build/state; find build/mcdc -name '*.gcda' -delete
	@chmod -R a+rwX build/mcdc; umask 0; for t in $(MCDC_TESTS); do \
	  gcc-14 $(WARN) $(CPPFLAGS) $(MCDC) -o build/mcdc/test_$$t tests/test_$$t.c $(call o,mcdc,$(SRCS)) $(OBJS) $(LIBS) || exit 1; \
	  SEED=1 ./build/mcdc/test_$$t >/dev/null || { echo "FAIL test_$$t"; exit 1; }; done
	@for f in $(MCDC_FUZZ); do \
	  clang $(WARN) $(CPPFLAGS) -fsanitize=fuzzer -o build/mcdc/fuzz_$$f tests/fuzz_$$f.c $(call o,mcdc,$(LIB_SRCS)) $(OBJS) $(LIBS) $$(gcc-14 -print-file-name=libgcov.a) || exit 1; \
	  ./build/mcdc/fuzz_$$f tests/fuzz_$$f/* >/dev/null 2>&1 || { echo "FAIL fuzz_$$f"; exit 1; }; done
	@python3 tools/mcdc.py --proved src/text/text.c:$(PROVED_TEXT) $(LEVEL_A)

# the deepest stack from main and the engine thread, from gcc's call graph
# with frame sizes, counting one call through a pointer a path (hypothesis
# that it is close: tools/stack.py says what it misses)
# (DO-178C's stack usage objective)
stack: $(OBJS)
	@$(MAKE) -s -j$(J) $(call o,stack,$(SRCS) src/main.c)
	@python3 tools/stack.py $(patsubst %.c,build/stack/o/%.ci,$(SRCS) src/main.c)

# instructions a key costs and allocations while drawing (tools/cost.py), on
# stack's objects, which are the editor's own -O2
cost: $(OBJS)
	@$(MAKE) -s -j$(J) $(call o,stack,$(SRCS))
	gcc $(WARN) $(CPPFLAGS) -O2 -o build/stack/cost tests/cost.c $(call o,stack,$(SRCS)) $(OBJS) $(LIBS)
	@python3 tools/cost.py build/stack/cost

# every function defined, file:line and signature: grep it before writing one
index:
	@grep -rnE '^(static )?[a-zA-Z_][a-zA-Z0-9_ *]*[ *][a-zA-Z_][a-zA-Z0-9_]*\([^;{]*(\{.*)?$$' --include=*.c src ref

planted:
	SHARD=$(SHARD) bash tools/planted.sh

# the Linux window's icon and launcher entry: wl.c's app_id "homeros"
# names homeros.desktop, whose Icon=homeros the hicolor theme resolves
PREFIX ?= $(HOME)/.local
install: homeros
	install -Dm755 homeros $(DESTDIR)$(PREFIX)/bin/homeros
	install -Dm644 assets/homeros.desktop $(DESTDIR)$(PREFIX)/share/applications/homeros.desktop
	install -Dm644 assets/homeros.svg $(DESTDIR)$(PREFIX)/share/icons/hicolor/scalable/apps/homeros.svg
	for n in 16 24 32 48; do install -Dm644 assets/hicolor/$${n}x$$n/apps/homeros.png \
	  $(DESTDIR)$(PREFIX)/share/icons/hicolor/$${n}x$$n/apps/homeros.png; done

clean:
	rm -rf build homeros

.PHONY: san-objs fuzz-objs tsan-objs dupes unused stack cost mcdc trace index compilers test flows build/san/homeros build/san/conform_drv tsan debug-dirs fuzz conform commands org-conform undo-diff specs follow lean proofs contracts frama win wincc check planted install clean
