import HomerosProof.SaveH

/-! # `file_save`: its start, and the whole -/

namespace Homeros.Reader.Sv

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

variable {xi : ExternalCalls} {ge : genv} {Q : Post} {e : env} {le : temp_env} {m m' m₀ m₁ : mem}

abbrev J5 : statement := (.Ssequence (skip1 (.Scall (some (idOf 215)) (.Evar (idOf 164) (tfun [(tptr tschar), (tptr tschar)] tint)) [(tmp 134 (tptr tschar)), (.Evar (idOf 147) (.Tarray tschar (zOfInt 4096) at0))])) (.Sifthenelse (tmp 215 tint) (skip1 (.Sreturn (some (ci 3 tint)))) .Sskip))
abbrev J6 : statement := (.Ssequence (skip1 (.Scall (some (idOf 217)) (.Evar (idOf 114) (tfun [(tptr tschar), (tptr tSt)] tint)) [(.Evar (idOf 147) (.Tarray tschar (zOfInt 4096) at0)), (.Eaddrof (.Evar (idOf 131) tSt) (tptr tSt))])) (.Sifthenelse (.Eunop .Onotbool (tmp 217 tint) tint) (skip1 (.Scall none (.Evar (idOf 133) (tfun [(tptr tSt), (tptr tFid)] .Tvoid)) [(.Eaddrof (.Evar (idOf 131) tSt) (tptr tSt)), (.Eaddrof (.Evar (idOf 166) tFid) (tptr tFid))])) (.Ssequence (skip1 (.Scall (some (idOf 216)) (.Evar (idOf 103) (tfun [] (tptr tint))) [])) (.Sifthenelse (.Ebinop .One (.Ederef (tmp 216 (tptr tint)) tint) (ci 2 tint) tint) (skip1 (.Sreturn (some (ci 3 tint)))) .Sskip))))
abbrev J7 : statement := (.Ssequence (.Ssequence (skip1 (.Sifthenelse (.Eunop .Onotbool (tmp 148 tint) tint) (skip1 (.Sset (idOf 218) (.Ecast (.Efield (.Evar (idOf 166) tFid) (idOf 2) tint) tbool))) (.Sset (idOf 218) (ci 0 tint)))) (.Sifthenelse (tmp 218 tint) (.Ssequence (skip1 (.Scall (some (idOf 220)) (.Evar (idOf 75) (tfun [(tptr tFid), (tptr tFid)] tint)) [(tmp 132 (tptr tFid)), (.Eaddrof (.Evar (idOf 166) tFid) (tptr tFid))])) (.Sset (idOf 219) (.Ecast (.Eunop .Onotbool (tmp 220 tint) tint) tbool))) (.Sset (idOf 219) (ci 0 tint)))) (.Sifthenelse (tmp 219 tint) (skip1 (.Sreturn (some (ci 1 tint)))) .Sskip))
abbrev J8 : statement := (.Ssequence (skip1 (.Sifthenelse (.Efield (.Evar (idOf 166) tFid) (idOf 2) tint) (skip1 (.Sset (idOf 222) (.Ecast (.Ebinop .Ogt (.Efield (.Evar (idOf 131) tSt) (idOf 13) tulong) (ci 1 tint) tint) tbool))) (.Sset (idOf 222) (ci 0 tint)))) (.Sifthenelse (tmp 222 tint) (.Ssequence (skip1 (.Scall (some (idOf 221)) (.Evar (idOf 159) (tfun [(tptr tschar), (tptr tTx), tulong, tint, (tptr tFid), tint, (tptr tschar), tulong] tint)) [(.Evar (idOf 147) (.Tarray tschar (zOfInt 4096) at0)), (tmp 92 (tptr tTx)), (tmp 85 tulong), (tmp 94 tint), (tmp 132 (tptr tFid)), (tmp 148 tint), (tmp 149 (tptr tschar)), (tmp 150 tulong)])) (.Sreturn (some (tmp 221 tint)))) .Sskip))
abbrev J9 : statement := (.Ssequence (skip1 (.Scall (some (idOf 223)) (.Evar (idOf 81) (tfun [(tptr tschar), (tptr tschar), tulong] tint)) [(.Evar (idOf 147) (.Tarray tschar (zOfInt 4096) at0)), (.Evar (idOf 165) (.Tarray tschar (zOfInt 4128) at0)), (.Esizeof (.Tarray tschar (zOfInt 4128) at0) tulong)])) (.Sset (idOf 136) (tmp 223 tint)))
abbrev J10 : statement := (skip1 (.Sifthenelse (.Ebinop .Olt (tmp 136 tint) (ci 0 tint) tint) (.Ssequence (.Ssequence (.Ssequence (skip1 (.Sifthenelse (.Efield (.Evar (idOf 166) tFid) (idOf 2) tint) (.Ssequence (skip1 (.Scall (some (idOf 226)) (.Evar (idOf 103) (tfun [] (tptr tint))) [])) (.Sifthenelse (.Ebinop .Oeq (.Ederef (tmp 226 (tptr tint)) tint) (ci 13 tint) tint) (skip1 (.Sset (idOf 225) (.Ecast (ci 1 tint) tbool))) (.Ssequence (.Ssequence (skip1 (.Scall (some (idOf 227)) (.Evar (idOf 103) (tfun [] (tptr tint))) [])) (.Sset (idOf 225) (.Ecast (.Ebinop .Oeq (.Ederef (tmp 227 (tptr tint)) tint) (ci 1 tint) tint) tbool))) (.Sset (idOf 225) (.Ecast (tmp 225 tint) tbool))))) (.Sset (idOf 225) (ci 0 tint)))) (.Sifthenelse (tmp 225 tint) (.Ssequence (skip1 (.Scall (some (idOf 229)) (.Evar (idOf 119) (tfun [(tptr tschar), tint] tint)) [(.Evar (idOf 147) (.Tarray tschar (zOfInt 4096) at0)), (ci 2 tint)])) (.Sset (idOf 228) (.Ecast (.Eunop .Onotbool (tmp 229 tint) tint) tbool))) (.Sset (idOf 228) (ci 0 tint)))) (.Sifthenelse (tmp 228 tint) (.Ssequence (skip1 (.Scall (some (idOf 224)) (.Evar (idOf 159) (tfun [(tptr tschar), (tptr tTx), tulong, tint, (tptr tFid), tint, (tptr tschar), tulong] tint)) [(.Evar (idOf 147) (.Tarray tschar (zOfInt 4096) at0)), (tmp 92 (tptr tTx)), (tmp 85 tulong), (tmp 94 tint), (tmp 132 (tptr tFid)), (tmp 148 tint), (tmp 149 (tptr tschar)), (tmp 150 tulong)])) (.Sreturn (some (tmp 224 tint)))) .Sskip)) (skip1 (.Sreturn (some (ci 3 tint))))) .Sskip))

abbrev tempS : statement := .Ssequence J9 (.Ssequence J10 (.Ssequence J11 writeS))
/-- The body: `now` starts empty, then nine steps and what follows them. -/
abbrev saveS : statement := zeroS 166 (.Ssequence J5 (.Ssequence J6 (.Ssequence J7 (.Ssequence J8 tempS))))
kernel_rfl save_body : fl.body.file_save = saveS

theorem eval_enoIs {k : Nat} {b : block} {z : Lib.Integers.int} (c : Int) (h : PTree.get (idOf k) le = some (.Vptr b (ofs 0))) (hz : ErrAt b m z) : Exec.evalExpr ge e le m (.Ebinop .Oeq (enoE k) (ci c tint) tint) = some (Val.of_bool (Lib.Integers.Int.eq z (ir c))) :=
  eval_bin (eval_enoE h hz) (w := .Vint (ir c)) (by simp only [Exec.evalExpr]) rfl

section
variable {O : Fs xi ge} {T : FText xi ge} {a : Arg} {V : ident → block} {rl : FPath} {now : Option Fid} (C : Cs O T a e m₀ m₁ V)
include C

/-- Nothing was made; the answer is 3, or 1. -/
theorem wp_no {n : Int} {r : Disk.Res} (h : As O a m₀ m₁ V rl now le m) (hr : (r = .changed ∧ n = 1) ∨ (r = .err ∧ n = 3)) : Wp xi ge fl.fn.file_save (retI n) { normal := fun _ _ _ _ => False, ret := ResS O a m₀ rl (.stop r) } e le m := by
  refine wp_retI rfl (C.fin h.I (p := .stop r) (v := .Vint (ir n)) fun m' k1 _ => .inr ⟨k1 _ _ h.seen C.vid, ?_⟩)
  rcases hr with ⟨rfl, rfl⟩ | ⟨rfl, rfl⟩
  · exact .inl ⟨rfl, rfl⟩
  · exact .inr ⟨rfl, rfl⟩

/-- From the making of the new file on. -/
theorem wp_temp (h : As O a m₀ m₁ V rl now le m) (hst : now.isSome → StAt2 m (V (idOf 131))) : Wp xi ge fl.fn.file_save tempS { normal := fun _ _ _ _ => False, ret := ResS O a m₀ rl (.temp now) } e le m := by
  apply wp_seq; apply wp_seq
  refine wp_calls (C.S.temp _ (V (idOf 165)) rl) (C.no (by decide)) (argsC (eval_array (C.F.lcl.get _ v137)) rfl (argsC (eval_array (C.F.lcl.get _ v155)) rfl (args1 (v := .Vlong (lr (4128 : Nat))) (by simp only [Exec.evalExpr]; rfl) rfl)))
    ⟨rfl, h.real, h.I.room C.F v155 rfl, C.ne v155 v137 (by decide), (C.F.var v155).1, (C.F.var v155).2⟩ ?_
  rintro t1 v m1 ⟨s1, hv⟩
  refine wp_set (v := v) (eval_tmp (temps_gss _ _ _)) ?_
  apply wp_seq; apply wp_seq; apply wp_skip
  rcases hv with ⟨rfl, ⟨b, a1⟩, o1⟩ | ⟨fd, i, t, rfl, n, a1, hne, hs⟩
  · have h1 := ((h.keep C (s1.qs (.inr (.inr (.inl rfl)))) s1.er fun g _ => by rw [o1]).set (idOf 223) (.Vint (ir (-1))) (by simp [baseS]; decide)).set (idOf 136) (.Vint (ir (-1))) (by simp [baseS]; decide)
    refine wp_if (b := true) (eval_bin (eval_tmp (temps_gss _ _ _)) (w := .Vint (ir 0)) (by simp only [Exec.evalExpr]) (ltz (z := -1) (by decide) (by decide))) (Exec.bool_of_bool _ _ _) ?_
    apply wp_seq; apply wp_seq
    -- may the file itself be written, where the directory may not?
    refine wp_run (P := fun t' le m => ∃ g, PTree.get (idOf 228) le = some (Val.of_bool g) ∧ As O a m₀ m₁ V rl now le m ∧ (g = true → now.isSome) ∧ (O.acts t' = [] ∨ O.acts t' = [.fail])) ?_ ?_
    · apply wp_seq
      refine wp_run (P := fun t' le' m' => ∃ g, PTree.get (idOf 225) le' = some (Val.of_bool g) ∧ As O a m₀ m₁ V rl now le' m' ∧ (g = true → now.isSome) ∧ O.acts t' = []) ?_ ?_
      · apply wp_seq; apply wp_skip
        refine wp_if (eval_exNow C.L (C.F.lcl.get _ v156) h1.now_) (Exec.bool_of_bool _ _ _) ?_
        cases now with
        | none => exact wp_set (v := .Vint (ir 0)) (by simp only [Exec.evalExpr]) ⟨rfl, false, temps_gss _ _ _, h1.set _ _ (by simp [baseS]; decide), by simp, O.nil⟩
        | some x =>
          obtain ⟨z, hz⟩ := h1.I.er
          apply wp_seq
          refine wp_calls O.errno (C.no (by decide)) (vargs := []) rfl rfl ?_
          rintro t0 v0 m0 ⟨rfl, rfl, rfl⟩
          have h2 := h1.set (idOf 226) (.Vptr O.err (ofs 0)) (by simp [baseS]; decide)
          refine wp_if (eval_enoIs 13 (temps_gss _ _ _) hz) (Exec.bool_of_bool _ _ _) ?_
          cases Lib.Integers.Int.eq z (ir 13) with
          | true =>
            apply wp_seq; apply wp_skip
            exact wp_set (v := Val.of_bool true) (by simp only [Exec.evalExpr]; rfl) ⟨rfl, true, temps_gss _ _ _, h2.set _ _ (by simp [baseS]; decide), fun _ => rfl, O.nil⟩
          | false =>
            apply wp_seq; apply wp_seq
            refine wp_calls O.errno (C.no (by decide)) (vargs := []) rfl rfl ?_
            rintro t0 v0 m0 ⟨rfl, rfl, rfl⟩
            refine wp_set (eval_cast (eval_enoIs 1 (temps_gss _ _ _) hz) (cast_b _)) ?_
            refine wp_set (eval_cast (eval_tmp (temps_gss _ _ _)) (cast_b _)) ?_
            exact ⟨rfl, _, temps_gss _ _ _, ((h2.set _ _ (by simp [baseS]; decide)).set _ _ (by simp [baseS]; decide)).set _ _ (by simp [baseS]; decide), fun _ => rfl, O.nil⟩
      rintro t2 le m ⟨g, hg, h, hn, a2⟩
      refine wp_if (eval_tmp hg) (Exec.bool_of_bool _ _ _) ?_
      cases g with
      | false => exact wp_set (v := .Vint (ir 0)) (by simp only [Exec.evalExpr]) ⟨rfl, false, temps_gss _ _ _, h.set _ _ (by simp [baseS]; decide), (by rintro ⟨⟩), .inl (by simp only [O.app, O.nil, List.append_nil, a2])⟩
      | true =>
        apply wp_seq
        refine wp_calls (C.S.access _ rl) (C.no (by decide)) (argsC (eval_array (C.F.lcl.get _ v137)) rfl (args1 (v := .Vint (ir 2)) (by simp only [Exec.evalExpr]) rfl)) ⟨rfl, h.real⟩ ?_
        rintro t3 v m3 ⟨s3, o3, hv⟩
        have h3 := (h.keep C s3.qs s3.er fun g _ => by rw [o3]).set (idOf 229) v (by simp [baseS]; decide)
        rcases hv with ⟨rfl, a3⟩ | ⟨rfl, a3⟩
        · exact wp_set (eval_notC (b := false) (temps_gss _ _ _)) ⟨rfl, true, temps_gss _ _ _, h3.set _ _ (by simp [baseS]; decide), hn, .inl (by simp only [O.app, O.nil, List.append_nil, a2, a3])⟩
        · exact wp_set (v := Val.of_bool false) (eval_cast (by simp only [Exec.evalExpr, opt_gss']; rfl) (cast_b false)) ⟨rfl, false, temps_gss _ _ _, h3.set _ _ (by simp [baseS]; decide), (by rintro ⟨⟩), .inr (by simp only [O.app, O.nil, List.append_nil, List.nil_append, a2, a3])⟩
    rintro t2 le m ⟨g, hg, h, hn, a2⟩
    have sk : ∀ q, Path (a.GoS rl) q (O.acts t2) q := fun q => by
      rcases a2 with a2 | a2 <;> rw [a2]
      · exact .nil
      · exact .skip .nil
    refine wp_if (eval_tmp hg) (Exec.bool_of_bool _ _ _) ?_
    cases g with
    | true =>
      obtain ⟨x, rfl⟩ := Option.isSome_iff_exists.1 (hn rfl)
      exact wp_after (wp_place C (r := 224) h) fun t' v m' r => r.at (t1 ++ t2) (by flat) (.and (q := .place) (by rw [a1]; exact .one .nodir) (sk _))
    | false => exact wp_skip (wp_after (wp_no C h (r := .err) (.inr ⟨rfl, rfl⟩)) fun t' v m' r => r.at (t1 ++ t2) (by flat) (.and (q := .stop .err) (by rw [a1]; exact .one .notemp) (sk _)))
  · have hfr : O.open_ m₀ fd = none := by
      cases q : O.open_ m₀ fd with
      | none => rfl
      | some x => exact absurd ((h.I.fds fd (by rw [q]; simp)).symm.trans n.free) (by rw [q]; simp)
    refine wp_if (b := false) (eval_bin (eval_tmp (temps_gss _ _ _)) (w := .Vint (ir 0)) (by simp only [Exec.evalExpr]) ((ltz (z := fd) (by omega) (by have := n.lt; omega)).trans (by rw [decide_eq_false (by omega)]))) (Exec.bool_of_bool _ _ _) (wp_skip ?_)
    have h1 := ((h.keep C (s1.qs (.inr (.inr (.inl rfl)))) s1.er fun g hg => n.rest g (by rintro rfl; exact hg hfr)).set (idOf 223) (.Vint (ir fd)) (by simp [baseS]; decide)).set (idOf 136) (.Vint (ir fd)) (by simp [baseS]; decide)
    refine wp_after (wp_own C ⟨h1, temps_gss _ _ _, ⟨_, n.is_⟩, hs, hfr⟩ n.is_ fun q => (hst q).keep s1.only fun _ _ q => ?_) fun t' v m' r => r.at t1 (by flat) (by rw [a1]; exact .one (.temp hne))
    rcases q with (q | q) | q
    · exact (C.F.var v121).1 q
    · exact (C.F.var v121).2 q
    · exact C.ne v121 v155 (by decide) q.1

/-- `st_nlink > 1` -/
theorem eval_link {v : Lib.Integers.Int64.int} (h : Mem.load .Mint64 m (V (idOf 131)) (zOfInt (16 : Nat)) = some (.Vlong v)) :
    ∃ b, Exec.evalExpr ge e le m (.Ecast (.Ebinop .Ogt (.Efield (.Evar (idOf 131) tSt) (idOf 13) tulong) (ci 1 tint) tint) tbool) = some (Val.of_bool b) :=
  ⟨_, eval_cast (eval_bin ((eval_fld (o := 0) (c := .Mint64) C.L.slink rfl (eval_struct (C.F.lcl.get _ v121)) rfl (by omega)).trans (by rw [Nat.zero_add]; exact h)) (w := .Vint (ir 1)) (by simp only [Exec.evalExpr]) rfl) (cast_b _)⟩

/-- Once the name has been looked at. -/
theorem wp_seen (h : As O a m₀ m₁ V rl now le m) (hst : now.isSome → StAt2 m (V (idOf 131))) : Wp xi ge fl.fn.file_save (.Ssequence J7 (.Ssequence J8 tempS))
    { normal := fun _ _ _ _ => False, ret := fun t v m' => ∀ t0, O.acts t0 = [.look rl (some now)] → ResS O a m₀ rl .start (t0 ++ t) v m' } e le m := by
  apply wp_seq; apply wp_seq
  refine wp_run (P := fun t' le' m' => PTree.get (idOf 219) le' = some (Val.of_bool (!a.force && now.isSome && !decide (a.seen = now))) ∧ As O a m₀ m₁ V rl now le' m' ∧ (now.isSome → StAt2 m' (V (idOf 131))) ∧ t' = E0) ?_ ?_
  · apply wp_seq
    refine wp_run (P := fun t' le' m' => PTree.get (idOf 218) le' = some (Val.of_bool (!a.force && now.isSome)) ∧ As O a m₀ m₁ V rl now le' m' ∧ m' = m ∧ t' = E0) ?_ ?_
    · apply wp_seq; apply wp_skip
      refine wp_if (b := !a.force) (eval_not (h.tmp (idOf 148, Val.of_bool a.force) (by simp [baseS]))) (Exec.bool_of_bool _ _ _) ?_
      cases hf : a.force with
      | true => exact wp_set (v := .Vint (ir 0)) (by simp only [Exec.evalExpr]) ⟨rfl, temps_gss _ _ _, h.set _ _ (by simp [baseS]; decide), rfl, rfl⟩
      | false =>
        apply wp_seq; apply wp_skip
        exact wp_set (eval_cast (eval_exNow C.L (C.F.lcl.get _ v156) h.now_) (cast_b _)) ⟨rfl, temps_gss _ _ _, h.set _ _ (by simp [baseS]; decide), rfl, rfl⟩
    rintro t1 le1 m1 ⟨hg, h1, rfl, rfl⟩
    refine wp_if (eval_tmp hg) (Exec.bool_of_bool _ _ _) ?_
    cases hb : (!a.force && now.isSome) with
    | false => exact wp_set (v := .Vint (ir 0)) (by simp only [Exec.evalExpr]) ⟨rfl, temps_gss _ _ _, h1.set _ _ (by simp [baseS]; decide), hst, rfl⟩
    | true =>
      apply wp_seq
      refine wp_calls (C.A.same _ _ a.seen now) (C.no (by decide)) (argsC (eval_tmp (h1.tmp (idOf 132, .Vptr a.ib (ofs 0)) (by simp [baseS]))) rfl (args1 (eval_addr' (C.F.lcl.get _ v156)) rfl)) ⟨rfl, h1.seen, h1.now_, C.P.ok, h1.ok⟩ ?_
      rintro t2 v m2 ⟨rfl, rfl, rfl⟩
      exact wp_set (eval_notC (temps_gss _ _ _)) ⟨rfl, temps_gss _ _ _, (h1.set _ _ (by simp [baseS]; decide)).set _ _ (by simp [baseS]; decide), hst, rfl⟩
  rintro t1 le1 m1 ⟨hg, h1, hst, rfl⟩
  refine wp_if (eval_tmp hg) (Exec.bool_of_bool _ _ _) ?_
  by_cases hF : Disk.Fine a.seen (a.force = true) now
  · have hb : (!a.force && now.isSome && !decide (a.seen = now)) = false := by
      rcases hF with q | q | q
      · rw [q]; simp
      · rw [q]; rfl
      · rw [decide_eq_true q.symm]; simp
    rw [hb]
    apply wp_skip
    apply wp_seq; apply wp_seq
    refine wp_run (P := fun t' le' m' => ∃ g, PTree.get (idOf 222) le' = some (Val.of_bool g) ∧ As O a m₀ m₁ V rl now le' m' ∧ (g = true → now.isSome) ∧ m' = m1 ∧ t' = E0) ?_ ?_
    · apply wp_seq; apply wp_skip
      refine wp_if (eval_exNow C.L (C.F.lcl.get _ v156) h1.now_) (Exec.bool_of_bool _ _ _) ?_
      cases now with
      | none => exact wp_set (v := .Vint (ir 0)) (by simp only [Exec.evalExpr]) ⟨rfl, false, temps_gss _ _ _, h1.set _ _ (by simp [baseS]; decide), (by rintro ⟨⟩), rfl, rfl⟩
      | some x =>
        obtain ⟨v, hv⟩ := (hst rfl).link
        obtain ⟨b, hb⟩ := eval_link C (le := le1) hv
        apply wp_seq; apply wp_skip
        exact wp_set hb ⟨rfl, b, temps_gss _ _ _, h1.set _ _ (by simp [baseS]; decide), fun _ => rfl, rfl, rfl⟩
    rintro t2 le2 m2 ⟨g, hg, h2, hn, rfl, rfl⟩
    refine wp_if (eval_tmp hg) (Exec.bool_of_bool _ _ _) ?_
    cases g with
    | true =>
      obtain ⟨x, rfl⟩ := Option.isSome_iff_exists.1 (hn rfl)
      exact wp_after (wp_place C (r := 221) h2) fun t' v m' r t0 a0 => r.at t0 (by flat) (by rw [a0]; exact .one (.links hF))
    | false => exact wp_skip (wp_after (wp_temp C h2 hst) fun t' v m' r t0 a0 => r.at t0 (by flat) (by rw [a0]; exact .one (.look hF)))
  · obtain ⟨x, rfl⟩ : ∃ x, now = some x := by
      cases now with
      | none => exact absurd (.inl rfl) hF
      | some x => exact ⟨x, rfl⟩
    have hb : (!a.force && (some x).isSome && !decide (a.seen = some x)) = true := by
      have q1 : a.force = false := by cases q : a.force with
        | false => rfl
        | true => exact absurd (.inr (.inl q)) hF
      rw [q1, decide_eq_false fun q => hF (.inr (.inr q.symm))]; rfl
    rw [hb]
    exact wp_after (wp_no C h1 (r := .changed) (.inl ⟨rfl, rfl⟩)) fun t' v m' r t0 a0 => r.at t0 (by flat) (by rw [a0]; exact .one (.other hF))

/-- From the look on. -/
theorem wp_look (h : As O a m₀ m₁ V rl none le m) : Wp xi ge fl.fn.file_save (.Ssequence J6 (.Ssequence J7 (.Ssequence J8 tempS))) { normal := fun _ _ _ _ => False, ret := ResS O a m₀ rl .start } e le m := by
  apply wp_seq; apply wp_seq
  refine wp_calls (C.S.stat _ rl _) (C.no (by decide)) (argsC (eval_array (C.F.lcl.get _ v137)) rfl (args1 (eval_addr' (C.F.lcl.get _ v121)) rfl)) ⟨rfl, h.real, h.I.room C.F v121 (congrArg intOfZ C.L.stsize), (C.F.var v121).1, (C.F.var v121).2, C.ne v121 v137 (by decide)⟩ ?_
  rintro t1 v m1 ⟨s1, o1, h1⟩
  have h2 := (h.keep C (s1.qs (.inl rfl)) s1.er fun g _ => by rw [o1]).set (idOf 217) v (by simp [baseS]; decide)
  rcases h1 with ⟨rfl, z, hz, h1⟩ | ⟨x, rfl, a1, hS, hS2⟩
  · refine wp_if (v := .Vint (ir 0)) (b := false) (by simp only [Exec.evalExpr, opt_gss']; rfl) rfl ?_
    apply wp_seq
    refine wp_calls O.errno (C.no (by decide)) (vargs := []) rfl rfl ?_
    rintro t0 v0 m0 ⟨rfl, rfl, rfl⟩
    have h3 := h2.set (idOf 216) (.Vptr O.err (ofs 0)) (by simp [baseS]; decide)
    refine wp_if (v := Val.of_bool (!Lib.Integers.Int.eq z (ir 2))) (eval_bin (eval_enoE (temps_gss _ _ _) hz) (w := .Vint (ir 2)) (by simp only [Exec.evalExpr]) rfl) (Exec.bool_of_bool _ _ _) ?_
    rcases h1 with ⟨rfl, a1⟩ | ⟨hz2, a1⟩
    · exact wp_skip (wp_after (wp_seen C h3 (by rintro ⟨⟩)) fun t' v m' r => by
        have := r t1 a1
        exact this.at E0 (by flat) (by rw [O.nil]; exact .nil))
    · rw [hz2]
      exact wp_after (wp_no C h3 (r := .err) (.inr ⟨rfl, rfl⟩)) fun t' v m' r => r.at t1 (by flat) (by rw [a1]; exact .one .look0)
  · refine wp_if (v := .Vint (ir 1)) (b := true) (by simp only [Exec.evalExpr, opt_gss']; rfl) rfl ?_
    refine wp_calls (C.N.ident _ _ x) (C.no (by decide)) (argsC (eval_addr' (C.F.lcl.get _ v121)) rfl (args1 (eval_addr' (C.F.lcl.get _ v156)) rfl))
      ⟨rfl, hS, h2.I.room C.F v156 (congrArg intOfZ C.L.fsize), C.ne v121 v156 (by decide)⟩ ?_
    rintro t5 v m5 ⟨rfl, w5, hI5⟩
    have hf5 : O.open_ m5 = O.open_ m1 := O.keep' w5 fun _ q => (C.F.var v156).1 q.1.symm
    have h5 : As O a m₀ m₁ V rl (some x) (PTree.set (idOf 217) (.Vint (ir 0)) le) m5 := ⟨h2.I.wr C.F w5 (.inl ⟨_, v156, rfl⟩) (C.F.var v156).1 (C.F.var v156).2, h2.tmp, h2.seen.keep w5 fun _ _ q => C.F.lcl.old C.vid v156 q.1.symm,
      h2.real.keep w5 fun _ q => C.ne v137 v156 (by decide) q.1, hI5, fun z q => id_lit q ▸ hS.ok⟩
    exact wp_after (wp_seen C h5 fun _ => hS2.keep w5 fun _ _ q => C.ne v121 v156 (by decide) q.1) fun t' v m' r => by
        have := r t1 a1
        exact this.at E0 (by flat) (by rw [O.nil]; exact .nil)
end

/-- What `file_save` does: a run of the model of Swap.lean on the file `rl` that the name stands for, going on in Place.lean where that one says so, and an answer that fits where it stopped.
Or the name stands for no file, and nothing was done. -/
def saveSpec (O : Fs xi ge) (T : FText xi ge) (a : Arg) : FunSpec where
  pre args m := args = a.vals a.pb ∧ Pre O T a m
  post _ m t v m' := (∃ rl, ResS O a m rl .start t v m') ∨
    (Thru (fun _ => False) (a.W O) m m' ∧ Er O.err m' ∧ (∀ g, O.open_ m g ≠ none → O.open_ m' g = O.open_ m g) ∧ O.acts t = [] ∧ v = .Vint (ir 3) ∧ IdAt m' a.ib a.seen)

theorem save_ok (O : Fs xi ge) (T : FText xi ge) (A : Ask O) (S : AskS O) (L : SLayout ge) (L2 : SLayout2 ge) (N : Fns O T)
    (move : ∀ tb pb t p, Calls xi ge (idOf 140) [tptr tschar, tptr tschar] tint (moveSpec O tb pb t p)) (place : ∀ a', Calls xi ge (idOf 159) inplaceTy tint (placeSpec O T a'))
    (target : ∀ pb rb p, Calls xi ge (idOf 164) [tptr tschar, tptr tschar] tint (targetSpec O pb rb p)) (a : Arg) : Satisfies xi ge (.Internal fl.fn.file_save) (saveSpec O T a) := by
  let le0 := PTree.set (idOf 150) (.Vlong (lr a.ksz)) (PTree.set (idOf 149) (.Vptr a.kb (ofs 0)) (PTree.set (idOf 148) (Val.of_bool a.force) (PTree.set (idOf 132) (.Vptr a.ib (ofs 0)) (PTree.set (idOf 94) (Val.of_bool a.dos)
    (PTree.set (idOf 85) (.Vlong (lr a.n)) (PTree.set (idOf 92) (.Vptr a.xb (ofs 0)) (PTree.set (idOf 134) (.Vptr a.pb (ofs 0)) (create_undef_temps fl.fn.file_save.fn_temps))))))))
  have hnd : (varsS.map Prod.fst).Nodup := by decide
  refine satisfies_internal (Entry := fun _ m₀ e le m => Entered ge m₀ varsS empty_env e m ∧ le = le0) ?_ ?_
  · rintro args m ⟨rfl, -⟩
    obtain ⟨e, m1, ha, h⟩ := enter ge varsS m empty_env hnd
    exact ⟨e, le0, m1, ⟨norepet_of_nodup hnd, norepet_of_nodup (by decide), fun x y hx hy => (by decide : ∀ x ∈ _, ∀ y ∈ _, x ≠ y) x hx y hy, ha, rfl⟩, h, rfl⟩
  rintro args m₀ ⟨rfl, P⟩
  rw [triple_iff_wp]
  rintro e le m₁ ⟨hE, rfl⟩
  obtain ⟨V, L0⟩ := lcl hE hnd
  have F : Fr O varsS e m₀ m₁ V (a.W O) := ⟨L0, P.sig, P.err, P.ne, fun _ _ h => .inl h⟩
  have C : Cs O T a e m₀ m₁ V := ⟨F, P, A, S, L, L2, N, move, place⟩
  have I0 : In O varsS m₀ m₁ V (a.W O) m₁ := In.first F P.er
  have hpv : Mem.valid_block m₀ a.pb := P.path.1.valid (by simp)
  have S0 : IdAt m₁ a.ib a.seen := P.seen.keep L0.ent.only fun _ _ h => h
  have B0 : Tmp le0 (baseS a) := fun x hx => by
    simp only [baseS, List.mem_cons, List.not_mem_nil, or_false] at hx
    rcases hx with rfl | rfl | rfl | rfl | rfl | rfl | rfl <;> simp (config := {decide := true}) only [le0, temps_gso, temps_gss]
  have g124 : PTree.get (idOf 134) le0 = some (.Vptr a.pb (ofs 0)) := by simp (config := {decide := true}) only [le0, temps_gso, temps_gss]
  have hstr : Str m₁ a.pb a.path := ⟨P.path.1.only L0.ent.only fun _ _ h => h, P.path.2⟩
  rw [fl.fn.file_save.fn_body_eq, save_body]
  refine wp_zero L (L0.get _ v156) (I0.room F v156 (congrArg intOfZ L.fsize)) fun m w hz => ?_
  have hf : O.open_ m = O.open_ m₁ := O.keep' w fun _ q => (F.var v156).1 q.1.symm
  have I1 := I0.wr F w (.inl ⟨_, v156, rfl⟩) (F.var v156).1 (F.var v156).2
  apply wp_seq; apply wp_seq
  refine wp_calls (target a.pb (V (idOf 147)) a.path) (L0.none _ (by decide)) (argsC (eval_tmp g124) rfl (args1 (eval_array (L0.get _ v137)) rfl))
    ⟨rfl, hstr.keep w fun _ q => L0.old hpv v156 q.1.symm, I1.room F v137 rfl, L0.old hpv v137, F.var v137, ⟨P.ps.1, P.ps.2.1⟩, I1.valid F P.sig, I1.rerr F, I1.er, P.ne⟩ ?_
  rintro t v m1 ⟨s, er1, o, a1, hv⟩
  have s := Thru.only' s
  have I2 : In O varsS m₀ m₁ V (a.W O) m1 :=
    ⟨I1.only.trans (s.mono fun _ _ q => q.elim (fun q => .inr (F.sys _ _ q)) fun q => .inl ⟨_, v137, q.1⟩), er1, fun g hg => (o g (by rw [I1.fds g hg]; exact hg)).trans (I1.fds g hg)⟩
  have S1 : IdAt m1 a.ib a.seen := (S0.keep w fun _ _ q => L0.old C.vid v156 q.1.symm).keep s fun _ _ q => by
    rcases q with (q | q) | q
    · exact P.is_.1 q
    · exact P.is_.2 q
    · exact L0.old C.vid v137 q.1.symm
  rcases hv with ⟨rfl, r, hr⟩ | rfl
  · refine wp_if (b := false) (eval_tmp (opt_gss' _ _ _)) rfl (wp_skip ?_)
    have h : As O a m₀ m₁ V r none (PTree.set (idOf 215) (.Vint (ir 0)) le0) m1 := ⟨I2, B0.set _ _ (by simp [baseS]; decide), S1, hr, hz.keep s fun _ _ q => by
      rcases q with (q | q) | q
      · exact (F.var v156).1 q
      · exact (F.var v156).2 q
      · exact C.ne v156 v137 (by decide) q.1, by rintro _ ⟨⟩⟩
    exact wp_after (wp_look C h) fun t' v m' q => .inl ⟨r, q.at t (by flat) (by rw [a1]; exact .nil)⟩
  · refine wp_if (b := true) (eval_tmp (opt_gss' _ _ _)) rfl ?_
    refine wp_retI rfl ?_
    obtain ⟨m', f, th, er, op, u⟩ := I2.leave F
    refine ⟨m', f, .inr ⟨th, er, op, by simp only [O.app, O.nil, a1, List.append_nil, List.nil_append], rfl, ?_⟩⟩
    have k : ∀ {c d v}, Mem.load c m1 a.ib d = some v → Mem.load c m' a.ib d = some v := fun h => Mem.load_unchanged_on _ _ _ _ _ _ _ u (fun _ _ => C.vid) h
    cases ho : a.seen with
    | none => rw [ho] at S1; exact k S1
    | some x => rw [ho] at S1; exact ⟨k S1.1, k S1.2.1, k S1.2.2.1, k S1.2.2.2.1, k S1.2.2.2.2⟩

#print axioms save_ok

end Homeros.Reader.Sv
