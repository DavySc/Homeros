#!/bin/bash
cd /home/claude/Homeros
export PATH=/usr/bin:/bin:$PWD/tools-env/bin:$PATH
T1="core_conceal core_contract core_diag core_fold core_markdown core_memo core_nomem core_rename core_screens core_search core_signs core_status core_undo core_visual date debug_conv debug_dwarf debug_engine debug_eval debug_front debug_pdb debug_queue debug_rdi debug_session debug_target debug_unwind debug_unwind_linux debug_x64 exit_main file file_core file_eol file_journal file_save file_win fold font frames_main git git_signs git_win grid grid_diff image infoview infoview_win json keys_clip keys_ex keys_flash keys_gq keys_long keys_map keys_regex kitten kitten_win loop loop_win lsp lsp_locs lsp_park org racket shada shada_win snip snip_abbrev sqlfmt sqlfmt_dialect sqlfmt_lsp str syntax syntax_lean syntax_md syntax_org syntax_zig text text_rope tools_cmake tools_dash tools_make tools_match tools_oil tools_oilbuf tools_pick tools_term tools_win tsql tty_input tty_render tty_win undo undo_file undo_span undo_win uni uni_nvim win win_font win_remote wl"
for t in compilers dupes unused trace stack cost "test TESTS='$T1'" "flows FLOWS='tests/flow_edit.txt tests/flow_git.txt tests/flow_zig.txt tests/flow_complete.txt tests/flow_project.txt tests/flow_odin.txt tests/flow_org.txt tests/flow_lean.txt tests/flow_lean_restart.txt'" mcdc undo-diff commands conform org-conform lean frama specs tsan debug-dirs "fuzz FUZZ_SECONDS=60"; do
  n=$(echo $t | cut -d' ' -f1)
  grep -q "^ok $n$" /tmp/rv/chain2.res 2>/dev/null && continue
  if eval make -s $t >/tmp/rv/chain2-$n.log 2>&1; then echo "ok $n" >>/tmp/rv/chain2.res; else echo "FAIL $n" >>/tmp/rv/chain2.res; fi
done
echo END >>/tmp/rv/chain2.res
