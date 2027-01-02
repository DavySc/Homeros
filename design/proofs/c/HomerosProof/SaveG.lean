import HomerosProof.SaveF

/-! # `file_save`: the new file takes the name -/

namespace Homeros.Reader.Sv

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

variable {xi : ExternalCalls} {ge : genv} {Q : Post} {e : env} {le : temp_env} {m m' m₀ m₁ : mem}

theorem cast_fid (b : block) (o : ptrofs) : sem_cast (.Vptr b o) tFid tFid m = some (.Vptr b o) := rfl

theorem mint8 {d : Nat} (h : d % 8 = 0) (h2 : d + 8 ≤ 40) : d % 8 = 0 ∧ d + (intOfZ (size_chunk .Mint64)).toNat ≤ 40 ∧ 0 ≤ intOfZ (size_chunk .Mint64) ∧ (align_chunk .Mint64 = zOfInt 8 ∨ align_chunk .Mint64 = zOfInt 4) :=
  ⟨h, h2, by decide, by decide⟩

/-- A `FileId` is copied. -/
theorem assign_fid (L : SLayout ge) (L2 : SLayout2 ge) {b b' : block} {x : Fid} (hb : b' ≠ b) (hI : IdAt m b' (some x)) (h' : Room m b' 0 40) (h : Room m b 0 40) :
    ∃ m', Exec.assignLoc ge.genv_cenv tFid m b (ofs 0) (.Vptr b' (ofs 0)) .Full = some m' ∧ Wrote b 0 40 m m' ∧ IdAt m' b (some x) := by
  obtain ⟨bs, m', h1, h2, h3, h4⟩ := copy_ok h' h
  refine ⟨m', ?_, h4, ?_⟩
  · have h0 : Ptrofs.unsigned (ofs 0) = zOfInt (0 : Nat) := unsigned_ofs (by omega)
    have hok : Exec.copyOk ge.genv_cenv tFid b (ofs 0) b' (ofs 0) := by
      refine ⟨by rw [L2.align, h0]; decide, by rw [L2.align, h0]; decide, .inl hb⟩
    show (if _ then (match Mem.loadbytes _ _ _ _ with | some bytes => _ | none => none) else none) = _
    rw [ite_eq_left hok, h0, L.fsize, show zOfInt 40 = zOfInt (40 : Nat) from rfl, h1]
    exact h2
  · have hF : Flds m b' 0 [(.Mint32, 0, .Vint (ir 1)), (.Mint64, 8, .Vlong (lr x.dev)), (.Mint64, 16, .Vlong (lr x.ino)), (.Mint64, 24, .Vlong (lr x.size)), (.Mint64, 32, .Vlong (lr x.time))] := by
      intro f hf
      simp only [List.mem_cons, List.not_mem_nil, or_false] at hf
      rcases hf with rfl | rfl | rfl | rfl | rfl
      · exact hI.1
      · exact hI.2.1
      · exact hI.2.2.1
      · exact hI.2.2.2.1
      · exact hI.2.2.2.2
    have := copied hF h1 h3 (fun f hf => by
      simp only [List.mem_cons, List.not_mem_nil, or_false] at hf
      rcases hf with rfl | rfl | rfl | rfl | rfl
      · exact ⟨rfl, by decide, by decide, by decide⟩
      · exact mint8 (d := 8) (by decide) (by decide)
      · exact mint8 (d := 16) (by decide) (by decide)
      · exact mint8 (d := 24) (by decide) (by decide)
      · exact mint8 (d := 32) (by decide) (by decide)) rfl
    exact ⟨this (.Mint32, 0, .Vint (ir 1)) (by simp), this (.Mint64, 8, .Vlong (lr x.dev)) (by simp), this (.Mint64, 16, .Vlong (lr x.ino)) (by simp), this (.Mint64, 24, .Vlong (lr x.size)) (by simp), this (.Mint64, 32, .Vlong (lr x.time)) (by simp)⟩

abbrev z1 (x k : Nat) (ty : type) : statement := skip1 (.Sassign (.Efield (.Evar (idOf x) tFid) (idOf k) ty) (ci 0 tint))
abbrev zeroS (x : Nat) (s : statement) : statement := .Ssequence (z1 x 2 tint) (.Ssequence (z1 x 3 tulong) (.Ssequence (z1 x 4 tulong) (.Ssequence (z1 x 5 tulong) (.Ssequence (z1 x 6 tlong) s))))

/-- `FileId x = { 0 };` -/
theorem wp_zero {f : function} (L : SLayout ge) {x : Nat} {b : block} {s : statement} (hg : PTree.get (idOf x) e = some (b, tFid)) (hr : Room m b 0 40) (hq : ∀ m', Wrote b 0 40 m m' → IdAt m' b none → Wp xi ge f s Q e le m') :
    Wp xi ge f (zeroS x s) Q e le m := by
  have ex : ∀ {m}, Exec.evalExpr ge e le m (.Evar (idOf x) tFid) = some (.Vptr b (ofs 0)) := eval_struct hg
  have sub : ∀ {m m' d n}, d + n ≤ 40 → Wrote b (0 + d) n m m' → Wrote b 0 40 m m' := fun h w => w.mono fun _ _ q => ⟨q.1, by have := q.2.1; omega, by have := q.2.2; omega⟩
  have rm : ∀ {m d n}, d + n ≤ 40 → Room m b 0 40 → Room m b (0 + d) n := fun h r i hi => r i ⟨by have := hi.1; omega, by have := hi.2; omega⟩
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_sfld (n := 4) L.ex rfl ex rfl rfl rfl (rm (by omega) hr) (by omega) (v := .Vint (ir 0)) (w := .Vint (ir 0)) (by simp only [Exec.evalExpr]) rfl rfl fun m1 w1 h1 => ?_
  have r1 := hr.keep w1
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_sfld (n := 8) L.dev rfl ex rfl rfl rfl (rm (by omega) r1) (by omega) (v := .Vlong (lr 0)) (w := .Vint (ir 0)) (by simp only [Exec.evalExpr]) rfl rfl fun m2 w2 _ => ?_
  have r2 := r1.keep w2
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_sfld (n := 8) L.ino rfl ex rfl rfl rfl (rm (by omega) r2) (by omega) (v := .Vlong (lr 0)) (w := .Vint (ir 0)) (by simp only [Exec.evalExpr]) rfl rfl fun m3 w3 _ => ?_
  have r3 := r2.keep w3
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_sfld (n := 8) L.size rfl ex rfl rfl rfl (rm (by omega) r3) (by omega) (v := .Vlong (lr 0)) (w := .Vint (ir 0)) (by simp only [Exec.evalExpr]) rfl rfl fun m4 w4 _ => ?_
  have r4 := r3.keep w4
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_sfld (n := 8) L.time rfl ex rfl rfl rfl (rm (by omega) r4) (by omega) (v := .Vlong (lr 0)) (w := .Vint (ir 0)) (by simp only [Exec.evalExpr]) rfl rfl fun m5 w5 _ => ?_
  have k : ∀ {m m' d} , 8 ≤ d → Wrote b (0 + d) 8 m m' → Mem.load .Mint32 m b (zOfInt (0 : Nat)) = some (.Vint (ir 0)) → Mem.load .Mint32 m' b (zOfInt (0 : Nat)) = some (.Vint (ir 0)) := fun hd w h =>
    w.load h (n := 4) rfl fun i hi q => by have := hi.2; have := q.2.1; omega
  exact hq m5 (((((sub (by omega) w1).trans (sub (by omega) w2)).trans (sub (by omega) w3)).trans (sub (by omega) w4)).trans (sub (by omega) w5)) (k (by omega) w5 (k (by omega) w4 (k (by omega) w3 (k (by omega) w2 h1))))

section
variable {O : Fs xi ge} {T : FText xi ge} {a : Arg} {V : ident → block} {rl : FPath} {now : Option Fid} (C : Cs O T a e m₀ m₁ V)
include C

/-- `*id` is told, the name synced, and the answer given: 4 if it would not sync. -/
theorem wp_end (h : As O a m₀ m₁ V rl now le m) {r : Disk.Res} {t : FPath} {i : Nat} {x : Fid} {c : Int} (hm : IdAt m (V (idOf 167)) (some x)) (hx : FidOk x) (hc : PTree.get (idOf 145) le = some (.Vint (ir c)))
    (hr : (r = .ok ∧ c = 0) ∨ (r = .kept ∧ c = 2 ∧ Str m a.kb (t.take (a.ksz - 1)))) : Wp xi ge fl.fn.file_save endS { normal := fun _ _ _ _ => False, ret := ResS O a m₀ rl (.names r t i x) } e le m := by
  obtain ⟨m2, ha, w2, hI⟩ := assign_fid C.L C.L2 (C.F.lcl.old C.vid v157) hm (h.I.room C.F v157 (congrArg intOfZ C.L.fsize)) ((C.P.rid.keep C.F.lcl.ent.only).keep h.I.only)
  have I2 := h.I.wr C.F w2 (.inr fun i hi => .inr (.inl ⟨rfl, hi⟩)) C.P.is_.1 C.P.is_.2
  have g := h.tmp (idOf 132, .Vptr a.ib (ofs 0)) (by simp [baseS])
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_assign (loc := a.ib) (ofs := ofs 0) (bf := .Full) (v := .Vptr (V (idOf 167)) (ofs 0)) (v2 := .Vptr (V (idOf 167)) (ofs 0)) (m' := m2) ?_ (eval_struct (C.F.lcl.get _ v157)) (cast_fid _ _) ha ?_
  · show Exec.evalLvalue ge e le _ _ = _
    simp only [Exec.evalLvalue, Exec.evalExpr, g]
  apply wp_seq; apply wp_seq
  refine wp_calls (C.A.syncdir (V (idOf 147)) rl) (C.no (by decide)) (args1 (eval_array (C.F.lcl.get _ v137)) rfl) ⟨rfl, h.real.keep w2 fun _ q => C.F.lcl.old C.vid v137 q.1⟩ ?_
  rintro t1 v m1 ⟨s1, o1, h1⟩
  have I1 := I2.sy C.F s1 fun g _ => by rw [o1]
  have hI1 := hI.keep s1.only fun _ _ q => q.elim C.P.is_.1 C.P.is_.2
  have hk : r = .kept → Str m1 a.kb (t.take (a.ksz - 1)) := fun e => by
    rcases hr with ⟨h1, -⟩ | ⟨-, -, h3⟩
    · rw [h1] at e; cases e
    · exact (h3.keep w2 fun _ q => C.P.ks.2.2 q.1).keep s1.only fun _ q => q.elim C.P.ks.1 C.P.ks.2.1
  have fin : ∀ {s v}, ((s = false ∧ v = .Vint (ir 4)) ∨ (s = true ∧ ((r = .ok ∧ v = .Vint (ir 0)) ∨ (r = .kept ∧ v = .Vint (ir 2))))) → Path (a.GoS rl) (.names r t i x) (O.acts t1) (.done r t i x s) →
      ∃ m', Mem.free_list m1 (blocks_of_env ge e) = some m' ∧ ResS O a m₀ rl (.names r t i x) t1 v m' := fun {s v} hv P1 => by
    obtain ⟨m3, f, r3⟩ := C.fin (rl := rl) I1 (p := .done r t i x s) (v := v) fun m' k1 k2 => .inl ⟨r, t, i, x, s, rfl, k1 _ _ hI1 C.vid, hx, fun e => k2 _ _ (hk e) C.vkb, hv⟩
    exact ⟨m3, f, r3.at t1 (by flat) P1⟩
  rcases h1 with ⟨rfl, a1⟩ | ⟨rfl, a1⟩
  · refine wp_if (b := false) (eval_tmp (temps_gss _ _ _)) rfl ?_
    apply wp_seq; apply wp_skip
    refine wp_set (v := .Vint (ir c)) (eval_cast (eval_tmp ((temps_gso _ _ (by decide)).trans hc)) rfl) ?_
    obtain ⟨m3, f, r3⟩ := fin (s := true) (v := .Vint (ir c)) (.inr ⟨rfl, hr.imp (fun h => ⟨h.1, by rw [h.2]⟩) fun h => ⟨h.1, by rw [h.2.1]⟩⟩) (by rw [a1]; exact .one .names)
    exact wp_return_some (eval_tmp (temps_gss _ _ _)) rfl f (by show ResS O a m₀ rl _ (t1 ++ (E0 ++ E0) ++ (E0 ++ E0 ++ E0)) (.Vint (ir c)) _; simpa only [append_E0] using r3)
  · refine wp_if (b := true) (eval_tmp (temps_gss _ _ _)) rfl ?_
    apply wp_seq; apply wp_skip
    refine wp_set (v := .Vint (ir 4)) (by simp only [Exec.evalExpr]; rfl) ?_
    obtain ⟨m3, f, r3⟩ := fin (s := false) (v := .Vint (ir 4)) (.inl ⟨rfl, rfl⟩) (by rw [a1]; exact .one .nonames)
    exact wp_return_some (eval_tmp (temps_gss _ _ _)) rfl f (by show ResS O a m₀ rl _ (t1 ++ (E0 ++ E0) ++ (E0 ++ E0 ++ E0)) (.Vint (ir 4)) _; simpa only [append_E0] using r3)

/-- The new file is thrown away. -/
theorem wp_rmTmp {t : FPath} (h : As O a m₀ m₁ V rl now le m) (hs : Str m (V (idOf 165)) t) (hq : ∀ t' v m', As O a m₀ m₁ V rl now le m' → Only (SysW O.sig O.err) m m' → ((good v ∧ O.acts t' = [.del t]) ∨ (bad v ∧ O.acts t' = [.fail])) → Q.normal t' e le m') :
    Wp xi ge fl.fn.file_save rmTmp Q e le m := by
  refine wp_calls (C.A.remove _ t) (C.no (by decide)) (args1 (eval_array (C.F.lcl.get _ v155)) rfl) ⟨rfl, hs⟩ ?_
  rintro t1 v m1 ⟨s1, o1, h1⟩
  exact hq t1 v m1 (h.keep C s1.qs s1.er fun g _ => by rw [o1]) s1.only h1

abbrev dropT (x s : Nat) : statement := .Ssequence rmTmp (.Ssequence (errP x s) (retI 3))
abbrev dropE (x r s : Nat) : statement := .Ssequence (errG x r) (dropT x s)

/-- `file_remove(tmp); errno = e; return SAVE_ERR;` -/
theorem wp_dropT {x s : Nat} {t : FPath} {z : Lib.Integers.int} (h1 : As O a m₀ m₁ V rl now le m) (hs : Str m (V (idOf 165)) t) (hz : PTree.get (idOf x) le = some (.Vint z)) (hxs : idOf x ≠ idOf s) :
    Wp xi ge fl.fn.file_save (dropT x s) { normal := fun _ _ _ _ => False, ret := ResS O a m₀ rl (.drop (some .err) t) } e le m := by
  apply wp_seq
  refine wp_rmTmp C h1 hs fun t1 v m1 h2 _ hv => ?_
  apply wp_seq
  refine wp_errP (C.no (by decide)) C.F.ne (h2.I.rerr C.F) hz hxs fun m2 s2 o2 => ?_
  have I2 := h2.I.sy C.F s2 fun g _ => by rw [o2]
  have S2 := h2.seen.keep s2.only fun _ _ q => q.elim C.P.is_.1 C.P.is_.2
  refine wp_retI rfl ?_
  obtain ⟨m3, f, r3⟩ := C.fin (rl := rl) I2 (p := .stop .err) (v := .Vint (ir 3)) fun m' k1 _ => .inr ⟨k1 _ _ S2 C.vid, .inr ⟨rfl, rfl⟩⟩
  refine ⟨m3, f, r3.at t1 (by flat) ?_⟩
  rcases hv with ⟨-, a1⟩ | ⟨-, a1⟩ <;> rw [a1]
  · exact .one .drop
  · exact .one .nodrop

/-- `{ int e = errno; file_remove(tmp); errno = e; return SAVE_ERR; }` -/
theorem wp_dropE {x r s : Nat} {t : FPath} (h : As O a m₀ m₁ V rl now le m) (hs : Str m (V (idOf 165)) t) (hx : ((baseS a).map Prod.fst).contains (idOf x) = false) (hr : ((baseS a).map Prod.fst).contains (idOf r) = false) (hxs : idOf x ≠ idOf s) :
    Wp xi ge fl.fn.file_save (dropE x r s) { normal := fun _ _ _ _ => False, ret := ResS O a m₀ rl (.drop (some .err) t) } e le m := by
  apply wp_seq
  refine wp_errG (C.no (by decide)) h.I.er fun z => ?_
  exact wp_after (wp_dropT C ((h.set (idOf r) (.Vptr O.err (ofs 0)) hr).set (idOf x) (.Vint z) hx) hs (temps_gss _ _ _) hxs) fun t v m' r => r.at E0 (by flat) (by rw [O.nil]; exact .nil)
end

/-! ## The swap -/

theorem ne_base {l : List (ident × val)} {x : ident × val} {k : ident} (hx : x ∈ l) (h : (l.map Prod.fst).contains k = false) : x.1 ≠ k := fun e => by
  have : (l.map Prod.fst).contains k = true := by simp only [List.contains_iff_mem]; exact e ▸ List.mem_map_of_mem hx
  rw [h] at this; cases this


abbrev exNow : expr := .Efield (.Evar (idOf 166) tFid) (idOf 2) tint
abbrev renS (r : Nat) : statement := skip1 (.Scall (some (idOf r)) (.Evar (idOf 106) (tfun [tptr tschar, tptr tschar] tint)) [tmpE, realE])
abbrev noexS : statement := .Ssequence (.Ssequence (noFlag 247 249 248) (.Sifthenelse (tmp 248 tint) (dropE 155 245 246) .Sskip)) (.Ssequence (renS 252) (.Sifthenelse (tmp 252 tint) (dropE 156 250 251) .Sskip))
abbrev cameS : statement := .Ssequence (.Ssequence (skip1 (.Scall (some (idOf 253)) (.Evar (idOf 116) (tfun [tptr tschar, tptr tSt] tint)) [tmpE, stE])) (.Sifthenelse (.Eunop .Onotbool (tmp 253 tint) tint) (identS (fidE 169)) .Sskip))
  (.Ssequence (sameE (fidE 169) (fidE 166) 254) (.Sifthenelse (tmp 254 tint) rmTmp (.Ssequence (skip1 (.Sset (idOf 145) (ci 2 tint)))
    (skip1 (.Scall none (.Evar (idOf 82) (tfun [tptr tschar, tulong, tptr tschar] .Tvoid)) [tmp 149 (tptr tschar), tmp 150 tulong, tmpE])))))
abbrev exchS : statement := .Ssequence (skip1 (.Scall (some (idOf 255)) (.Evar (idOf 107) (tfun [tint, tptr tschar, tint, tptr tschar, tuint] tint)) [at100, tmpE, at100, realE, .Ebinop .Oshl (ci 1 tint) (ci 1 tint) tint])) (.Sifthenelse (tmp 255 tint) noexS (zeroS 169 cameS))
abbrev lostS : statement := .Ssequence (errG 170 256) (.Ssequence rmTmp (.Ssequence (errP 170 257) (.Ssequence (skip1 (.Sifthenelse (.Ebinop .Oeq (tmp 170 tint) (ci 17 tint) tint) (skip1 (.Sset (idOf 258) (.Ecast (ci 1 tint) tint))) (skip1 (.Sset (idOf 258) (.Ecast (ci 3 tint) tint))))) (.Sreturn (some (tmp 258 tint))))))
abbrev newS : statement := .Ssequence (skip1 (.Sifthenelse (tmp 148 tint) (.Ssequence (renS 260) (.Sset (idOf 259) (.Ecast (tmp 260 tint) tint)))
    (.Ssequence (skip1 (.Scall (some (idOf 261)) (.Evar (idOf 140) (tfun [tptr tschar, tptr tschar] tint)) [tmpE, realE])) (.Sset (idOf 259) (.Ecast (tmp 261 tint) tint)))))
  (.Sifthenelse (tmp 259 tint) lostS .Sskip)
abbrev takeS : statement := skip1 (.Sifthenelse exNow exchS newS)

theorem eval_exNow (L : SLayout ge) {b : block} {o : Option Fid} (hg : PTree.get (idOf 166) e = some (b, tFid)) (h : IdAt m b o) : Exec.evalExpr ge e le m exNow = some (Val.of_bool o.isSome) :=
  (eval_fld (o := 0) (c := .Mint32) L.ex rfl (eval_struct hg) rfl (by omega)).trans (by cases o with
    | none => exact h
    | some x => exact h.1)

section
variable {O : Fs xi ge} {T : FText xi ge} {a : Arg} {V : ident → block} {rl : FPath} {now : Option Fid} (C : Cs O T a e m₀ m₁ V)
include C

/-- Which failure it was: something has the name, or another. -/
def why (z : Lib.Integers.int) : Disk.Res := if Lib.Integers.Int.eq z (ir 17) then .changed else .err
omit C in
theorem why_or (z : Lib.Integers.int) : why z = .err ∨ why z = .changed := by unfold why; split; exact .inr rfl; exact .inl rfl

/-- The move failed. -/
theorem wp_lost {t : FPath} {z : Lib.Integers.int} (h : As O a m₀ m₁ V rl now le m) (hs : Str m (V (idOf 165)) t) (hz : ErrAt O.err m z) :
    Wp xi ge fl.fn.file_save lostS { normal := fun _ _ _ _ => False, ret := ResS O a m₀ rl (.drop (some (why z)) t) } e le m := by
  apply wp_seq; apply wp_seq
  refine wp_calls O.errno (C.no (by decide)) (vargs := []) rfl rfl ?_
  rintro t0 v0 m0 ⟨rfl, rfl, rfl⟩
  refine wp_set (v := .Vint z) (eval_enoE (temps_gss _ _ _) hz) ?_
  have h1 := (h.set (idOf 256) (.Vptr O.err (ofs 0)) (by simp [baseS]; decide)).set (idOf 170) (.Vint z) (by simp [baseS]; decide)
  apply wp_seq
  refine wp_rmTmp C h1 hs fun t1 v m1 h2 _ hv => ?_
  apply wp_seq
  refine wp_errP (C.no (by decide)) C.F.ne (h2.I.rerr C.F) (temps_gss _ _ _) (by decide) fun m2 s2 o2 => ?_
  have I2 := h2.I.sy C.F s2 fun g _ => by rw [o2]
  have S2 := h2.seen.keep s2.only fun _ _ q => q.elim C.P.is_.1 C.P.is_.2
  have P1 : Path (a.GoS rl) (.drop (some (why z)) t) (O.acts t1) (.stop (why z)) := by
    rcases hv with ⟨-, a1⟩ | ⟨-, a1⟩ <;> rw [a1]
    · exact .one .drop
    · exact .one .nodrop
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_if (v := Val.of_bool (Lib.Integers.Int.eq z (ir 17))) (eval_bin (eval_tmp ((temps_gso _ _ (by decide)).trans (temps_gss _ _ _))) (w := .Vint (ir 17)) (by simp only [Exec.evalExpr]) rfl) (Exec.bool_of_bool _ _ _) ?_
  cases hb : Lib.Integers.Int.eq z (ir 17) with
  | true =>
    obtain ⟨m3, f, r3⟩ := C.fin (rl := rl) I2 (p := .stop (why z)) (v := .Vint (ir 1)) fun m' k1 _ => .inr ⟨k1 _ _ S2 C.vid, .inl ⟨by rw [why, hb]; rfl, rfl⟩⟩
    apply wp_seq; apply wp_skip
    refine wp_set (v := .Vint (ir 1)) (by simp only [Exec.evalExpr]; rfl) ?_
    refine wp_return_some (eval_tmp (temps_gss _ _ _)) rfl f ?_
    exact r3.at t1 (by flat) P1
  | false =>
    obtain ⟨m3, f, r3⟩ := C.fin (rl := rl) I2 (p := .stop (why z)) (v := .Vint (ir 3)) fun m' k1 _ => .inr ⟨k1 _ _ S2 C.vid, .inr ⟨by rw [why, hb]; rfl, rfl⟩⟩
    apply wp_seq; apply wp_skip
    refine wp_set (v := .Vint (ir 3)) (by simp only [Exec.evalExpr]; rfl) ?_
    refine wp_return_some (eval_tmp (temps_gss _ _ _)) rfl f ?_
    exact r3.at t1 (by flat) P1

/-- The old file came out under the temporary name: is it the one that was looked at? -/
theorem wp_came {t : FPath} {i : Nat} {x y : Fid} (h : As O a m₀ m₁ V rl (some y) le m) (hs : Str m (V (idOf 165)) t) (hm : IdAt m (V (idOf 167)) (some x)) (hx : FidOk x) (hz : IdAt m (V (idOf 169)) none)
    (hc : PTree.get (idOf 145) le = some (.Vint (ir 0))) :
    Wp xi ge fl.fn.file_save cameS
      { normal := fun t' e' le' m' => Wp xi ge fl.fn.file_save endS { normal := fun _ _ _ _ => False, ret := fun t'' v m'' => ResS O a m₀ rl (.out y t i x) (t' ++ t'') v m'' } e' le' m', ret := fun _ _ _ => False } e le m := by
  -- once it is known what the temporary name holds
  have mid : ∀ {le1 m1 t1 o r}, As O a m₀ m₁ V rl (some y) le1 m1 → Str m1 (V (idOf 165)) t → IdAt m1 (V (idOf 167)) (some x) → IdAt m1 (V (idOf 169)) o → (∀ z, o = some z → FidOk z) → PTree.get (idOf 145) le1 = some (.Vint (ir 0)) →
      O.acts t1 = [.look t r] → (o = some y ↔ r = some (some y)) →
      Wp xi ge fl.fn.file_save (.Ssequence (sameE (fidE 169) (fidE 166) 254) (.Sifthenelse (tmp 254 tint) rmTmp (.Ssequence (skip1 (.Sset (idOf 145) (ci 2 tint)))
        (skip1 (.Scall none (.Evar (idOf 82) (tfun [tptr tschar, tulong, tptr tschar] .Tvoid)) [tmp 149 (tptr tschar), tmp 150 tulong, tmpE])))))
        { normal := fun t' e' le' m' => Wp xi ge fl.fn.file_save endS { normal := fun _ _ _ _ => False, ret := fun t'' v m'' => ResS O a m₀ rl (.out y t i x) (t1 ++ (t' ++ t'')) v m'' } e' le' m', ret := fun _ _ _ => False } e le1 m1 := by
    intro le1 m1 t1 o r h1 hs1 hm1 hz1 ho hc1 a1 hor
    apply wp_seq
    refine wp_calls (C.A.same _ _ o (some y)) (C.no (by decide)) (argsC (eval_addr' (C.F.lcl.get _ v159)) rfl (args1 (eval_addr' (C.F.lcl.get _ v156)) rfl)) ⟨rfl, hz1, h1.now_, ho, h1.ok⟩ ?_
    rintro t2 v m2 ⟨rfl, rfl, rfl⟩
    have h2 := h1.set (idOf 254) (Val.of_bool (decide (o = some y))) (by simp [baseS]; decide)
    have hc2 : PTree.get (idOf 145) (PTree.set (idOf 254) (Val.of_bool (decide (o = some y))) le1) = some (.Vint (ir 0)) := (temps_gso _ _ (by decide)).trans hc1
    refine wp_if (eval_tmp (temps_gss _ _ _)) (Exec.bool_of_bool _ _ _) ?_
    cases hb : decide (o = some y) with
    | true =>
      obtain rfl := hor.1 (of_decide_eq_true hb)
      rw [hb] at h2 hc2
      refine wp_rmTmp C h2 hs1 fun t3 v m3 h3 w3 hv => ?_
      refine wp_after (wp_end C h3 (r := .ok) (t := t) (i := i) (hm1.keep w3 fun _ _ q => q.elim (C.F.var v157).1 (C.F.var v157).2) hx hc2 (.inl ⟨rfl, rfl⟩)) fun t' v m' r => r.at (t1 ++ t3) (by flat) (.and (q := .same t i x) (by rw [a1]; exact .one .same) ?_)
      rcases hv with ⟨-, a3⟩ | ⟨-, a3⟩ <;> rw [a3]
      · exact .one .del
      · exact .one .nodel
    | false =>
      have hr : r ≠ some (some y) := fun q => of_decide_eq_false hb (hor.2 q)
      rw [hb] at h2
      apply wp_seq; apply wp_seq; apply wp_skip
      refine wp_set (v := .Vint (ir 2)) (by simp only [Exec.evalExpr]) ?_
      have h3 := h2.set (idOf 145) (.Vint (ir 2)) (by simp [baseS]; decide)
      refine wp_calls (C.A.copy a.kb _ a.ksz t) (C.no (by decide)) (argsC (eval_tmp (h3.tmp (idOf 149, .Vptr a.kb (ofs 0)) (by simp [baseS]))) rfl (argsC (eval_tmp (h3.tmp (idOf 150, .Vlong (lr a.ksz)) (by simp [baseS]))) rfl (args1 (eval_array (C.F.lcl.get _ v155)) rfl)))
        ⟨rfl, hs1, (C.P.rk.keep C.F.lcl.ent.only).keep h3.I.only, fun q => C.F.lcl.old C.vkb v155 q.symm, C.P.k0, C.P.k1⟩ ?_
      rintro t4 v m4 ⟨rfl, w4, hk⟩
      have h4 : As O a m₀ m₁ V rl (some y) _ m4 := ⟨h3.I.wr C.F w4 (.inr fun i hi => .inr (.inr ⟨rfl, hi⟩)) C.P.ks.1 C.P.ks.2.1, h3.tmp, h3.seen.keep w4 fun _ _ q => C.P.ks.2.2 q.1.symm,
        h3.real.keep w4 fun _ q => C.F.lcl.old C.vkb v137 q.1, h3.now_.keep w4 fun _ _ q => C.F.lcl.old C.vkb v156 q.1, h3.ok⟩
      exact wp_after (wp_end C h4 (r := .kept) (t := t) (i := i) (hm1.keep w4 fun _ _ q => C.F.lcl.old C.vkb v157 q.1) hx (temps_gss _ _ _) (.inr ⟨rfl, rfl, hk⟩)) fun t' v m' r => r.at t1 (by flat) (by rw [a1]; exact .one (.differs hr))
  apply wp_seq; apply wp_seq
  refine wp_calls (C.S.lstat _ t _) (C.no (by decide)) (argsC (eval_array (C.F.lcl.get _ v155)) rfl (args1 (eval_addr' (C.F.lcl.get _ v121)) rfl)) ⟨rfl, hs, h.I.room C.F v121 (congrArg intOfZ C.L.stsize), (C.F.var v121).1, (C.F.var v121).2, C.ne v121 v155 (by decide)⟩ ?_
  rintro t1 v m1 ⟨s1, o1, h1⟩
  have h2 := (h.keep C (s1.qs (.inl rfl)) s1.er fun g _ => by rw [o1]).set (idOf 253) v (by simp [baseS]; decide)
  have hs1 : Str m1 (V (idOf 165)) t := hs.keep s1.only fun _ q => q.elim (fun q => q.elim (C.F.var v155).1 (C.F.var v155).2) fun q => C.ne v155 v121 (by decide) q.1
  have hm1 : IdAt m1 (V (idOf 167)) (some x) := hm.keep s1.only fun _ _ q => q.elim (fun q => q.elim (C.F.var v157).1 (C.F.var v157).2) fun q => C.ne v157 v121 (by decide) q.1
  have hz1 : IdAt m1 (V (idOf 169)) none := hz.keep s1.only fun _ _ q => q.elim (fun q => q.elim (C.F.var v159).1 (C.F.var v159).2) fun q => C.ne v159 v121 (by decide) q.1
  have hc1 : PTree.get (idOf 145) (PTree.set (idOf 253) v le) = some (.Vint (ir 0)) := (temps_gso _ _ (by decide)).trans hc
  rcases h1 with ⟨rfl, z, -, h1⟩ | ⟨x', rfl, a1, hS, -⟩
  · refine wp_if (v := .Vint (ir 0)) (b := false) (by simp only [Exec.evalExpr, opt_gss']; rfl) rfl (wp_skip ?_)
    have : ∃ r, O.acts t1 = [.look t r] ∧ r ≠ some (some y) := by
      rcases h1 with ⟨-, a1⟩ | ⟨-, a1⟩
      · exact ⟨_, a1, by simp⟩
      · exact ⟨_, a1, by simp⟩
    obtain ⟨r, a1, hr⟩ := this
    refine wp_conseq (fun t' e' le' m' q => wp_after q fun t'' v m'' r => r.at E0 (by flat) (by rw [O.nil]; exact .nil)) (fun _ _ _ _ (q : False) => q.elim) (fun _ _ _ _ (q : False) => q.elim) (fun _ _ _ (q : False) => q.elim) (mid h2 hs1 hm1 hz1 (by simp) hc1 (r := r) a1 ⟨fun q => (by cases q), fun q => absurd q hr⟩)
  · refine wp_if (v := .Vint (ir 1)) (b := true) (by simp only [Exec.evalExpr, opt_gss']; rfl) rfl ?_
    refine wp_calls (C.N.ident _ _ x') (C.no (by decide)) (argsC (eval_addr' (C.F.lcl.get _ v121)) rfl (args1 (eval_addr' (C.F.lcl.get _ v159)) rfl))
      ⟨rfl, hS, h2.I.room C.F v159 (congrArg intOfZ C.L.fsize), C.ne v121 v159 (by decide)⟩ ?_
    rintro t5 v m5 ⟨rfl, w5, hI5⟩
    have hf5 : O.open_ m5 = O.open_ m1 := O.keep' w5 fun _ q => (C.F.var v159).1 q.1.symm
    have h5 := h2.keep C (w5.mono fun _ _ q => .inr (.inr (.inr (.inr (.inr (.inr q.1)))))) (fun h => h.keep w5 fun _ q => (C.F.var v159).2 q.1.symm) fun g _ => by rw [hf5]
    refine wp_conseq (fun t' e' le' m' q => wp_after q fun t'' v m'' r => r.at E0 (by flat) (by rw [O.nil]; exact .nil)) (fun _ _ _ _ (q : False) => q.elim) (fun _ _ _ _ (q : False) => q.elim) (fun _ _ _ (q : False) => q.elim) (mid h5 (hs1.keep w5 fun _ q => C.ne v155 v159 (by decide) q.1) (hm1.keep w5 fun _ _ q => C.ne v157 v159 (by decide) q.1) hI5
      (fun z q => id_lit q ▸ hS.ok) hc1 (r := some (some x')) a1 ⟨fun q => by rw [q], fun q => Option.some.inj q⟩)

/-- The new file, whole and durable, takes the name; or everything stays as it was. -/
theorem wp_take (h : As O a m₀ m₁ V rl now le m) {t : FPath} {i : Nat} {x : Fid} (hs : Str m (V (idOf 165)) t) (hm : IdAt m (V (idOf 167)) (some x)) (hx : FidOk x) (hc : PTree.get (idOf 145) le = some (.Vint (ir 0))) :
    Wp xi ge fl.fn.file_save (.Ssequence takeS endS) { normal := fun _ _ _ _ => False, ret := ResS O a m₀ rl (.ready now t i x) } e le m := by
  have k137 : ∀ {W} {m m' : mem}, Only W m m' → (∀ i, ¬ W (V (idOf 165)) i) → (∀ i, ¬ W (V (idOf 167)) i) → Str m (V (idOf 165)) t ∧ IdAt m (V (idOf 167)) (some x) → Str m' (V (idOf 165)) t ∧ IdAt m' (V (idOf 167)) (some x) := fun w h1 h2 h => ⟨h.1.keep w h1, h.2.keep w fun i _ => h2 i⟩
  have ks : ∀ {m m' : mem}, Only (SysW O.sig O.err) m m' → Str m (V (idOf 165)) t ∧ IdAt m (V (idOf 167)) (some x) → Str m' (V (idOf 165)) t ∧ IdAt m' (V (idOf 167)) (some x) := fun w => k137 w (fun _ q => q.elim (C.F.var v155).1 (C.F.var v155).2) fun _ q => q.elim (C.F.var v157).1 (C.F.var v157).2
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_if (eval_exNow C.L (C.F.lcl.get _ v156) h.now_) (Exec.bool_of_bool _ _ _) ?_
  cases now with
  | none =>
    -- nothing had the name
    have won : ∀ {le' m'} {T' : trace}, As O a m₀ m₁ V rl none le' m' → IdAt m' (V (idOf 167)) (some x) → PTree.get (idOf 145) le' = some (.Vint (ir 0)) → Path (a.GoS rl) (.ready none t i x) (O.acts T') (.names .ok t i x) →
        Wp xi ge fl.fn.file_save endS { normal := fun _ _ _ _ => False, ret := fun t'' v m'' => ResS O a m₀ rl (.ready none t i x) (T' ++ t'') v m'' } e le' m' := fun h' hm' hc' P1 =>
      wp_after (wp_end C h' hm' hx hc' (.inl ⟨rfl, rfl⟩)) fun t' v m' r => r.at _ rfl P1
    have lost : ∀ {le' m' z} {T' : trace}, As O a m₀ m₁ V rl none le' m' → Str m' (V (idOf 165)) t → ErrAt O.err m' z → Path (a.GoS rl) (.ready none t i x) (O.acts T') (.drop (some (why z)) t) →
        Wp xi ge fl.fn.file_save lostS { normal := fun _ _ _ _ => False, ret := fun t'' v m'' => ResS O a m₀ rl (.ready none t i x) (T' ++ t'') v m'' } e le' m' := fun h' hs' hz' P1 =>
      wp_after (wp_lost C h' hs' hz') fun t' v m' r => r.at _ rfl P1
    apply wp_seq; apply wp_seq; apply wp_skip
    refine wp_if (b := a.force) (eval_tmp (h.tmp (idOf 148, Val.of_bool a.force) (by simp [baseS]))) (Exec.bool_of_bool _ _ _) ?_
    cases hf : a.force with
    | true =>
      apply wp_seq
      refine wp_calls (C.S.rename _ _ t rl) (C.no (by decide)) (argsC (eval_array (C.F.lcl.get _ v155)) rfl (args1 (eval_array (C.F.lcl.get _ v137)) rfl)) ⟨rfl, hs, h.real⟩ ?_
      rintro t4 v m4 ⟨s4, o4, h4⟩
      have h5 := (h.keep C s4.qs s4.er fun g _ => by rw [o4]).set (idOf 260) v (by simp [baseS]; decide)
      have q4 := ks s4.only ⟨hs, hm⟩
      have hF : (a.GoS rl) = (a.GoS rl) := rfl
      rcases h4 with ⟨rfl, a4⟩ | ⟨rfl, a4⟩
      · refine wp_set (v := .Vint (ir 0)) (eval_cast (eval_tmp (opt_gss' _ _ _)) rfl) ?_
        refine wp_if (b := false) (eval_tmp (temps_gss _ _ _)) rfl (wp_skip ?_)
        exact wp_after (won (T' := t4) (h5.set (idOf 259) _ (by simp [baseS]; decide)) q4.2 ((temps_gso _ _ (by decide)).trans ((temps_gso _ _ (by decide)).trans hc)) (by rw [a4]; exact .one (.over hf))) fun t' v m' r => r.at E0 (by flat) (by rw [O.nil]; exact .nil)
      · refine wp_set (v := .Vint (ir (-1))) (eval_cast (eval_tmp (opt_gss' _ _ _)) rfl) ?_
        refine wp_if (b := true) (eval_tmp (temps_gss _ _ _)) rfl ?_
        have h6 := h5.set (idOf 259) (.Vint (ir (-1))) (by simp [baseS]; decide)
        obtain ⟨z, hz⟩ := h6.I.er
        exact wp_after (lost (T' := t4) h6 q4.1 hz (by rw [a4]; exact .one (.noswap (why_or z)))) fun t' v m' r => r.at E0 (by flat) (by rw [O.nil]; exact .nil)
    | false =>
      apply wp_seq
      refine wp_calls (C.move _ _ t rl) (C.no (by decide)) (argsC (eval_array (C.F.lcl.get _ v155)) rfl (args1 (eval_array (C.F.lcl.get _ v137)) rfl)) ⟨rfl, hs, h.real, h.I.valid C.F C.F.sig, h.I.rerr C.F, h.I.er, C.P.ne, C.F.var v155, C.F.var v137⟩ ?_
      rintro t4 v m4 ⟨th, ⟨z, hz, h4⟩, o4⟩
      have w4 : Only (SysW O.sig O.err) m m4 := Thru.only' th
      have h5 := (h.keep C (w4.mono fun _ _ h => h.elim .inl fun h => .inr (.inl h)) (fun _ => ⟨z, hz⟩) fun g hg => o4 g (by rw [h.I.fds g hg]; exact hg)).set (idOf 261) v (by simp [baseS]; decide)
      have q4 := ks w4 ⟨hs, hm⟩
      rcases h4 with ⟨rfl, a4⟩ | ⟨rfl, a4⟩
      · refine wp_set (v := .Vint (ir 0)) (eval_cast (eval_tmp (opt_gss' _ _ _)) rfl) ?_
        refine wp_if (b := false) (eval_tmp (temps_gss _ _ _)) rfl (wp_skip ?_)
        exact wp_after (won (T' := t4) (h5.set (idOf 259) _ (by simp [baseS]; decide)) q4.2 ((temps_gso _ _ (by decide)).trans ((temps_gso _ _ (by decide)).trans hc)) (by
          rcases a4 with a4 | a4 <;> rw [a4]
          · exact .one .move
          · exact .step .plain (.step .free (.one .ren)))) fun t' v m' r => r.at E0 (by flat) (by rw [O.nil]; exact .nil)
      · refine wp_set (v := .Vint (ir (-1))) (eval_cast (eval_tmp (opt_gss' _ _ _)) rfl) ?_
        refine wp_if (b := true) (eval_tmp (temps_gss _ _ _)) rfl ?_
        have h6 := h5.set (idOf 259) (.Vint (ir (-1))) (by simp [baseS]; decide)
        exact wp_after (lost (T' := t4) h6 q4.1 hz (by
          rcases a4 with a4 | ⟨rfl, x', a4⟩ | a4 | a4 <;> rw [a4]
          · exact .one (.noswap (why_or z))
          · exact .step .plain (.one .taken)
          · exact .step .plain (.one (.unseen (why_or z)))
          · exact .step .plain (.step .free (.one (.noren (why_or z)))))) fun t' v m' r => r.at E0 (by flat) (by rw [O.nil]; exact .nil)
  | some y =>
    apply wp_seq
    refine wp_calls (C.S.rename2 _ _ t rl 2 (.inr rfl)) (C.no (by decide)) (argsC (v := .Vint (ir (-100))) (by simp only [Exec.evalExpr]; rfl) rfl (argsC (eval_array (C.F.lcl.get _ v155)) rfl (argsC (v := .Vint (ir (-100))) (by simp only [Exec.evalExpr]; rfl) rfl
      (argsC (eval_array (C.F.lcl.get _ v137)) rfl (args1 (v := .Vint (ir 2)) (by simp only [Exec.evalExpr]; rfl) rfl))))) ⟨rfl, hs, h.real⟩ ?_
    rintro t1 v m1 ⟨s1, o1, h1⟩
    have h2 := (h.keep C s1.qs s1.er fun g _ => by rw [o1]).set (idOf 255) v (by simp [baseS]; decide)
    have q2 := ks s1.only ⟨hs, hm⟩
    have hc2 : PTree.get (idOf 145) (PTree.set (idOf 255) v le) = some (.Vint (ir 0)) := (temps_gso _ _ (by decide)).trans hc
    rcases h1 with ⟨rfl, a1⟩ | ⟨rfl, a1⟩
    · -- swapped: what came out?
      refine wp_if (b := false) (eval_tmp (opt_gss' _ _ _)) rfl ?_
      refine wp_zero C.L (C.F.lcl.get _ v159) (h2.I.room C.F v159 (congrArg intOfZ C.L.fsize)) fun m3 w3 hz => ?_
      have f3 : O.open_ m3 = O.open_ m1 := O.keep' w3 fun _ q => (C.F.var v159).1 q.1.symm
      have h3 := h2.keep C (w3.mono fun _ _ q => .inr (.inr (.inr (.inr (.inr (.inr q.1)))))) (fun h => h.keep w3 fun _ q => (C.F.var v159).2 q.1.symm) fun g _ => by rw [f3]
      have := wp_came C h3 (t := t) (i := i) (q2.1.keep w3 fun _ q => C.ne v155 v159 (by decide) q.1) (q2.2.keep w3 fun _ _ q => C.ne v157 v159 (by decide) q.1) hx hz hc2
      refine wp_conseq (fun t' e' le' m' q => wp_after q fun t'' v m'' r => r.at t1 (by flat) (by rw [a1]; exact .one .swap)) (fun _ _ _ _ (q : False) => q.elim) (fun _ _ _ _ (q : False) => q.elim) (fun _ _ _ (q : False) => q.elim) this
    · -- no exchange here
      refine wp_if (b := true) (eval_tmp (opt_gss' _ _ _)) rfl ?_
      apply wp_seq; apply wp_seq
      refine wp_noFlag (C.no (by decide)) h2.I.er fun b le1 hle hb => ?_
      have h3 : As O a m₀ m₁ V rl (some y) le1 m1 := ⟨h2.I, fun x hx => (hle _ (ne_base hx (by simp [baseS]; decide)) (ne_base hx (by simp [baseS]; decide)) (ne_base hx (by simp [baseS]; decide))).trans (h2.tmp x hx), h2.seen, h2.real, h2.now_, h2.ok⟩
      have hc3 : PTree.get (idOf 145) le1 = some (.Vint (ir 0)) := (hle _ (by decide) (by decide) (by decide)).trans hc2
      refine wp_if (eval_tmp hb) (Exec.bool_of_bool _ _ _) ?_
      cases b with
      | true => exact wp_after (wp_dropE C h3 q2.1 (by simp [baseS]; decide) (by simp [baseS]; decide) (by decide)) fun t' v m' r => r.at t1 (by flat) (by rw [a1]; exact .one (.noswap (.inl rfl)))
      | false =>
        apply wp_skip
        apply wp_seq
        refine wp_calls (C.S.rename _ _ t rl) (C.no (by decide)) (argsC (eval_array (C.F.lcl.get _ v155)) rfl (args1 (eval_array (C.F.lcl.get _ v137)) rfl)) ⟨rfl, q2.1, h3.real⟩ ?_
        rintro t4 v m4 ⟨s4, o4, h4⟩
        have h5 := (h3.keep C s4.qs s4.er fun g _ => by rw [o4]).set (idOf 252) v (by simp [baseS]; decide)
        have q4 := ks s4.only q2
        rcases h4 with ⟨rfl, a4⟩ | ⟨rfl, a4⟩
        · refine wp_if (b := false) (eval_tmp (opt_gss' _ _ _)) rfl (wp_skip ?_)
          exact wp_after (wp_end C h5 q4.2 hx (r := .ok) (t := t) (i := i) (c := 0) ((temps_gso _ _ (by decide)).trans hc3) (.inl ⟨rfl, rfl⟩)) fun t' v m' r => r.at (t1 ++ t4) (by flat)
            (Path.and (q := .plain (some y) t i x) (by rw [a1]; exact .one .plain) (by rw [a4]; exact .one .ren))
        · refine wp_if (b := true) (eval_tmp (opt_gss' _ _ _)) rfl ?_
          exact wp_after (wp_dropE C h5 q4.1 (by simp [baseS]; decide) (by simp [baseS]; decide) (by decide)) fun t' v m' r => r.at (t1 ++ t4) (by flat)
            (Path.and (q := .plain (some y) t i x) (by rw [a1]; exact .one .plain) (by rw [a4]; exact .one (.noren (.inl rfl))))
end

end Homeros.Reader.Sv
