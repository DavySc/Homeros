import HomerosProof.Target
import HomerosProof.Reload

/-! # Has the file changed?  `file_id`, `file_open` and `file_watch_read` of src/file/file.c -/

namespace Homeros.Reader.Sv

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

variable {xi : ExternalCalls} {ge : genv} {f : function} {Q : Post} {e : env} {le : temp_env} {m m' m₀ m₁ : mem}

structure AskW (O : Fs xi ge) : Prop where
  memset : ∀ (b : block) (n : Nat), n < 2 ^ 63 → Calls xi ge (idOf 64) [tptr .Tvoid, tint, tulong] (tptr .Tvoid)
    { pre := fun args m => args = [.Vptr b (ofs 0), .Vint (ir 0), .Vlong (lr n)] ∧ Room m b 0 n
      post := fun _ m t _ m' => t = E0 ∧ Wrote b 0 n m m' ∧ Held m' b 0 (List.replicate n 0) }
  /-- open for reading (O_CLOEXEC): the file, or none is there (ENOENT), or it cannot be opened. -/
  open_ : ∀ (pb : block) (p : FPath), CallsV xi ge (idOf 104) [tptr tschar, tint] tint
    { pre := fun args m => args = [.Vptr pb (ofs 0), .Vint (ir 524288)] ∧ Str m pb p
      post := fun _ m t v m' => Sy O m m' ∧ ((bad v ∧ O.open_ m' = O.open_ m ∧ ∃ z, ErrAt O.err m' z ∧ ((z = ir 2 ∧ O.acts t = [.look p (some none)]) ∨ (Lib.Integers.Int.eq z (ir 2) = false ∧ O.acts t = [.openf p none]))) ∨
        ∃ fd i : Nat, v = .Vint (ir fd) ∧ New O fd i m m' ∧ O.acts t = [.openf p (some i)]) }
  /-- fstat: never ENOENT -/
  fstat : ∀ (fd i o : Nat) (sb : block), Calls xi ge (idOf 115) [tint, tptr tSt] tint
    { pre := fun args m => args = [.Vint (ir fd), .Vptr sb (ofs 0)] ∧ O.open_ m fd = some (i, o) ∧ Room m sb 0 144 ∧ sb ≠ O.sig ∧ sb ≠ O.err
      post := fun _ m t v m' => Sy' O sb 144 m m' ∧ O.open_ m' = O.open_ m ∧ ((bad v ∧ O.acts t = [.fstat i none] ∧ ∃ z, ErrAt O.err m' z ∧ Lib.Integers.Int.eq z (ir 2) = false) ∨ ∃ x, good v ∧ O.acts t = [.fstat i (some x)] ∧ StAt m' sb x ∧ StAt2 m' sb) }
  /-- read, of the watch: any events, or none left (EAGAIN), or an error; they and EINTR do not come for ever. -/
  events : ∀ (fd : Int) (b : block), Calls xi ge (idOf 122) [tint, tptr .Tvoid, tulong] tlong
    { pre := fun args m => args = [.Vint (ir fd), .Vptr b (ofs 0), .Vlong (lr (4096 : Nat))] ∧ Room m b 0 4096 ∧ b ≠ O.sig ∧ b ≠ O.err
      post := fun _ m t v m' => Sy' O b 4096 m m' ∧ O.open_ m' = O.open_ m ∧ O.acts t = [] ∧
        ((∃ r : Int, 0 < r ∧ r ≤ 4096 ∧ v = .Vlong (lr r) ∧ O.left m' < O.left m) ∨ v = .Vlong (lr (0 : Int)) ∨
         (v = .Vlong (lr (-1)) ∧ ErrAt O.err m' (ir 4) ∧ O.left m' < O.left m) ∨
         (v = .Vlong (lr (-1)) ∧ ∃ z, ErrAt O.err m' z ∧ Lib.Integers.Int.eq z (ir 4) = false)) }

/-- What stands around a call of these. -/
structure Around (O : Fs xi ge) (m : mem) : Prop where
  sig : Mem.valid_block m O.sig
  err : Room m O.err 0 4
  er : Er O.err m
  ne : O.err ≠ O.sig

/-- What such a call leaves as it was: all but `W`, and the open files. -/
structure Calm (O : Fs xi ge) (W : block → Z → Prop) (m m' : mem) : Prop where
  thru : Thru (fun _ => False) W m m'
  er : Er O.err m'
  fds : ∀ g, O.open_ m g ≠ none → O.open_ m' g = O.open_ m g

theorem zero_id {b : block} (h : Held m b 0 (List.replicate 40 0)) : IdAt m b none := by
  have h : Held m b 0 (List.replicate 4 0 ++ List.replicate 36 0) := h
  exact h.split.1.load32 rfl rfl

/-- `file_id`: what the name holds, or -1. -/
def fileIdSpec (O : Fs xi ge) (pb : block) (p : FPath) (xb : block) : FunSpec where
  pre args m := args = [.Vptr pb (ofs 0), .Vptr xb (ofs 0)] ∧ Str m pb p ∧ (pb ≠ O.sig ∧ pb ≠ O.err) ∧ Room m xb 0 40 ∧ xb ≠ pb ∧ (xb ≠ O.sig ∧ xb ≠ O.err) ∧ Around O m
  post _ m t v m' := Calm O (fun b i => SysW O.sig O.err b i ∨ Span xb 0 40 b i) m m' ∧
    ((bad v ∧ O.acts t = [.look p none]) ∨ ∃ o, good v ∧ O.acts t = [.look p (some o)] ∧ IdAt m' xb o ∧ ∀ z, o = some z → FidOk z)

abbrev memsetS (n : Nat) (sz : expr) : statement := skip1 (.Scall none (.Evar (idOf 64) (tfun [tptr .Tvoid, tint, tulong] (tptr .Tvoid))) [tmp n (tptr tFid), ci 0 tint, sz])
abbrev stA : expr := .Eaddrof (.Evar (idOf 131) tSt) (tptr tSt)
abbrev identC : statement := skip1 (.Scall none (.Evar (idOf 133) (tfun [tptr tSt, tptr tFid] .Tvoid)) [stA, tmp 132 (tptr tFid)])
kernel_rfl fileId_body : fl.body.file_id = .Ssequence (memsetS 132 (.Esizeof tFid tulong)) (.Ssequence
  (.Ssequence (skip1 (.Scall (some (idOf 217)) (.Evar (idOf 114) (tfun [tptr tschar, tptr tSt] tint)) [tmp 134 (tptr tschar), stA]))
    (.Sifthenelse (tmp 217 tint) (.Ssequence (.Ssequence (eno 215) (.Sifthenelse (.Ebinop .Oeq (enoE 215) (ci 2 tint) tint)
        (skip1 (.Sset (idOf 216) (.Ecast (ci 0 tint) tint))) (skip1 (.Sset (idOf 216) (.Ecast neg1 tint)))))
      (.Sreturn (some (tmp 216 tint)))) .Sskip))
  (.Ssequence identC (retI 0)))

theorem eval_size (L : SLayout ge) : Exec.evalExpr ge e le m (.Esizeof tFid tulong) = some (.Vlong (lr (40 : Nat))) := by
  simp only [Exec.evalExpr, L.fsize]; rfl

theorem fileId_ok (O : Fs xi ge) (S : AskS O) (A : AskW O) (L : SLayout ge) (hi : ∀ sb ib x, Calls xi ge (idOf 133) [tptr tSt, tptr tFid] .Tvoid (identSpec sb ib x)) (pb : block) (p : FPath) (xb : block) :
    Satisfies xi ge (.Internal fl.fn.file_id) (fileIdSpec O pb p xb) := by
  let le0 := PTree.set (idOf 132) (.Vptr xb (ofs 0)) (PTree.set (idOf 134) (.Vptr pb (ofs 0)) (create_undef_temps fl.fn.file_id.fn_temps))
  let vs := fl.fn.file_id.fn_vars
  let W : block → Z → Prop := fun b i => SysW O.sig O.err b i ∨ Span xb 0 40 b i
  have hnd : (vs.map Prod.fst).Nodup := by decide
  refine satisfies_internal (Entry := fun _ m₀ e le m => Entered ge m₀ vs empty_env e m ∧ le = le0) ?_ ?_
  · rintro args m ⟨rfl, -⟩
    obtain ⟨e, m1, ha, h⟩ := enter ge vs m empty_env hnd
    exact ⟨e, le0, m1, ⟨norepet_of_nodup hnd, norepet_of_nodup (by decide), fun x y hx hy => (by decide : ∀ x ∈ _, ∀ y ∈ _, x ≠ y) x hx y hy, ha, rfl⟩, h, rfl⟩
  rintro args m₀ ⟨rfl, hP, hp2, hR, hxp, hx2, hA⟩
  rw [triple_iff_wp]
  rintro e le m₁ ⟨hE1, rfl⟩
  obtain ⟨V, L0⟩ := lcl hE1 hnd
  have F : Fr O vs e m₀ m₁ V W := ⟨L0, hA.sig, hA.err, hA.ne, fun _ _ h => .inl h⟩
  have I0 : In O vs m₀ m₁ V W m₁ := In.first F hA.er
  have hv : ((idOf 131, tSt) : ident × type) ∈ vs := .head _
  have gl := L0.get _ hv
  have vP : Mem.valid_block m₀ pb := hP.1.valid (by simp)
  have vX : Mem.valid_block m₀ xb := valid_room hR (by omega)
  have hl2 := F.var hv
  have sP : ∀ {m}, In O vs m₀ m₁ V W m → Str m pb p := fun h => h.str F hP vP fun _ q => q.elim (fun q => q.elim hp2.1 hp2.2) fun q => hxp q.1.symm
  have rX : ∀ {m}, In O vs m₀ m₁ V W m → Room m xb 0 40 := fun h => (hR.keep L0.ent.only).keep h.only
  have hW : ∀ i, Within 0 40 i → W xb i := fun i h => .inr ⟨rfl, h⟩
  have hn := fun k h => L0.none k h
  have g2 : PTree.get (idOf 132) le0 = some (.Vptr xb (ofs 0)) := temps_gss _ _ _
  have g4 : PTree.get (idOf 134) le0 = some (.Vptr pb (ofs 0)) := by simp (config := {decide := true}) only [le0, temps_gso, temps_gss]
  have out : ∀ {m tr v}, In O vs m₀ m₁ V W m → ((bad v ∧ O.acts tr = [.look p none]) ∨ ∃ o, good v ∧ O.acts tr = [.look p (some o)] ∧ IdAt m xb o ∧ ∀ z, o = some z → FidOk z) →
      ∃ m', Mem.free_list m (blocks_of_env ge e) = some m' ∧ (fileIdSpec O pb p xb).post [.Vptr pb (ofs 0), .Vptr xb (ofs 0)] m₀ tr v m' := by
    intro m tr v I h
    obtain ⟨m3, f, t, er, o, u⟩ := I.leave F
    refine ⟨m3, f, ⟨t, er, o⟩, h.imp id fun ⟨o, g, a, i, k⟩ => ⟨o, g, a, ?_, k⟩⟩
    cases o with
    | none => exact Mem.load_unchanged_on _ _ _ _ _ _ _ u (fun _ _ => vX) i
    | some x => exact ⟨Mem.load_unchanged_on _ _ _ _ _ _ _ u (fun _ _ => vX) i.1, Mem.load_unchanged_on _ _ _ _ _ _ _ u (fun _ _ => vX) i.2.1, Mem.load_unchanged_on _ _ _ _ _ _ _ u (fun _ _ => vX) i.2.2.1,
        Mem.load_unchanged_on _ _ _ _ _ _ _ u (fun _ _ => vX) i.2.2.2.1, Mem.load_unchanged_on _ _ _ _ _ _ _ u (fun _ _ => vX) i.2.2.2.2⟩
  rw [fl.fn.file_id.fn_body_eq, fileId_body]
  apply wp_seq
  refine wp_calls (A.memset xb 40 (by omega)) (hn _ (by decide)) (argsC (eval_tmp g2) rfl (argsC (v := .Vint (ir 0)) (by simp only [Exec.evalExpr]) rfl (args1 (eval_size L) rfl))) ⟨rfl, rX I0⟩ ?_
  rintro t1 v1 m2 ⟨rfl, w1, h1⟩
  have I1 := I0.wr F w1 (.inr hW) hx2.1 hx2.2
  apply wp_seq; apply wp_seq
  refine wp_calls (S.stat pb p _) (hn _ (by decide)) (argsC (eval_tmp g4) rfl (args1 (eval_addr' gl) rfl)) ⟨rfl, sP I1, I1.room F hv (congrArg intOfZ L.stsize), hl2.1, hl2.2, L0.old vP hv⟩ ?_
  rintro t2 v m3 ⟨s2, o2, h2⟩
  have I2 := I1.sy' F s2 ⟨_, hv, rfl⟩ fun g _ => by rw [o2]
  rcases h2 with ⟨rfl, z, hz, h2⟩ | ⟨x, rfl, a2, hS, -⟩
  · refine wp_if (v := .Vint (ir (-1))) (b := true) (eval_tmp (opt_gss' _ _ _)) rfl ?_
    apply wp_seq; apply wp_seq
    refine wp_calls O.errno (hn _ (by decide)) (vargs := []) rfl rfl ?_
    rintro t5 v1 m6 ⟨rfl, rfl, rfl⟩
    refine wp_if (eval_enoIs 2 (opt_gss' _ _ _) hz) (Exec.bool_of_bool _ _ _) ?_
    rcases h2 with ⟨rfl, a2⟩ | ⟨hz2, a2⟩
    · apply wp_seq; apply wp_skip
      refine wp_set (v := .Vint (ir 0)) (by simp only [Exec.evalExpr]; rfl) ?_
      obtain ⟨m', f', r⟩ := out I2 (tr := E0 ++ (t2 ++ (E0 ++ E0))) (v := .Vint (ir 0)) (.inr ⟨none, rfl, (by simp only [O.app, O.nil, a2, List.append_nil, List.nil_append]), zero_id (h1.only s2.only fun _ _ q => q.elim (fun q => q.elim hx2.1 hx2.2) fun q => L0.old vX hv q.1.symm), nofun⟩)
      exact wp_return_some (eval_tmp (temps_gss _ _ _)) rfl f' r
    · rw [hz2]
      apply wp_seq; apply wp_skip
      refine wp_set (v := .Vint (ir (-1))) (by simp only [Exec.evalExpr]; rfl) ?_
      obtain ⟨m', f', r⟩ := out I2 (tr := E0 ++ (t2 ++ (E0 ++ E0))) (v := .Vint (ir (-1))) (.inl ⟨rfl, (by simp only [O.app, O.nil, a2, List.append_nil, List.nil_append])⟩)
      exact wp_return_some (eval_tmp (temps_gss _ _ _)) rfl f' r
  · refine wp_if (v := .Vint (ir 0)) (b := false) (eval_tmp (opt_gss' _ _ _)) rfl (wp_skip ?_)
    apply wp_seq
    refine wp_calls (hi _ xb x) (hn _ (by decide)) (argsC (eval_addr' gl) rfl (args1 (eval_tmp ((temps_gso _ _ (by decide)).trans g2)) rfl)) ⟨rfl, hS, rX I2, L0.old vX hv⟩ ?_
    rintro t5 v m5 ⟨rfl, w5, hI5⟩
    have I5 := I2.wr F w5 (.inr hW) hx2.1 hx2.2
    refine wp_retI rfl ?_
    exact out I5 (.inr ⟨some x, rfl, (by simp only [O.app, O.nil, a2, List.append_nil, List.nil_append]), hI5, fun z q => id_lit q ▸ hS.ok⟩)

/-- `file_watch_read`: the events are read, and then a look decides: 1, the name does not hold what `seen` says; 0, it does; or -1. -/
def watchSpec (O : Fs xi ge) (fd : Int) (pb : block) (p : FPath) (ib : block) (seen : Option Fid) : FunSpec where
  pre args m := args = [.Vint (ir fd), .Vptr pb (ofs 0), .Vptr ib (ofs 0)] ∧ Str m pb p ∧ (pb ≠ O.sig ∧ pb ≠ O.err) ∧ IdAt m ib seen ∧ (∀ z, seen = some z → FidOk z) ∧ Mem.valid_block m ib ∧ (ib ≠ O.sig ∧ ib ≠ O.err) ∧ Around O m
  post _ m t v m' := Calm O (SysW O.sig O.err) m m' ∧
    ((bad v ∧ (O.acts t = [] ∨ O.acts t = [.look p none])) ∨ ∃ o, O.acts t = [.look p (some o)] ∧ v = Val.of_bool (decide (seen ≠ o)))

abbrev rW : expr := tmp 145 tlong
abbrev negW (r v : Nat) (s : expr) : statement := skip1 (.Sifthenelse (.Ebinop .Olt rW (ci 0 tint) tint) (.Ssequence (eno v) (.Sset (idOf r) (.Ecast s tbool))) (.Sset (idOf r) (ci 0 tint)))
abbrev drainB : statement := .Ssequence (skip1 .Sskip) (.Ssequence
  (.Ssequence (skip1 (.Scall (some (idOf 215)) (.Evar (idOf 122) (tfun [tint, tptr .Tvoid, tulong] tlong)) [tmp 174 tint, .Evar (idOf 95) (.Tarray tschar (zOfInt 4096) at0), .Esizeof (.Tarray tschar (zOfInt 4096) at0) tulong]))
    (.Sset (idOf 145) (tmp 215 tlong)))
  (.Ssequence (skip1 (.Sifthenelse (.Ebinop .Ogt rW (ci 0 tint) tint) .Scontinue .Sskip))
  (.Ssequence (.Ssequence (negW 216 217 (.Ebinop .Oeq (enoE 217) (ci 4 tint) tint)) (.Sifthenelse (tmp 216 tint) .Scontinue .Sskip))
  (.Ssequence (.Ssequence (negW 218 219 (.Ebinop .One (enoE 219) (ci 11 tint) tint)) (.Sifthenelse (tmp 218 tint) (skip1 (.Sreturn (some neg1))) .Sskip))
    .Sbreak))))
abbrev nowA : expr := .Eaddrof (.Evar (idOf 166) tFid) (tptr tFid)
kernel_rfl watch_body : fl.body.file_watch_read = .Ssequence (.Sloop drainB .Sskip) (.Ssequence
  (.Ssequence (skip1 (.Scall (some (idOf 220)) (.Evar (idOf 135) (tfun [tptr tschar, tptr tFid] tint)) [tmp 134 (tptr tschar), nowA]))
    (.Sifthenelse (tmp 220 tint) (skip1 (.Sset (idOf 221) (.Ecast neg1 tint)))
      (.Ssequence (skip1 (.Scall (some (idOf 222)) (.Evar (idOf 83) (tfun [tptr tFid, tptr tFid] tint)) [tmp 132 (tptr tFid), nowA]))
        (.Sset (idOf 221) (.Ecast (.Eunop .Onotbool (tmp 222 tint) tint) tint)))))
  (.Sreturn (some (tmp 221 tint))))

theorem cast_bi (b : Bool) : sem_cast (Val.of_bool b) tint tint m = some (Val.of_bool b) := by cases b <;> rfl

theorem watch_ok (O : Fs xi ge) (K : Ask O) (A : AskW O) (L : SLayout ge) (hid : ∀ pb p xb, Calls xi ge (idOf 135) [tptr tschar, tptr tFid] tint (fileIdSpec O pb p xb)) (fd : Int) (pb : block) (p : FPath) (ib : block) (seen : Option Fid) :
    Satisfies xi ge (.Internal fl.fn.file_watch_read) (watchSpec O fd pb p ib seen) := by
  let le0 := PTree.set (idOf 132) (.Vptr ib (ofs 0)) (PTree.set (idOf 134) (.Vptr pb (ofs 0)) (PTree.set (idOf 174) (.Vint (ir fd)) (create_undef_temps fl.fn.file_watch_read.fn_temps)))
  let vs := fl.fn.file_watch_read.fn_vars
  let W : block → Z → Prop := SysW O.sig O.err
  have hnd : (vs.map Prod.fst).Nodup := by decide
  refine satisfies_internal (Entry := fun _ m₀ e le m => Entered ge m₀ vs empty_env e m ∧ le = le0) ?_ ?_
  · rintro args m ⟨rfl, -⟩
    obtain ⟨e, m1, ha, h⟩ := enter ge vs m empty_env hnd
    exact ⟨e, le0, m1, ⟨norepet_of_nodup hnd, norepet_of_nodup (by decide), fun x y hx hy => (by decide : ∀ x ∈ _, ∀ y ∈ _, x ≠ y) x hx y hy, ha, rfl⟩, h, rfl⟩
  rintro args m₀ ⟨rfl, hP, hp2, hS, hok, vI, hi2, hA⟩
  rw [triple_iff_wp]
  rintro e le m₁ ⟨hE1, rfl⟩
  obtain ⟨V, L0⟩ := lcl hE1 hnd
  have F : Fr O vs e m₀ m₁ V W := ⟨L0, hA.sig, hA.err, hA.ne, fun _ _ h => h⟩
  have I0 : In O vs m₀ m₁ V W m₁ := In.first F hA.er
  have hb : ((idOf 95, .Tarray tschar (zOfInt 4096) at0) : ident × type) ∈ vs := .head _
  have hx : ((idOf 166, tFid) : ident × type) ∈ vs := .tail _ (.head _)
  have gb := L0.get _ hb
  have gx := L0.get _ hx
  have vP : Mem.valid_block m₀ pb := hP.1.valid (by simp)
  have hb2 := F.var hb
  have hx2 := F.var hx
  have sP : ∀ {m}, In O vs m₀ m₁ V W m → Str m pb p := fun h => h.str F hP vP fun _ q => q.elim hp2.1 hp2.2
  have sI : ∀ {m}, In O vs m₀ m₁ V W m → IdAt m ib seen := fun h => (hS.keep L0.ent.only fun _ _ q => q).keep h.only fun _ _ q => q.elim (fun ⟨_, h, q⟩ => L0.old vI h q.symm) fun q => q.elim hi2.1 hi2.2
  have hn := fun k h => L0.none k h
  let G : List (ident × val) := [(idOf 174, .Vint (ir fd)), (idOf 134, .Vptr pb (ofs 0)), (idOf 132, .Vptr ib (ofs 0))]
  have g0 : Tmp le0 G := by
    intro x hx; simp only [G, List.mem_cons, List.not_mem_nil, or_false] at hx
    rcases hx with rfl | rfl | rfl <;> simp (config := {decide := true}) only [le0, temps_gso, temps_gss]
  have out : ∀ {m tr v}, In O vs m₀ m₁ V W m → ((bad v ∧ (O.acts tr = [] ∨ O.acts tr = [.look p none])) ∨ ∃ o, O.acts tr = [.look p (some o)] ∧ v = Val.of_bool (decide (seen ≠ o))) →
      ∃ m', Mem.free_list m (blocks_of_env ge e) = some m' ∧ (watchSpec O fd pb p ib seen).post [.Vint (ir fd), .Vptr pb (ofs 0), .Vptr ib (ofs 0)] m₀ tr v m' := by
    intro m tr v I h
    obtain ⟨m3, f, t, er, o, u⟩ := I.leave F
    exact ⟨m3, f, ⟨t, er, o⟩, h⟩
  rw [fl.fn.file_watch_read.fn_body_eq, watch_body]
  apply wp_seq
  let QL : Post := ⟨fun t e' le' m' => e' = e ∧ Tmp le' G ∧ In O vs m₀ m₁ V W m' ∧ O.acts t = [], fun _ _ _ _ => False, fun _ _ _ _ => False,
    fun t v m' => (watchSpec O fd pb p ib seen).post [.Vint (ir fd), .Vptr pb (ofs 0), .Vptr ib (ofs 0)] m₀ t v m'⟩
  suffices hl : Wp xi ge fl.fn.file_watch_read (.Sloop drainB .Sskip) QL e le0 m₁ by
    refine wp_conseq ?_ ?_ ?_ ?_ hl
    case refine_2 => rintro _ _ _ _ ⟨⟩
    case refine_3 => rintro _ _ _ _ ⟨⟩
    case refine_4 => exact fun _ _ _ h => h
    rintro t e le m ⟨rfl, g, I, a⟩
    show Wp xi ge _ _ _ _ _ _
    have vS : Mem.valid_block m O.sig := Mem.valid_block_unchanged_on _ _ _ _ I.only.rest (Mem.valid_block_unchanged_on _ _ _ _ L0.ent.only.rest hA.sig)
    apply wp_seq; apply wp_seq
    refine wp_calls (hid pb p _) (hn _ (by decide)) (argsC (eval_tmp g.tail.head) rfl (args1 (eval_addr' gx) rfl)) ⟨rfl, sP I, hp2, I.room F hx (congrArg intOfZ L.fsize), L0.old vP hx, hx2, vS, I.rerr F, I.er, hA.ne⟩ ?_
    rintro t2 v m2 ⟨c2, h2⟩
    have I2 : In O vs m₀ m₁ V W m2 := ⟨I.only.trans ((Thru.only' c2.thru).mono fun _ _ q => q.elim .inr fun q => .inl ⟨_, hx, q.1⟩), c2.er, fun g hg => (c2.fds g (by rw [I.fds g hg]; exact hg)).trans (I.fds g hg)⟩
    rcases h2 with ⟨rfl, a2⟩ | ⟨o, rfl, a2, hI, hk⟩
    · refine wp_if (v := .Vint (ir (-1))) (b := true) (eval_tmp (opt_gss' _ _ _)) rfl ?_
      apply wp_seq; apply wp_skip
      refine wp_set (v := .Vint (ir (-1))) (by simp only [Exec.evalExpr]; rfl) ?_
      obtain ⟨m', f', r⟩ := out I2 (tr := t ++ (t2 ++ (E0 ++ E0) ++ E0)) (v := .Vint (ir (-1))) (.inl ⟨rfl, .inr (by simp only [O.app, O.nil, a, a2, List.append_nil, List.nil_append])⟩)
      exact wp_return_some (eval_tmp (temps_gss _ _ _)) rfl f' r
    · refine wp_if (v := .Vint (ir 0)) (b := false) (eval_tmp (opt_gss' _ _ _)) rfl ?_
      apply wp_seq
      refine wp_calls (K.same ib _ seen o) (hn _ (by decide)) (argsC (eval_tmp ((temps_gso _ _ (by decide)).trans g.tail.tail.head)) rfl (args1 (eval_addr' gx) rfl)) ⟨rfl, sI I2, hI, hok, hk⟩ ?_
      rintro t3 v m3 ⟨rfl, rfl, rfl⟩
      refine wp_set (v := Val.of_bool (!decide (seen = o))) (eval_cast (eval_un (v := Val.of_bool (decide (seen = o))) (eval_tmp (opt_gss' _ _ _)) (by cases decide (seen = o) <;> rfl)) (cast_bi _)) ?_
      obtain ⟨m', f', r⟩ := out I2 (tr := t ++ (t2 ++ (E0 ++ E0) ++ E0)) (v := Val.of_bool (!decide (seen = o))) (.inr ⟨o, by simp only [O.app, O.nil, a, a2, List.append_nil, List.nil_append], by by_cases h : seen = o <;> simp [h]⟩)
      exact wp_return_some (eval_tmp (temps_gss _ _ _)) (cast_bi _) f' r
  let I : Nat → trace → Assn := fun n t e' le' m' => e' = e ∧ n = O.left m' ∧ Tmp le' G ∧ In O vs m₀ m₁ V W m' ∧ O.acts t = []
  refine wp_loop (I := I) (J := fun n t e' le' m' => ∃ n' < n, I n' t e' le' m') ?_ ?_ (n := O.left m₁) ⟨rfl, rfl, g0, I0, O.nil⟩
  case refine_2 =>
    rintro k t e' le' m' ⟨n', hn, h⟩
    exact wp_skip ⟨n', hn, by rw [append_E0]; exact h⟩
  rintro k t e le1 m2 ⟨rfl, rfl, g1, I1, a1⟩
  apply wp_seq; apply wp_seq; apply wp_skip; apply wp_skip
  apply wp_seq; apply wp_seq
  refine wp_calls (A.events fd _) (hn _ (by decide)) (argsC (eval_tmp g1.head) rfl (argsC (eval_array gb) rfl (args1 (v := .Vlong (lr (4096 : Nat))) (by simp only [Exec.evalExpr]; rfl) rfl))) ⟨rfl, I1.room F hb rfl, hb2.1, hb2.2⟩ ?_
  rintro t2 v m3 ⟨s2, o2, a2, h2⟩
  have I2 := I1.sy' F s2 ⟨_, hb, rfl⟩ fun g _ => by rw [o2]
  refine wp_set (v := v) (eval_tmp (temps_gss _ _ _)) ?_
  have g3 := (g1.set (idOf 215) v rfl).put (idOf 145) v rfl
  show Wp xi ge _ _ _ e (PTree.set (idOf 145) v (PTree.set (idOf 215) v le1)) m3
  revert g3; generalize PTree.set (idOf 145) v (PTree.set (idOf 215) v le1) = le2; intro g3
  have ev0 : ∀ {le m}, Exec.evalExpr ge e le m (ci 0 tint) = some (.Vint (ir 0)) := by intro le m; simp only [Exec.evalExpr]
  have pos : ∀ {a : Int} {le}, PTree.get (idOf 145) le = some (.Vlong (lr a)) → -2 ^ 63 ≤ a → a < 2 ^ 63 → Exec.evalExpr ge e le m3 (.Ebinop .Ogt rW (ci 0 tint) tint) = some (Val.of_bool (decide (0 < a))) := fun g h1 h2 => eval_bin (eval_tmp g) ev0 (gt0 h1 h2)
  have neg : ∀ {a : Int} {le}, PTree.get (idOf 145) le = some (.Vlong (lr a)) → -2 ^ 63 ≤ a → a < 2 ^ 63 → Exec.evalExpr ge e le m3 (.Ebinop .Olt rW (ci 0 tint) tint) = some (Val.of_bool (decide (a < 0))) := fun g h1 h2 => eval_bin (eval_tmp g) ev0 (lt0 h1 h2)
  apply wp_seq; apply wp_seq; apply wp_skip
  rcases h2 with ⟨r, r0, r1, rfl, lf⟩ | rfl | ⟨rfl, hz, lf⟩ | ⟨rfl, z, hz, hz4⟩
  · refine wp_if (pos g3.head (by omega) (by omega)) (Exec.bool_of_bool _ _ _) ?_
    rw [decide_eq_true r0]
    exact wp_continue ⟨_, lf, rfl, rfl, g3.tail, I2, (by simp only [O.app, O.nil, a1, a2, List.append_nil])⟩
  · refine wp_if (pos g3.head (by omega) (by omega)) (Exec.bool_of_bool _ _ _) ?_
    rw [decide_eq_false (by omega)]
    apply wp_skip
    apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
    refine wp_if (neg g3.head (by omega) (by omega)) (Exec.bool_of_bool _ _ _) ?_
    rw [decide_eq_false (by omega)]
    refine wp_set (v := Val.of_bool false) ev0 ?_
    have g4 := g3.put (idOf 216) (Val.of_bool false) rfl
    refine wp_if (eval_tmp g4.head) (Exec.bool_of_bool _ _ _) (wp_skip ?_)
    apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
    refine wp_if (neg g4.tail.head (by omega) (by omega)) (Exec.bool_of_bool _ _ _) ?_
    rw [decide_eq_false (by omega)]
    refine wp_set (v := Val.of_bool false) ev0 ?_
    have g5 := g4.put (idOf 218) (Val.of_bool false) rfl
    refine wp_if (eval_tmp g5.head) (Exec.bool_of_bool _ _ _) (wp_skip ?_)
    exact wp_break ⟨rfl, g5.tail.tail.tail, I2, (by simp only [O.app, O.nil, a1, a2, List.append_nil])⟩
  all_goals
    refine wp_if (pos g3.head (by omega) (by omega)) (Exec.bool_of_bool _ _ _) ?_
    rw [decide_eq_false (by omega)]
    apply wp_skip
    apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
    refine wp_if (neg g3.head (by omega) (by omega)) (Exec.bool_of_bool _ _ _) ?_
    rw [decide_eq_true (by omega)]
    apply wp_seq
    refine wp_calls O.errno (hn _ (by decide)) (vargs := []) rfl rfl ?_
    rintro t5 v1 m6 ⟨rfl, rfl, rfl⟩
    refine wp_set (eval_cast (eval_enoIs 4 (opt_gss' _ _ _) hz) (cast_b _)) ?_
  · have g4 := (g3.set (idOf 217) (.Vptr O.err (ofs 0)) rfl).put (idOf 216) (Val.of_bool true) rfl
    refine wp_if (b := true) (eval_tmp g4.head) rfl ?_
    exact wp_continue ⟨_, lf, rfl, rfl, g4.tail.tail, I2, (by simp only [O.app, O.nil, a1, a2, List.append_nil])⟩
  · rw [hz4]
    have g4 := (g3.set (idOf 217) (.Vptr O.err (ofs 0)) rfl).put (idOf 216) (Val.of_bool false) rfl
    refine wp_if (b := false) (eval_tmp g4.head) rfl (wp_skip ?_)
    apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
    refine wp_if (neg g4.tail.head (by omega) (by omega)) (Exec.bool_of_bool _ _ _) ?_
    rw [decide_eq_true (by omega)]
    apply wp_seq
    refine wp_calls O.errno (hn _ (by decide)) (vargs := []) rfl rfl ?_
    rintro t5 v1 m6 ⟨rfl, rfl, rfl⟩
    refine wp_set (v := Val.of_bool (!Lib.Integers.Int.eq z (ir 11))) (eval_cast (eval_bin (eval_enoE (opt_gss' _ _ _) hz) (w := .Vint (ir 11)) (by simp only [Exec.evalExpr]) rfl) (cast_b _)) ?_
    have g5 := (g4.set (idOf 219) (.Vptr O.err (ofs 0)) rfl).put (idOf 218) (Val.of_bool (!Lib.Integers.Int.eq z (ir 11))) rfl
    refine wp_if (eval_tmp g5.head) (Exec.bool_of_bool _ _ _) ?_
    cases h11 : Lib.Integers.Int.eq z (ir 11) with
    | false =>
      refine wp_ret (i := ir (-1)) rfl (by simp only [Exec.evalExpr]; rfl) rfl ?_
      exact out I2 (.inl ⟨rfl, .inl (by simp only [O.app, O.nil, a1, a2, List.append_nil, List.nil_append])⟩)
    | true =>
      rw [h11] at g5
      apply wp_skip
      exact wp_break ⟨rfl, g5.tail.tail.tail, I2, (by simp only [O.app, O.nil, a1, a2, List.append_nil])⟩

/-- What `file_open` did before it gave up: no file there (`errno` ENOENT), or one that cannot be opened, or looked at, or is not a plain file. -/
def Shut (p : FPath) (l : List Act) (none_ : Prop) : Prop := (none_ ∧ l = [.look p (some none)]) ∨ (¬ none_ ∧ (l = [.openf p none] ∨ ∃ i r, l = [.openf p (some i), .fstat i r]))

/-- `file_open`: a descriptor of the file, at its start, and its identity; or -1. -/
def openSpec (O : Fs xi ge) (pb : block) (p : FPath) (xb : block) : FunSpec where
  pre args m := args = [.Vptr pb (ofs 0), .Vptr xb (ofs 0)] ∧ Str m pb p ∧ (pb ≠ O.sig ∧ pb ≠ O.err) ∧ Room m xb 0 40 ∧ xb ≠ pb ∧ (xb ≠ O.sig ∧ xb ≠ O.err) ∧ Around O m
  post _ m t v m' := Calm O (fun b i => SysW O.sig O.err b i ∨ Span xb 0 40 b i) m m' ∧
    ((bad v ∧ IdAt m' xb none ∧ ∃ z, ErrAt O.err m' z ∧ Shut p (O.acts t) (Lib.Integers.Int.eq z (ir 2) = true)) ∨
      ∃ fd i x, v = .Vint (ir (fd : Nat)) ∧ fd < 2 ^ 31 ∧ O.open_ m fd = none ∧ O.open_ m' fd = some (i, 0) ∧ O.acts t = [.openf p (some i), .fstat i (some x)] ∧ IdAt m' xb (some x) ∧ FidOk x)

abbrev isReg : expr := .Ebinop .Oeq (.Ebinop .Oand (.Efield (.Evar (idOf 131) tSt) (idOf 14) tuint) (ci 61440 tint) tuint) (ci 32768 tint) tint
kernel_rfl open_body : fl.body.file_open = .Ssequence (memsetS 132 (.Esizeof tFid tulong)) (.Ssequence
  (.Ssequence (skip1 (.Scall (some (idOf 215)) (.Evar (idOf 104) (vfun [tptr tschar, tint] tint)) [tmp 134 (tptr tschar), .Ebinop .Oor (ci 0 tint) (ci 524288 tint) tint])) (.Sset (idOf 136) (tmp 215 tint)))
  (.Ssequence (skip1 (.Sifthenelse (.Ebinop .Olt (tmp 136 tint) (ci 0 tint) tint) (skip1 (.Sreturn (some neg1))) .Sskip))
  (.Ssequence (skip1 (.Sset (idOf 86) (ci 22 tint)))
  (.Ssequence (.Ssequence (skip1 (.Scall (some (idOf 217)) (.Evar (idOf 115) (tfun [tint, tptr tSt] tint)) [tmp 136 tint, stA]))
    (.Sifthenelse (tmp 217 tint) (errG 86 216) (skip1 (.Sifthenelse isReg (.Ssequence identC (skip1 (.Sreturn (some (tmp 136 tint))))) .Sskip))))
  (.Ssequence (closeS 136) (.Ssequence (errP 86 218) (skip1 (.Sreturn (some neg1)))))))))

/-- `errno = x;`, and that it is. -/
theorem wp_errP' {O : Fs xi ge} {x t : Nat} {z : Lib.Integers.int} (hn : PTree.get (idOf 103) e = none) (hne : O.err ≠ O.sig) (hr : Room m O.err 0 4) (hx : PTree.get (idOf x) le = some (.Vint z)) (hxt : idOf x ≠ idOf t)
    (hq : ∀ m', Sy O m m' → O.open_ m' = O.open_ m → ErrAt O.err m' z → Q.normal E0 e (PTree.set (idOf t) (.Vptr O.err (ofs 0)) le) m') : Wp xi ge f (errP x t) Q e le m := by
  apply wp_seq
  refine wp_calls O.errno hn (vargs := []) rfl rfl ?_
  rintro t1 v1 m1 ⟨rfl, rfl, rfl⟩
  have g : PTree.get (idOf t) (PTree.set (idOf t) (.Vptr O.err (ofs 0)) le) = some (.Vptr O.err (ofs 0)) := temps_gss _ _ _
  obtain ⟨m', hs, hW, hl, -⟩ := store_ok (o := 0) .Mint32 (.Vint z) (n := 4) rfl hr rfl
  refine wp_assign (loc := O.err) (ofs := ofs 0) (bf := .Full) (v := .Vint z) (v2 := .Vint z) (m' := m') ?_ (eval_tmp ((temps_gso _ _ hxt).trans hx)) rfl ?_
    (hq m' ⟨hW.mono fun _ _ h => .inr h.1, fun _ => ⟨z, hl⟩⟩ (O.keep' hW fun _ h => hne h.1.symm) hl)
  · show Exec.evalLvalue ge e (PTree.set (idOf t) (.Vptr O.err (ofs 0)) le) _ _ = _
    simp only [Exec.evalLvalue, Exec.evalExpr, g]
  · simp only [Exec.assignLoc, typeof, show access_mode tint = .By_value .Mint32 from rfl]; exact hs

abbrev quitS : statement := .Ssequence (closeS 136) (.Ssequence (errP 86 218) (skip1 (.Sreturn (some neg1))))

theorem fileOpen_ok (O : Fs xi ge) (K : Ask O) (A : AskW O) (L : SLayout ge) (L2 : SLayout2 ge) (hi : ∀ sb ib x, Calls xi ge (idOf 133) [tptr tSt, tptr tFid] .Tvoid (identSpec sb ib x)) (pb : block) (p : FPath) (xb : block) :
    Satisfies xi ge (.Internal fl.fn.file_open) (openSpec O pb p xb) := by
  let le0 := PTree.set (idOf 132) (.Vptr xb (ofs 0)) (PTree.set (idOf 134) (.Vptr pb (ofs 0)) (create_undef_temps fl.fn.file_open.fn_temps))
  let vs := fl.fn.file_open.fn_vars
  let W : block → Z → Prop := fun b i => SysW O.sig O.err b i ∨ Span xb 0 40 b i
  have hnd : (vs.map Prod.fst).Nodup := by decide
  refine satisfies_internal (Entry := fun _ m₀ e le m => Entered ge m₀ vs empty_env e m ∧ le = le0) ?_ ?_
  · rintro args m ⟨rfl, -⟩
    obtain ⟨e, m1, ha, h⟩ := enter ge vs m empty_env hnd
    exact ⟨e, le0, m1, ⟨norepet_of_nodup hnd, norepet_of_nodup (by decide), fun x y hx hy => (by decide : ∀ x ∈ _, ∀ y ∈ _, x ≠ y) x hx y hy, ha, rfl⟩, h, rfl⟩
  rintro args m₀ ⟨rfl, hP, hp2, hR, hxp, hx2, hA⟩
  rw [triple_iff_wp]
  rintro e le m₁ ⟨hE1, rfl⟩
  obtain ⟨V, L0⟩ := lcl hE1 hnd
  have F : Fr O vs e m₀ m₁ V W := ⟨L0, hA.sig, hA.err, hA.ne, fun _ _ h => .inl h⟩
  have I0 : In O vs m₀ m₁ V W m₁ := In.first F hA.er
  have hv : ((idOf 131, tSt) : ident × type) ∈ vs := .head _
  have gl := L0.get _ hv
  have vP : Mem.valid_block m₀ pb := hP.1.valid (by simp)
  have vX : Mem.valid_block m₀ xb := valid_room hR (by omega)
  have hl2 := F.var hv
  have sP : ∀ {m}, In O vs m₀ m₁ V W m → Str m pb p := fun h => h.str F hP vP fun _ q => q.elim (fun q => q.elim hp2.1 hp2.2) fun q => hxp q.1.symm
  have rX : ∀ {m}, In O vs m₀ m₁ V W m → Room m xb 0 40 := fun h => (hR.keep L0.ent.only).keep h.only
  have hW : ∀ i, Within 0 40 i → W xb i := fun i h => .inr ⟨rfl, h⟩
  have hn := fun k h => L0.none k h
  have o0 : O.open_ m₁ = O.open_ m₀ := O.keep' L0.ent.only fun _ h => h
  let G : List (ident × val) := [(idOf 132, .Vptr xb (ofs 0)), (idOf 134, .Vptr pb (ofs 0))]
  have g0 : Tmp le0 G := by
    intro x hx; simp only [G, List.mem_cons, List.not_mem_nil, or_false] at hx
    rcases hx with rfl | rfl <;> simp (config := {decide := true}) only [le0, temps_gso, temps_gss]
  -- the end
  have out : ∀ {m tr v}, In O vs m₀ m₁ V W m → ((bad v ∧ IdAt m xb none ∧ ∃ z, ErrAt O.err m z ∧ Shut p (O.acts tr) (Lib.Integers.Int.eq z (ir 2) = true)) ∨
      ∃ fd i x, v = .Vint (ir (fd : Nat)) ∧ fd < 2 ^ 31 ∧ O.open_ m₀ fd = none ∧ O.open_ m fd = some (i, 0) ∧ O.acts tr = [.openf p (some i), .fstat i (some x)] ∧ IdAt m xb (some x) ∧ FidOk x) →
      ∃ m', Mem.free_list m (blocks_of_env ge e) = some m' ∧ (openSpec O pb p xb).post [.Vptr pb (ofs 0), .Vptr xb (ofs 0)] m₀ tr v m' := by
    intro m tr v I h
    obtain ⟨m3, f, t, er, o, u⟩ := I.leave F
    have k : ∀ {c o v b}, Mem.valid_block m₀ b → Mem.load c m b o = some v → Mem.load c m3 b o = some v := fun hb h => Mem.load_unchanged_on _ _ _ _ _ _ _ u (fun _ _ => hb) h
    have ho : O.open_ m3 = O.open_ m := (O.keep (Mem.unchanged_on_implies _ _ _ _ u fun b _ hb _ => by rw [hb]; exact hA.sig)).2
    refine ⟨m3, f, ⟨t, er, o⟩, h.imp (fun ⟨g, i, z, hz, s⟩ => ⟨g, k vX i, z, k F.verr hz, s⟩) fun ⟨fd, i, x, h1, h2, h3, h4, h5, h6, h7⟩ => ⟨fd, i, x, h1, h2, h3, by rw [ho]; exact h4, h5, ?_, h7⟩⟩
    exact ⟨k vX h6.1, k vX h6.2.1, k vX h6.2.2.1, k vX h6.2.2.2.1, k vX h6.2.2.2.2⟩
  rw [fl.fn.file_open.fn_body_eq, open_body]
  apply wp_seq
  refine wp_calls (A.memset xb 40 (by omega)) (hn _ (by decide)) (argsC (eval_tmp g0.head) rfl (argsC (v := .Vint (ir 0)) (by simp only [Exec.evalExpr]) rfl (args1 (eval_size L) rfl))) ⟨rfl, rX I0⟩ ?_
  rintro t1 v1 m2 ⟨rfl, w1, h1⟩
  have I1 := I0.wr F w1 (.inr hW) hx2.1 hx2.2
  have o1 : O.open_ m2 = O.open_ m₀ := (O.keep' w1 fun _ q => hx2.1 q.1.symm).trans o0
  have z1 := zero_id h1
  have xS : ∀ {b n m m'}, Sy' O b n m m' → b ≠ xb → IdAt m xb none → IdAt m' xb none := fun s hb h => h.keep s.only fun _ _ q => q.elim (fun q => q.elim hx2.1 hx2.2) fun q => hb q.1.symm
  have xS' : ∀ {m m'}, Sy O m m' → IdAt m xb none → IdAt m' xb none := fun s h => h.keep s.only fun _ _ q => q.elim hx2.1 hx2.2
  apply wp_seq; apply wp_seq
  refine wp_callsV (A.open_ pb p) (hn _ (by decide)) (argsC (eval_tmp g0.tail.head) rfl (args1 (v := .Vint (ir 524288)) (by simp only [Exec.evalExpr]; rfl) rfl)) ⟨rfl, sP I1⟩ ?_
  rintro t2 v m3 ⟨s2, h2⟩
  have o2 : ∀ g, O.open_ m₀ g ≠ none → O.open_ m3 g = O.open_ m2 g := fun g hg => h2.elim (fun h => by rw [h.2.1]) fun ⟨fd, i, _, hN, _⟩ => hN.rest g fun q => hg (by rw [q, ← o1]; exact hN.free)
  have I2 := I1.sy F s2 o2
  refine wp_set (v := v) (eval_tmp (opt_gss' _ _ _)) ?_
  have g3 := (g0.set (idOf 215) v rfl).put (idOf 136) v rfl
  show Wp xi ge _ _ _ e (PTree.set (idOf 136) v (PTree.set (idOf 215) v le0)) m3
  revert g3; generalize PTree.set (idOf 136) v (PTree.set (idOf 215) v le0) = le2; intro g3
  have ev0 : ∀ {le m}, Exec.evalExpr ge e le m (ci 0 tint) = some (.Vint (ir 0)) := by intro le m; simp only [Exec.evalExpr]
  apply wp_seq; apply wp_seq; apply wp_skip
  rcases h2 with ⟨rfl, -, z, hz, h2⟩ | ⟨fd, i, rfl, hN, a2⟩
  · refine wp_if (v := Val.of_bool true) (b := true) ((eval_bin (eval_tmp g3.head) ev0 (ltz (by omega) (by omega))).trans rfl) rfl ?_
    refine wp_ret (i := ir (-1)) rfl (by simp only [Exec.evalExpr]; rfl) rfl ?_
    refine out I2 (.inl ⟨rfl, xS' s2 z1, z, hz, ?_⟩)
    rcases h2 with ⟨rfl, a⟩ | ⟨hz2, a⟩
    · exact .inl ⟨by decide, by simp only [O.app, O.nil, a, List.append_nil, List.nil_append]⟩
    · exact .inr ⟨by rw [hz2]; nofun, .inl (by simp only [O.app, O.nil, a, List.append_nil, List.nil_append])⟩
  refine wp_if (eval_bin (eval_tmp g3.head) ev0 (ltz (by have := hN.lt; omega) (by have := hN.lt; omega))) (Exec.bool_of_bool _ _ _) ?_
  rw [decide_eq_false (by omega)]
  apply wp_skip
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_set (v := .Vint (ir 22)) (by simp only [Exec.evalExpr]) ?_
  have g4 := g3.put (idOf 86) (.Vint (ir 22)) rfl
  -- giving up with the file open
  have old : ∀ g, O.open_ m₀ g ≠ none → g ≠ fd := fun g hg q => hg (by rw [q, ← o1]; exact hN.free)
  have quit : ∀ {le' : temp_env} {m : mem} {z : Lib.Integers.int} {r : Option Fid} {tr : trace} {R : Post}, Tmp le' ((idOf 86, .Vint z) :: (idOf 136, .Vint (ir (fd : Nat))) :: G) → In O vs m₀ m₁ V W m → IdAt m xb none → O.open_ m fd = some (i, 0) →
      Lib.Integers.Int.eq z (ir 2) = false → O.acts tr = [.openf p (some i), .fstat i r] → (∀ t' v m', (openSpec O pb p xb).post [.Vptr pb (ofs 0), .Vptr xb (ofs 0)] m₀ (tr ++ t') v m' → R.ret t' v m') → Wp xi ge fl.fn.file_open quitS R e le' m := by
    intro le' m z r tr R g I hI ho hz ha hR
    apply wp_seq
    refine wp_close K (hn _ (by decide)) g.tail.head ho fun t5 m5 a5 s5 o5 => ?_
    have I5 := I.sy F s5 fun g hg => o5 g (old g hg)
    apply wp_seq
    refine wp_errP' (hn _ (by decide)) hA.ne (I5.rerr F) g.head (by decide) fun m6 s6 o6 h6 => ?_
    have I6 := I5.sy F s6 fun g _ => by rw [o6]
    refine wp_ret (i := ir (-1)) rfl (by simp only [Exec.evalExpr]; rfl) rfl ?_
    obtain ⟨m', f', r'⟩ := out I6 (tr := tr ++ (t5 ++ (E0 ++ E0))) (v := .Vint (ir (-1))) (.inl ⟨rfl, xS' s6 (xS' s5 hI), z, h6, .inr ⟨by rw [hz]; nofun, .inr ⟨i, r, by simp only [O.app, O.nil, ha, a5, List.append_nil]⟩⟩⟩)
    exact ⟨m', f', hR _ _ _ r'⟩
  have z3 := xS' s2 z1
  apply wp_seq; apply wp_seq
  refine wp_calls (A.fstat fd i 0 _) (hn _ (by decide)) (argsC (eval_tmp g4.tail.head) rfl (args1 (eval_addr' gl) rfl)) ⟨rfl, hN.is_, I2.room F hv (congrArg intOfZ L.stsize), hl2.1, hl2.2⟩ ?_
  rintro t4 v m4 ⟨s4, o4, h4⟩
  have I4 := I2.sy' F s4 ⟨_, hv, rfl⟩ fun g _ => by rw [o4]
  have z4 := xS s4 (L0.old vX hv) z3
  have f4 : O.open_ m4 fd = some (i, 0) := by rw [o4]; exact hN.is_
  have g5 := g4.set (idOf 217) v rfl
  rcases h4 with ⟨rfl, a4, z, hz, hz2⟩ | ⟨x, rfl, a4, hS, hS2⟩
  · refine wp_if (v := .Vint (ir (-1))) (b := true) (eval_tmp (opt_gss' _ _ _)) rfl ?_
    apply wp_seq
    refine wp_calls O.errno (hn _ (by decide)) (vargs := []) rfl rfl ?_
    rintro t5 v1 m6 ⟨rfl, rfl, rfl⟩
    refine wp_set (eval_enoE (opt_gss' _ _ _) hz) ?_
    refine quit (tr := t2 ++ t4) (r := none) (((g5.tail).set (idOf 216) (.Vptr O.err (ofs 0)) rfl).put (idOf 86) (.Vint z) rfl) I4 z4 f4 hz2 (by simp only [O.app, a2, a4]; rfl) fun t' v m' h => ?_
    show (openSpec O pb p xb).post [.Vptr pb (ofs 0), .Vptr xb (ofs 0)] m₀ (_ ++ _) v m'
    have q : t2 ++ t4 ++ t' = E0 ++ (t2 ++ E0 ++ (E0 ++ E0 ++ (E0 ++ E0 ++ (t4 ++ (E0 ++ E0) ++ t')))) := by flat
    rw [q] at h; exact h
  · refine wp_if (v := .Vint (ir 0)) (b := false) (eval_tmp (opt_gss' _ _ _)) rfl ?_
    obtain ⟨md, hmd⟩ := hS2.mode
    apply wp_seq; apply wp_skip
    refine wp_if (v := Val.of_bool (Lib.Integers.Int.eq (Lib.Integers.Int.and md (ir 61440)) (ir 32768))) (eval_bin (v := .Vint (Lib.Integers.Int.and md (ir 61440))) (w := .Vint (ir 32768)) (eval_bin (v := .Vint md) (w := .Vint (ir 61440)) ?_ (by simp only [Exec.evalExpr]) rfl) (by simp only [Exec.evalExpr]) rfl) (Exec.bool_of_bool _ _ _) ?_
    · exact (eval_fld (o := 0) (c := .Mint32) L2.mode rfl (eval_struct gl) rfl (by omega)).trans (by rw [Nat.zero_add]; exact hmd)
    cases Lib.Integers.Int.eq (Lib.Integers.Int.and md (ir 61440)) (ir 32768) with
    | true =>
      apply wp_seq
      refine wp_calls (hi _ xb x) (hn _ (by decide)) (argsC (eval_addr' gl) rfl (args1 (eval_tmp g5.tail.tail.head) rfl)) ⟨rfl, hS, rX I4, L0.old vX hv⟩ ?_
      rintro t5 v m5 ⟨rfl, w5, hI5⟩
      have I5 := I4.wr F w5 (.inr hW) hx2.1 hx2.2
      refine wp_ret (i := ir (fd : Nat)) rfl (eval_tmp g5.tail.head) rfl ?_
      refine out I5 (.inr ⟨fd, i, x, rfl, hN.lt, by rw [← o1]; exact hN.free, ?_, by simp only [O.app, O.nil, a2, a4, List.append_nil, List.nil_append]; rfl, hI5, hS.ok⟩)
      rw [O.keep' w5 fun _ q => hx2.1 q.1.symm]; exact f4
    | false =>
      apply wp_skip
      refine quit (tr := t2 ++ t4) (r := some x) g5 I4 z4 f4 (by decide) (by simp only [O.app, a2, a4]; rfl) fun t' v m' h => ?_
      show (openSpec O pb p xb).post [.Vptr pb (ofs 0), .Vptr xb (ofs 0)] m₀ (_ ++ _) v m'
      have q : t2 ++ t4 ++ t' = E0 ++ (t2 ++ E0 ++ (E0 ++ E0 ++ (E0 ++ E0 ++ (t4 ++ (E0 ++ E0) ++ t')))) := by flat
      rw [q] at h; exact h

#print axioms watch_ok
#print axioms fileOpen_ok

end Homeros.Reader.Sv
