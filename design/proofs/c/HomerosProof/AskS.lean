import HomerosProof.Begin

/-! # What file_save asks of the system besides, and file_move -/

namespace Homeros.Reader.Sv

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

variable {xi : ExternalCalls} {ge : genv} {f : function} {Q : Post} {e : env} {le : temp_env} {m m' m₀ m₁ : mem}

/-- `errno` reads `z`. -/
abbrev ErrAt (err : block) (m : mem) (z : Lib.Integers.int) : Prop := Mem.load .Mint32 m err (zOfInt (0 : Nat)) = some (.Vint z)

/-- The numbers of the `struct stat` at `b` that a save keeps are numbers. -/
structure StAt2 (m : mem) (b : block) : Prop where
  link : ∃ v, Mem.load .Mint64 m b (zOfInt (16 : Nat)) = some (.Vlong v)
  mode : ∃ v, Mem.load .Mint32 m b (zOfInt (24 : Nat)) = some (.Vint v)
  uid : ∃ v, Mem.load .Mint32 m b (zOfInt (28 : Nat)) = some (.Vint v)
  gid : ∃ v, Mem.load .Mint32 m b (zOfInt (32 : Nat)) = some (.Vint v)

theorem StAt2.keep {W} {b : block} (h : StAt2 m b) (w : Only W m m') (hW : ∀ i, Within 0 144 i → ¬ W b i) : StAt2 m' b := by
  have k : ∀ {c : memory_chunk} {d n : Nat} {v}, intOfZ (size_chunk c) = n → d + n ≤ 144 → Mem.load c m b (zOfInt (d : Nat)) = some v → Mem.load c m' b (zOfInt (d : Nat)) = some v := fun hn hd h =>
    w.load h hn fun i hi => hW i ⟨by have := hi.1; omega, by have := hi.2; omega⟩
  exact ⟨h.link.imp fun _ h => k (n := 8) rfl (by omega) h, h.mode.imp fun _ h => k (n := 4) rfl (by omega) h, h.uid.imp fun _ h => k (n := 4) rfl (by omega) h, h.gid.imp fun _ h => k (n := 4) rfl (by omega) h⟩

structure SLayout2 (ge : genv) : Prop where
  mode : Fld ge tSt (idOf 14) 24
  uid : Fld ge tSt (idOf 15) 28
  gid : Fld ge tSt (idOf 16) 32
  align : alignof_blockcopy ge.genv_cenv tFid = zOfInt 8

/-- stat and lstat: what the name holds.  Only ENOENT says that it holds nothing. -/
def lookSpec (O : Fs xi ge) (pb : block) (p : FPath) (sb : block) : FunSpec where
  pre args m := args = [.Vptr pb (ofs 0), .Vptr sb (ofs 0)] ∧ Str m pb p ∧ Room m sb 0 144 ∧ sb ≠ O.sig ∧ sb ≠ O.err ∧ sb ≠ pb
  post _ m t v m' := Sy' O sb 144 m m' ∧ O.open_ m' = O.open_ m ∧
    ((bad v ∧ ∃ z, ErrAt O.err m' z ∧ ((z = ir 2 ∧ O.acts t = [.look p (some none)]) ∨ (Lib.Integers.Int.eq z (ir 2) = false ∧ O.acts t = [.look p none]))) ∨
     ∃ x, good v ∧ O.acts t = [.look p (some (some x))] ∧ StAt m' sb x ∧ StAt2 m' sb)

/-- A call that asks or changes what the model does not speak of. -/
def quietSpec (O : Fs xi ge) (ok : List val → mem → Prop) (r : val → List Act → Prop) : FunSpec where
  pre := ok
  post _ m t v m' := Sy O m m' ∧ O.open_ m' = O.open_ m ∧ r v (O.acts t)

structure AskS (O : Fs xi ge) : Prop where
  stat : ∀ pb p sb, Calls xi ge (idOf 114) [tptr tschar, tptr tSt] tint (lookSpec O pb p sb)
  lstat : ∀ pb p sb, Calls xi ge (idOf 116) [tptr tschar, tptr tSt] tint (lookSpec O pb p sb)
  /-- renameat2 with RENAME_NOREPLACE (1) or RENAME_EXCHANGE (2) -/
  rename2 : ∀ (ab bb : block) (a b : FPath) (fl : Int), fl = 1 ∨ fl = 2 → Calls xi ge (idOf 107) [tint, tptr tschar, tint, tptr tschar, tuint] tint
    { pre := fun args m => args = [.Vint (ir (-100)), .Vptr ab (ofs 0), .Vint (ir (-100)), .Vptr bb (ofs 0), .Vint (ir fl)] ∧ Str m ab a ∧ Str m bb b
      post := fun _ m t v m' => Sy O m m' ∧ O.open_ m' = O.open_ m ∧ ((good v ∧ O.acts t = [if fl = 1 then .move a b else .swap a b]) ∨ (bad v ∧ O.acts t = [.fail])) }
  rename : ∀ (ab bb : block) (a b : FPath), Calls xi ge (idOf 106) [tptr tschar, tptr tschar] tint
    { pre := fun args m => args = [.Vptr ab (ofs 0), .Vptr bb (ofs 0)] ∧ Str m ab a ∧ Str m bb b
      post := fun _ m t v m' => Sy O m m' ∧ O.open_ m' = O.open_ m ∧ ((good v ∧ O.acts t = [.ren a b]) ∨ (bad v ∧ O.acts t = [.fail])) }
  /-- state.c: a new file next to `p` -/
  temp : ∀ (pb tb : block) (p : FPath), Calls xi ge (idOf 81) [tptr tschar, tptr tschar, tulong] tint
    { pre := fun args m => args = [.Vptr pb (ofs 0), .Vptr tb (ofs 0), .Vlong (lr (4128 : Nat))] ∧ Str m pb p ∧ Room m tb 0 4128 ∧ tb ≠ pb ∧ tb ≠ O.sig ∧ tb ≠ O.err
      post := fun _ m t v m' => Sy' O tb 4128 m m' ∧ ((bad v ∧ (∃ b, O.acts t = [.make b none]) ∧ O.open_ m' = O.open_ m) ∨
        ∃ (fd i : Nat) (b : FPath), v = .Vint (ir fd) ∧ New O fd i m m' ∧ O.acts t = [.make b (some i)] ∧ b ≠ p ∧ Str m' tb b) }
  chmod : ∀ (fd : Nat), Calls xi ge (idOf 117) [tint, tuint] tint (quietSpec O (fun args m => (∃ z, args = [.Vint (ir fd), .Vint z]) ∧ O.open_ m fd ≠ none) fun v l => (good v ∧ l = []) ∨ (bad v ∧ l = [.fail]))
  chown : ∀ (fd : Nat), Calls xi ge (idOf 125) [tint, tuint, tuint] tint (quietSpec O (fun args m => (∃ y z, args = [.Vint (ir fd), .Vint y, .Vint z]) ∧ O.open_ m fd ≠ none) fun v l => (good v ∧ l = []) ∨ (bad v ∧ l = [.fail]))
  euid : Calls xi ge (idOf 126) [] tuint (quietSpec O (fun args _ => args = []) fun v l => l = [] ∧ ∃ z, v = .Vint z)
  egid : Calls xi ge (idOf 127) [] tuint (quietSpec O (fun args _ => args = []) fun v l => l = [] ∧ ∃ z, v = .Vint z)
  umask : Calls xi ge (idOf 118) [tuint] tuint (quietSpec O (fun args _ => ∃ z, args = [.Vint z]) fun v l => l = [] ∧ ∃ z, v = .Vint z)
  access : ∀ (pb : block) (p : FPath), Calls xi ge (idOf 119) [tptr tschar, tint] tint (quietSpec O (fun args m => args = [.Vptr pb (ofs 0), .Vint (ir 2)] ∧ Str m pb p) fun v l => (good v ∧ l = []) ∨ (bad v ∧ l = [.fail]))

theorem opt_gss' (k : ident) (v : val) (l : temp_env) : PTree.get k (set_opttemp (some k) v l) = some v := temps_gss _ _ _

/-! ## file_move -/

/-- `t` goes to `p`, if nothing has that name. -/
def moveSpec (O : Fs xi ge) (tb pb : block) (t p : FPath) : FunSpec where
  pre args m := args = [.Vptr tb (ofs 0), .Vptr pb (ofs 0)] ∧ Str m tb t ∧ Str m pb p ∧ Mem.valid_block m O.sig ∧ Room m O.err 0 4 ∧ Er O.err m ∧ O.err ≠ O.sig ∧ (tb ≠ O.sig ∧ tb ≠ O.err) ∧ (pb ≠ O.sig ∧ pb ≠ O.err)
  post _ m tr v m' := Thru (fun _ => False) (SysW O.sig O.err) m m' ∧ (∃ z, ErrAt O.err m' z ∧
    ((good v ∧ (O.acts tr = [.move t p] ∨ O.acts tr = [.fail, .look p (some none), .ren t p])) ∨
     (bad v ∧ (O.acts tr = [.fail] ∨ (z = ir 17 ∧ ∃ x, O.acts tr = [.fail, .look p (some (some x))]) ∨ O.acts tr = [.fail, .look p none] ∨ O.acts tr = [.fail, .look p (some none), .fail])))) ∧
    ∀ g, O.open_ m g ≠ none → O.open_ m' g = O.open_ m g

/-- `target`'s promise, as file_save uses it. -/
def targetSpec (O : Fs xi ge) (pb rb : block) (p : FPath) : FunSpec where
  pre args m := args = [.Vptr pb (ofs 0), .Vptr rb (ofs 0)] ∧ Str m pb p ∧ Room m rb 0 4096 ∧ rb ≠ pb ∧ (rb ≠ O.sig ∧ rb ≠ O.err) ∧ (pb ≠ O.sig ∧ pb ≠ O.err) ∧
    Mem.valid_block m O.sig ∧ Room m O.err 0 4 ∧ Er O.err m ∧ O.err ≠ O.sig
  post _ m t v m' := Thru (fun _ => False) (fun b i => SysW O.sig O.err b i ∨ Span rb 0 4096 b i) m m' ∧ Er O.err m' ∧ (∀ g, O.open_ m g ≠ none → O.open_ m' g = O.open_ m g) ∧
    O.acts t = [] ∧ ((good v ∧ ∃ r, Str m' rb r) ∨ bad v)

abbrev at100 : expr := .Eunop .Oneg (ci 100 tint) tint
abbrev neg1 : expr := .Eunop .Oneg (ci 1 tint) tint
/-- `errno != EINVAL && errno != ENOSYS` -/
abbrev noFlag (r s Y : Nat) : statement := .Ssequence (eno r) (.Sifthenelse (.Ebinop .One (enoE r) (ci 22 tint) tint) (.Ssequence (eno s) (.Sset (idOf Y) (.Ecast (.Ebinop .One (enoE s) (ci 38 tint) tint) tbool))) (.Sset (idOf Y) (ci 0 tint)))
kernel_rfl move_body : fl.body.file_move = .Ssequence
  (.Ssequence (skip1 (.Scall (some (idOf 215)) (.Evar (idOf 107) (tfun [tint, tptr tschar, tint, tptr tschar, tuint] tint)) [at100, tmp 138 (tptr tschar), at100, tmp 139 (tptr tschar), .Ebinop .Oshl (ci 1 tint) (ci 0 tint) tint]))
    (.Sifthenelse (.Eunop .Onotbool (tmp 215 tint) tint) (retI 0) .Sskip))
  (.Ssequence (.Ssequence (noFlag 216 218 217) (.Sifthenelse (tmp 217 tint) (skip1 (.Sreturn (some neg1))) .Sskip))
  (.Ssequence (.Ssequence (skip1 (.Scall (some (idOf 222)) (.Evar (idOf 116) (tfun [tptr tschar, tptr tSt] tint)) [tmp 139 (tptr tschar), stE]))
    (.Sifthenelse (.Eunop .Onotbool (tmp 222 tint) tint) (.Ssequence (eno 219) (.Sassign (enoE 219) (ci 17 tint)))
      (.Ssequence (eno 221) (.Sifthenelse (.Ebinop .Oeq (enoE 221) (ci 2 tint) tint) (.Ssequence (skip1 (.Scall (some (idOf 220)) (.Evar (idOf 106) (tfun [tptr tschar, tptr tschar] tint)) [tmp 138 (tptr tschar), tmp 139 (tptr tschar)])) (.Sreturn (some (tmp 220 tint)))) .Sskip))))
    (skip1 (.Sreturn (some neg1)))))

theorem eval_enoE {err : block} {t : Nat} {z : Lib.Integers.int} (h : PTree.get (idOf t) le = some (.Vptr err (ofs 0))) (hz : ErrAt err m z) : Exec.evalExpr ge e le m (enoE t) = some (.Vint z) := by
  simp only [Exec.evalExpr, h]; exact hz

/-- `errno != EINVAL && errno != ENOSYS`: some answer. -/
theorem wp_noFlag {O : Fs xi ge} {r s Y : Nat} (hn : PTree.get (idOf 103) e = none) (h : Er O.err m) (hq : ∀ (b : Bool) le', (∀ k, k ≠ idOf r → k ≠ idOf s → k ≠ idOf Y → PTree.get k le' = PTree.get k le) → PTree.get (idOf Y) le' = some (Val.of_bool b) → Q.normal E0 e le' m) :
    Wp xi ge f (noFlag r s Y) Q e le m := by
  obtain ⟨z, hz⟩ := h
  apply wp_seq
  refine wp_calls O.errno hn (vargs := []) rfl rfl ?_
  rintro t1 v1 m1 ⟨rfl, rfl, rfl⟩
  refine wp_if (v := Val.of_bool (!Lib.Integers.Int.eq z (ir 22))) (eval_bin (eval_enoE (temps_gss _ _ _) hz) (w := .Vint (ir 22)) (by simp only [Exec.evalExpr]) rfl) (Exec.bool_of_bool _ _ _) ?_
  cases Lib.Integers.Int.eq z (ir 22) with
  | true => exact wp_set (v := Val.of_bool false) (by simp only [Exec.evalExpr]; rfl) (hq false _ (fun k h1 _ h3 => (temps_gso _ _ h3).trans (temps_gso _ _ h1)) (temps_gss _ _ _))
  | false =>
    apply wp_seq
    refine wp_calls O.errno hn (vargs := []) rfl rfl ?_
    rintro t1 v1 m1 ⟨rfl, rfl, rfl⟩
    exact wp_set (v := Val.of_bool (!Lib.Integers.Int.eq z (ir 38))) (eval_cast (eval_bin (eval_enoE (temps_gss _ _ _) hz) (w := .Vint (ir 38)) (by simp only [Exec.evalExpr]) rfl) (cast_b _))
      (hq _ _ (fun k h1 h2 h3 => ((temps_gso _ _ h3).trans (temps_gso _ _ h2)).trans (temps_gso _ _ h1)) (temps_gss _ _ _))

theorem move_ok (O : Fs xi ge) (A : AskS O) (L : SLayout ge) (tb pb : block) (tn p : FPath) : Satisfies xi ge (.Internal fl.fn.file_move) (moveSpec O tb pb tn p) := by
  let le0 := PTree.set (idOf 139) (.Vptr pb (ofs 0)) (PTree.set (idOf 138) (.Vptr tb (ofs 0)) (create_undef_temps fl.fn.file_move.fn_temps))
  let vs := fl.fn.file_move.fn_vars
  have hnd : (vs.map Prod.fst).Nodup := by decide
  refine satisfies_internal (Entry := fun _ m₀ e le m => Entered ge m₀ vs empty_env e m ∧ le = le0) ?_ ?_
  · rintro args m ⟨rfl, -⟩
    obtain ⟨e, m1, ha, h⟩ := enter ge vs m empty_env hnd
    exact ⟨e, le0, m1, ⟨norepet_of_nodup hnd, norepet_of_nodup (by decide), fun x y hx hy => (by decide : ∀ x ∈ _, ∀ y ∈ _, x ≠ y) x hx y hy, ha, rfl⟩, h, rfl⟩
  rintro args m₀ ⟨rfl, hT, hP, hs, hr, hE, hne, ht2, hp2⟩
  rw [triple_iff_wp]
  rintro e le m₁ ⟨hE1, rfl⟩
  obtain ⟨V, L0⟩ := lcl hE1 hnd
  have F : Fr O vs e m₀ m₁ V (SysW O.sig O.err) := ⟨L0, hs, hr, hne, fun _ _ h => h⟩
  have I0 : In O vs m₀ m₁ V (SysW O.sig O.err) m₁ := In.first F hE
  have hst : ((idOf 131, tSt) : ident × type) ∈ vs := .head _
  have vT : Mem.valid_block m₀ tb := hT.1.valid (by simp)
  have vP : Mem.valid_block m₀ pb := hP.1.valid (by simp)
  have sT : ∀ {m}, In O vs m₀ m₁ V (SysW O.sig O.err) m → Str m tb tn := fun h => h.str F hT vT fun _ q => q.elim ht2.1 ht2.2
  have sP : ∀ {m}, In O vs m₀ m₁ V (SysW O.sig O.err) m → Str m pb p := fun h => h.str F hP vP fun _ q => q.elim hp2.1 hp2.2
  have g8 : PTree.get (idOf 138) le0 = some (.Vptr tb (ofs 0)) := by simp (config := {decide := true}) only [le0, temps_gso, temps_gss]
  have g9 : PTree.get (idOf 139) le0 = some (.Vptr pb (ofs 0)) := temps_gss _ _ _
  have hn := fun k h => L0.none k h
  -- the end
  have out : ∀ {m tr v z}, In O vs m₀ m₁ V (SysW O.sig O.err) m → ErrAt O.err m z →
      ((good v ∧ (O.acts tr = [.move tn p] ∨ O.acts tr = [.fail, .look p (some none), .ren tn p])) ∨
       (bad v ∧ (O.acts tr = [.fail] ∨ (z = ir 17 ∧ ∃ x, O.acts tr = [.fail, .look p (some (some x))]) ∨ O.acts tr = [.fail, .look p none] ∨ O.acts tr = [.fail, .look p (some none), .fail]))) →
      ∃ m', Mem.free_list m (blocks_of_env ge e) = some m' ∧ (moveSpec O tb pb tn p).post [.Vptr tb (ofs 0), .Vptr pb (ofs 0)] m₀ tr v m' := by
    intro m tr v z I hz h
    obtain ⟨m3, f, t, er, o, u⟩ := I.leave F
    exact ⟨m3, f, t, ⟨z, Mem.load_unchanged_on _ _ _ _ _ _ _ u (fun _ _ => F.verr) hz, h⟩, o⟩
  rw [fl.fn.file_move.fn_body_eq, move_body]
  apply wp_seq; apply wp_seq
  refine wp_calls (A.rename2 tb pb tn p 1 (.inl rfl)) (hn _ (by decide)) (argsC (v := .Vint (ir (-100))) (by simp only [Exec.evalExpr]; rfl) rfl (argsC (eval_tmp g8) rfl (argsC (v := .Vint (ir (-100))) (by simp only [Exec.evalExpr]; rfl) rfl
    (argsC (eval_tmp g9) rfl (args1 (v := .Vint (ir 1)) (by simp only [Exec.evalExpr]; rfl) rfl))))) ⟨rfl, sT I0, sP I0⟩ ?_
  rintro t1 v m2 ⟨s1, o1, h1⟩
  have I1 := I0.sy F s1 fun g _ => by rw [o1]
  rcases h1 with ⟨rfl, a1⟩ | ⟨rfl, a1⟩
  · refine wp_if (v := .Vint (ir 1)) (b := true) (by simp only [Exec.evalExpr, opt_gss']; rfl) rfl ?_
    refine wp_retI rfl ?_
    obtain ⟨z, hz⟩ := I1.er
    exact out I1 hz (.inl ⟨rfl, .inl (by rw [show ∀ t : trace, t ++ E0 = t from append_E0]; simpa using a1)⟩)
  refine wp_if (v := .Vint (ir 0)) (b := false) (by simp only [Exec.evalExpr, opt_gss']; rfl) rfl (wp_skip ?_)
  apply wp_seq; apply wp_seq
  refine wp_noFlag (hn _ (by decide)) I1.er fun b le1 hle hb => ?_
  refine wp_if (eval_tmp hb) (Exec.bool_of_bool _ _ _) ?_
  have g8' : PTree.get (idOf 138) le1 = some (.Vptr tb (ofs 0)) := (hle _ (by decide) (by decide) (by decide)).trans ((temps_gso _ _ (by decide)).trans g8)
  have g9' : PTree.get (idOf 139) le1 = some (.Vptr pb (ofs 0)) := (hle _ (by decide) (by decide) (by decide)).trans ((temps_gso _ _ (by decide)).trans g9)
  cases b with
  | true =>
    obtain ⟨z, hz⟩ := I1.er
    refine wp_ret (i := ir (-1)) rfl (by simp only [Exec.evalExpr]; rfl) rfl ?_
    exact out I1 hz (.inr ⟨rfl, .inl (by simp only [O.app, O.nil, a1, List.append_nil])⟩)
  | false =>
  apply wp_skip
  apply wp_seq; apply wp_seq
  refine wp_calls (A.lstat pb p (V (idOf 131))) (hn _ (by decide)) (argsC (eval_tmp g9') rfl (args1 (eval_addr' (L0.get _ hst)) rfl)) ⟨rfl, sP I1, I1.room F hst (congrArg intOfZ L.stsize), (F.var hst).1, (F.var hst).2, L0.old vP hst⟩ ?_
  rintro t2 v m3 ⟨s2, o2, h2⟩
  have I2 := I1.sy' F s2 ⟨_, hst, rfl⟩ fun g _ => by rw [o2]
  rcases h2 with ⟨rfl, z, hz, h2⟩ | ⟨x, rfl, a2, -⟩
  · -- nothing seen
    refine wp_if (v := .Vint (ir 0)) (b := false) (by simp only [Exec.evalExpr, opt_gss']; rfl) rfl ?_
    apply wp_seq
    refine wp_calls O.errno (hn _ (by decide)) (vargs := []) rfl rfl ?_
    rintro t3 v m4 ⟨rfl, rfl, rfl⟩
    refine wp_if (v := Val.of_bool (Lib.Integers.Int.eq z (ir 2))) (eval_bin (eval_enoE (temps_gss _ _ _) hz) (w := .Vint (ir 2)) (by simp only [Exec.evalExpr]) rfl) (Exec.bool_of_bool _ _ _) ?_
    rcases h2 with ⟨rfl, a2⟩ | ⟨hz2, a2⟩
    · rw [show Lib.Integers.Int.eq (ir 2) (ir 2) = true from by decide]
      apply wp_seq
      refine wp_calls (A.rename tb pb tn p) (hn _ (by decide)) (argsC (eval_tmp ((temps_gso _ _ (by decide)).trans ((temps_gso _ _ (by decide)).trans g8'))) rfl (args1 (eval_tmp ((temps_gso _ _ (by decide)).trans ((temps_gso _ _ (by decide)).trans g9'))) rfl)) ⟨rfl, sT I2, sP I2⟩ ?_
      rintro t4 v m5 ⟨s4, o4, h4⟩
      have I3 := I2.sy F s4 fun g _ => by rw [o4]
      obtain ⟨z4, hz4⟩ := I3.er
      rcases h4 with ⟨rfl, a4⟩ | ⟨rfl, a4⟩
      · obtain ⟨m6, f, r⟩ := out (tr := t1 ++ (t2 ++ t4)) (v := .Vint (ir 0)) I3 hz4 (.inl ⟨rfl, .inr (by simp only [O.app, a1, a2, a4]; rfl)⟩)
        exact wp_return_some (eval_tmp (temps_gss _ _ _)) rfl f (by
          show (moveSpec O tb pb tn p).post [.Vptr tb (ofs 0), .Vptr pb (ofs 0)] m₀ ((t1 ++ E0) ++ ((E0 ++ E0) ++ (t2 ++ (E0 ++ (t4 ++ E0))))) (.Vint (ir 0)) _
          rw [show (t1 ++ E0) ++ ((E0 ++ E0) ++ (t2 ++ (E0 ++ (t4 ++ E0)))) = t1 ++ (t2 ++ t4) by flat]; exact r)
      · obtain ⟨m6, f, r⟩ := out (tr := t1 ++ (t2 ++ t4)) (v := .Vint (ir (-1))) I3 hz4 (.inr ⟨rfl, .inr (.inr (.inr (by simp only [O.app, a1, a2, a4]; rfl)))⟩)
        exact wp_return_some (eval_tmp (temps_gss _ _ _)) rfl f (by
          show (moveSpec O tb pb tn p).post [.Vptr tb (ofs 0), .Vptr pb (ofs 0)] m₀ ((t1 ++ E0) ++ ((E0 ++ E0) ++ (t2 ++ (E0 ++ (t4 ++ E0))))) (.Vint (ir (-1))) _
          rw [show (t1 ++ E0) ++ ((E0 ++ E0) ++ (t2 ++ (E0 ++ (t4 ++ E0)))) = t1 ++ (t2 ++ t4) by flat]; exact r)
    · rw [hz2]
      apply wp_skip
      refine wp_ret (i := ir (-1)) rfl (by simp only [Exec.evalExpr]; rfl) rfl ?_
      exact out I2 hz (.inr ⟨rfl, .inr (.inr (.inl (by simp only [O.app, O.nil, a1, a2, List.append_nil, List.nil_append]; rfl)))⟩)
  · -- something has the name
    refine wp_if (v := .Vint (ir 1)) (b := true) (by simp only [Exec.evalExpr, opt_gss']; rfl) rfl ?_
    apply wp_seq
    refine wp_calls O.errno (hn _ (by decide)) (vargs := []) rfl rfl ?_
    rintro t3 v m4 ⟨rfl, rfl, rfl⟩
    obtain ⟨m5, hs5, hW, hl, -⟩ := store_ok (o := 0) .Mint32 (.Vint (ir 17)) (n := 4) rfl (I2.rerr F) rfl
    have gl : PTree.get (idOf 219) (PTree.set (idOf 219) (.Vptr O.err (ofs 0)) (PTree.set (idOf 222) (.Vint (ir 0)) le1)) = some (.Vptr O.err (ofs 0)) := temps_gss _ _ _
    refine wp_assign (loc := O.err) (ofs := ofs 0) (bf := .Full) (v := .Vint (ir 17)) (v2 := .Vint (ir 17)) (m' := m5) ?_ (by simp only [Exec.evalExpr]) rfl ?_ ?_
    · show Exec.evalLvalue ge e (PTree.set (idOf 219) (.Vptr O.err (ofs 0)) (PTree.set (idOf 222) (.Vint (ir 0)) le1)) _ _ = _
      simp only [Exec.evalLvalue, Exec.evalExpr, gl]
    · simp only [Exec.assignLoc, typeof, show access_mode tint = .By_value .Mint32 from rfl]; exact hs5
    have I3 := I2.sy F ⟨hW.mono fun _ _ h => .inr h.1, fun _ => ⟨_, hl⟩⟩ fun g _ => by rw [O.keep' hW fun _ h => hne h.1.symm]
    refine wp_ret (i := ir (-1)) rfl (by simp only [Exec.evalExpr]; rfl) rfl ?_
    exact out I3 hl (.inr ⟨rfl, .inr (.inl ⟨rfl, x, by simp only [O.app, O.nil, a1, a2, List.append_nil, List.nil_append]; rfl⟩)⟩)

#print axioms move_ok

end Homeros.Reader.Sv
