import HomerosProof.Append

/-! # `journal_saved` and `journal_sync` (src/file/journal.c) -/

namespace Homeros.Reader

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

variable {xi : ExternalCalls} {ge : genv} {f : function} {Q : Post} {e : env} {le : temp_env} {m m' : mem}

/-- The other system calls: a failed cut leaves the file as it was, and so does a failed fdatasync, whose promise
about the disk is Journal.lean's `PDo`. -/
structure Sys (xi : ExternalCalls) (ge : genv) extends Os xi ge where
  trunc : ∀ fd n : Nat, Calls xi ge (idOf 128) [tint, tlong] tint
    { pre := fun args _ => args = [.Vint (ir fd), .Vlong (lr n)]
      post := fun _ m t v m' => Only (fun b _ => b = sig ∨ b = err) m m' ∧ ((v = .Vint (ir 0) ∧ ops fd t = [.cut n]) ∨ (v = .Vint (ir (-1)) ∧ ops fd t = [])) }
  fsync : ∀ fd : Nat, Calls xi ge (idOf 129) [tint] tint
    { pre := fun args _ => args = [.Vint (ir fd)]
      post := fun _ m t v m' => Only (fun b _ => b = sig ∨ b = err) m m' ∧ ∃ ok : Bool, v = .Vint (ir (if ok then 0 else -1)) ∧ ops fd t = [.sync ok] }
  /-- syncs the directory that holds the named file -/
  dirsync : ∀ (b : block) (o : Nat) (s : List UInt8), Calls xi ge (idOf 144) [tptr tschar] tint
    { pre := fun args m => args = [.Vptr b (ofs o)] ∧ Held m b o (s ++ [0]) ∧ 0 ∉ s
      post := fun _ m t v m' => Only (fun b _ => b = sig ∨ b = err) m m' ∧ (∀ fd, ops fd t = []) ∧ ∃ ok : Bool, v = .Vint (ir (if ok then 0 else -1)) }

/-- What the journal's functions may write. -/
abbrev JW (O : Os xi ge) (jb : block) (b : block) (i : Z) : Prop := b = O.sig ∨ b = O.err ∨ Span jb 0 40 b i

/-- A journal at `jb`, apart from what the system writes. -/
structure Jown (O : Os xi ge) (m : mem) (jb : block) (x : Jr) : Prop where
  j : JAt m jb x
  room : Room m jb 0 40
  js : jb ≠ O.sig
  je : jb ≠ O.err

theorem Jown.sys {O : Os xi ge} {jb x} (h : Jown O m jb x) (w : Only (fun b _ => b = O.sig ∨ b = O.err) m m') : Jown O m' jb x :=
  ⟨h.j.keep w fun _ _ h' => h'.elim h.js h.je, h.room.keep w, h.js, h.je⟩

/-- A field of the journal is set. -/
theorem wp_setJ {O : Os xi ge} {jb : block} {x x' : Jr} {i d n : Nat} {t : type} {c : memory_chunk} {a : expr} {v w : val} (hF : Fld ge tJ (idOf i) d) (O' : Jown O m jb x)
    (gJ : PTree.get JJ le = some (.Vptr jb (ofs 0))) (hc : access_mode t = .By_value c) (hn : intOfZ (size_chunk c) = n) (hal : (0 + d) % (intOfZ (align_chunk c)).toNat = 0) (hd : d + n ≤ 40)
    (ha : Exec.evalExpr ge e le m a = some w) (hw : sem_cast w (typeof a) t m = some v) (hv : Val.load_result c v = v)
    (hx : ∀ m', Wrote jb (0 + d) n m m' → Mem.load c m' jb (zOfInt (0 + d : Nat)) = some v → JAt m' jb x')
    (hq : ∀ m', Only (JW O jb) m m' → Jown O m' jb x' → Q.normal E0 e le m') : Wp xi ge f (.Sassign (jf i t) a) Q e le m := by
  refine wp_sfld hF rfl ?_ hc hn hal (fun j hj => O'.room j ⟨by have := hj.1; omega, by have := hj.2; omega⟩) (by omega) ha hw hv fun m' w l => ?_
  · simp only [Exec.evalExpr, gJ]; rfl
  · exact hq m' (w.mono fun _ _ hs => .inr (.inr ⟨hs.1, by have := hs.2.1; omega, by have := hs.2.2; omega⟩)) ⟨hx m' w l, O'.room.keep w, O'.js, O'.je⟩

theorem sysJ {O : Os xi ge} {jb : block} (h : Only (fun b _ => b = O.sig ∨ b = O.err) m m') : Only (JW O jb) m m' := h.mono fun _ _ h => h.elim .inl fun h => .inr (.inl h)

/-- An array inside a struct is where it starts. -/
theorem eval_fldA {x : expr} {tS t : type} {i : ident} {b : block} {o d : Nat} {n : Z} (hF : Fld ge tS i d) (hx : typeof x = tS) (ha : Exec.evalExpr ge e le m x = some (.Vptr b (ofs o))) :
    Exec.evalExpr ge e le m (.Efield x i (.Tarray t n noattr)) = some (.Vptr b (ofs (o + d))) := by
  simp only [Exec.evalExpr, ha, hx, hF b (ofs o), ofs_add, Exec.derefLoc]; rfl

theorem not_ok (ok : Bool) : sem_unary_operation .Onotbool (.Vint (ir (if ok then 0 else -1))) tint m = some (Val.of_bool ok) := by
  exact (notI _).trans (by cases ok <;> decide +kernel)

theorem got_call (i : ident) (v : val) (le : temp_env) : PTree.get i (set_opttemp (some i) v le) = some v := temps_gss i v le

theorem cast0 {sg} : sem_cast (.Vint (ir 0)) tint (.Tlong sg noattr) m = some (.Vlong (lr (0 : Nat))) := by
  refine (rfl : _ = some (Common.Values.val.Vlong (cast_int_long .Signed (ir 0)))).trans ?_
  rw [cast_int_long_ir (show InInt 0 by omega)]; rfl

/-! ## `journal_saved` -/

def savedSpec (O : Os xi ge) (jb : block) (x : Jr) : FunSpec where
  pre args m := args = [.Vptr jb (ofs 0)] ∧ Jown O m jb x
  post _ m t _ m' := Only (JW O jb) m m' ∧ Jown O m' jb { x with len := 0, dur := 0, based := false } ∧ (O.ops x.fd t = [.cut 0] ∨ O.ops x.fd t = [])

kernel_rfl saved_body : jr.body.journal_saved = .Ssequence (.Ssequence (skip1 (.Scall (some (idOf 224)) (.Evar (idOf 128) (tfun [tint, tlong] tint)) [jf 15 tint, ci 0 tint])) .Sskip)
  (.Ssequence (.Ssequence (.Ssequence (skip1 (.Sset (idOf 225) (.Ecast (ci 0 tint) tulong))) (.Sassign (jf 18 tulong) (tmp 225 tulong))) (.Sassign (jf 17 tulong) (tmp 225 tulong)))
    (skip1 (.Sassign (jf 16 tint) (ci 0 tint))))

theorem saved_ok (O : Sys xi ge) (hj : JLayout ge) (jb : block) (x : Jr) : Satisfies xi ge (.Internal jr.fn.journal_saved) (savedSpec O.toOs jb x) := by
  let le0 := PTree.set JJ (.Vptr jb (ofs 0)) (create_undef_temps jr.fn.journal_saved.fn_temps)
  refine satisfies_internal (Entry := fun _ m₀ e le m => e = empty_env ∧ le = le0 ∧ m = m₀) ?_ ?_
  · rintro args m ⟨rfl, -⟩
    exact ⟨empty_env, le0, m, ⟨.nil _, norepet_of_nodup (by decide), fun x y hx hy => (by decide : ∀ x ∈ _, ∀ y ∈ _, x ≠ y) x hx y hy, .nil _ _, rfl⟩, rfl, rfl, rfl⟩
  rintro args m₀ ⟨rfl, G⟩
  rw [triple_iff_wp]
  rintro e le m ⟨rfl, rfl, rfl⟩
  have g0 : PTree.get JJ le0 = some (.Vptr jb (ofs 0)) := by simp (config := {decide := true}) only [le0, temps_gss]
  have ej : ∀ {le1 m1}, PTree.get JJ le1 = some (.Vptr jb (ofs 0)) → Exec.evalExpr ge empty_env le1 m1 jE = some (.Vptr jb (ofs 0)) := fun h => by simp only [Exec.evalExpr, h]; rfl
  rw [jr.fn.journal_saved.fn_body_eq, saved_body]
  apply wp_seq; apply wp_seq
  refine wp_calls (O.trunc x.fd 0) (PTree.gempty _ _) (argsC ((eval_fld hj.fd rfl (ej g0) rfl (by omega)).trans G.j.fd) rfl (args1 (v := .Vint (ir 0)) (by simp only [Exec.evalExpr]) cast0)) rfl ?_
  rintro t v m1 ⟨w1, hops⟩
  have G1 := G.sys w1
  apply wp_skip
  apply wp_seq; apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_set (v := .Vlong (lr (0 : Nat))) (eval_cast (v := .Vint (ir 0)) (by simp only [Exec.evalExpr]) cast0) ?_
  have g1 : PTree.get JJ (PTree.set (idOf 225) (.Vlong (lr (0 : Nat))) (set_opttemp (some (idOf 224)) v le0)) = some (.Vptr jb (ofs 0)) := by
    rw [temps_gso _ _ (by decide)]; exact (temps_gso _ _ (by decide)).trans g0
  refine wp_setJ (n := 8) hj.dur G1 g1 rfl rfl (by decide) (by omega) (eval_tmp (temps_gss _ _ _)) rfl rfl (fun _ w l => G1.j.putDur (n := 0) w l) fun m2 w2 G2 => ?_
  refine wp_setJ (n := 8) hj.len G2 g1 rfl rfl (by decide) (by omega) (eval_tmp (temps_gss _ _ _)) rfl rfl (fun _ w l => G2.j.putLen (n := 0) w l) fun m3 w3 G3 => ?_
  apply wp_seq; apply wp_skip
  refine wp_setJ (n := 4) hj.based G3 g1 rfl rfl (by decide) (by omega) (v := .Vint (ir 0)) (w := .Vint (ir 0)) (by simp only [Exec.evalExpr]) rfl rfl (fun _ w l => G3.j.putBased (b := false) w l) fun m4 w4 G4 => ?_
  refine ⟨m4, free_empty _, (sysJ w1).trans (w2.trans (w3.trans w4)), G4, ?_⟩
  simp only [O.app, O.nil, List.append_nil]
  exact hops.elim (fun h => .inl h.2) fun h => .inr h.2

/-! ## `journal_sync` -/

/-- Its result is -1 when the disk refused: what may be lost is then forgotten, and the next change writes a base. -/
def syncSpec (O : Os xi ge) (jb : block) (x : Jr) (name : List UInt8) : FunSpec where
  pre args m := args = [.Vptr jb (ofs 0)] ∧ Jown O m jb x ∧ Held m jb 40 (name ++ [0]) ∧ 0 ∉ name
  post _ m t v m' := Only (JW O jb) m m' ∧
    if x.dirty then ∃ (ok dirs : Bool), v = .Vint (ir (if ok then 0 else -1)) ∧ O.ops x.fd t = [.sync ok] ∧
      Jown O m' jb (if ok then { x with dur := x.len, dirty := false, dirs := dirs } else { x with len := x.dur, based := false, dirty := false, dirs := dirs })
    else v = .Vint (ir 0) ∧ O.ops x.fd t = [] ∧ Jown O m' jb x

abbrev syncTail : statement := .Ssequence (skip1 (.Sassign (jf 19 tint) (ci 0 tint)))
      (.Ssequence (skip1 (.Sifthenelse (tmp 102 tint) (.Ssequence (skip1 (.Sassign (jf 17 tulong) (jf 18 tulong))) (.Sassign (jf 16 tint) (ci 0 tint))) (skip1 (.Sassign (jf 18 tulong) (jf 17 tulong)))))
        (retS (tmp 102 tint)))
abbrev syncRest : statement := .Ssequence (.Ssequence (skip1 (.Scall (some (idOf 224)) (.Evar (idOf 129) (tfun [tint] tint)) [jf 15 tint])) (.Sset (idOf 102) (tmp 224 tint)))
  (.Ssequence (skip1 (.Sifthenelse (.Eunop .Onotbool (jf 20 tint) tint)
      (.Ssequence (skip1 (.Scall (some (idOf 225)) (.Evar (idOf 144) (tfun [tptr tschar] tint)) [jf 22 (tarray tschar 4096)])) (.Sassign (jf 20 tint) (.Eunop .Onotbool (tmp 225 tint) tint))) .Sskip))
    syncTail)
kernel_rfl sync_body : jr.body.journal_sync = .Ssequence (skip1 (.Sifthenelse (.Eunop .Onotbool (jf 19 tint) tint) (retS (ci 0 tint)) .Sskip)) syncRest

theorem wp_syncTail {O : Os xi ge} (hj : JLayout ge) {jb : block} {y : Jr} {ok : Bool} (hf : f.fn_return = tint) (g : PTree.get JJ le = some (.Vptr jb (ofs 0)))
    (r : PTree.get (idOf 102) le = some (.Vint (ir (if ok then 0 else -1)))) (G : Jown O m jb y)
    (hq : ∀ m', Only (JW O jb) m m' → Jown O m' jb (if ok then { y with dur := y.len, dirty := false } else { y with len := y.dur, based := false, dirty := false }) →
      Q.ret E0 (.Vint (ir (if ok then 0 else -1))) m') : Wp xi ge f syncTail Q empty_env le m := by
  have ej : ∀ {m1}, Exec.evalExpr ge empty_env le m1 jE = some (.Vptr jb (ofs 0)) := by intro m1; simp only [Exec.evalExpr, g]; rfl
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_setJ (n := 4) hj.dirty G g rfl rfl (by decide) (by omega) (v := .Vint (ir 0)) (w := .Vint (ir 0)) (by simp only [Exec.evalExpr]) rfl rfl (fun _ w l => G.j.putDirty (b := false) w l) fun m1 w1 G1 => ?_
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_if (v := .Vint (ir (if ok then 0 else -1))) (b := !ok) (eval_tmp r) (by cases ok <;> exact (rfl : _ = some (!Lib.Integers.Int.eq _ Lib.Integers.Int.zero)).trans (by decide +kernel)) ?_
  cases ok with
  | false =>
    apply wp_seq; apply wp_seq; apply wp_skip
    refine wp_setJ (n := 8) hj.len G1 g rfl rfl (by decide) (by omega) ((eval_fld hj.dur rfl ej rfl (by omega)).trans G1.j.dur) rfl rfl (fun _ w l => G1.j.putLen w l) fun m2 w2 G2 => ?_
    refine wp_setJ (n := 4) hj.based G2 g rfl rfl (by decide) (by omega) (v := .Vint (ir 0)) (w := .Vint (ir 0)) (by simp only [Exec.evalExpr]) rfl rfl (fun _ w l => G2.j.putBased (b := false) w l) fun m3 w3 G3 => ?_
    exact wp_ret hf (eval_tmp r) rfl ⟨m3, free_empty _, hq m3 (w1.trans (w2.trans w3)) G3⟩
  | true =>
    apply wp_seq; apply wp_skip
    refine wp_setJ (n := 8) hj.dur G1 g rfl rfl (by decide) (by omega) ((eval_fld hj.len rfl ej rfl (by omega)).trans G1.j.len) rfl rfl (fun _ w l => G1.j.putDur w l) fun m2 w2 G2 => ?_
    exact wp_ret hf (eval_tmp r) rfl ⟨m2, free_empty _, hq m2 (w1.trans w2) G2⟩

theorem sync_ok (O : Sys xi ge) (hj : JLayout ge) (hname : Fld ge tJ (idOf 22) 40) (jb : block) (x : Jr) (name : List UInt8) :
    Satisfies xi ge (.Internal jr.fn.journal_sync) (syncSpec O.toOs jb x name) := by
  let le0 := PTree.set JJ (.Vptr jb (ofs 0)) (create_undef_temps jr.fn.journal_sync.fn_temps)
  refine satisfies_internal (Entry := fun _ m₀ e le m => e = empty_env ∧ le = le0 ∧ m = m₀) ?_ ?_
  · rintro args m ⟨rfl, -⟩
    exact ⟨empty_env, le0, m, ⟨.nil _, norepet_of_nodup (by decide), fun x y hx hy => (by decide : ∀ x ∈ _, ∀ y ∈ _, x ≠ y) x hx y hy, .nil _ _, rfl⟩, rfl, rfl, rfl⟩
  rintro args m₀ ⟨rfl, G, hheld, hz⟩
  rw [triple_iff_wp]
  rintro e le m ⟨rfl, rfl, rfl⟩
  have g0 : PTree.get JJ le0 = some (.Vptr jb (ofs 0)) := by simp (config := {decide := true}) only [le0, temps_gss]
  have ej : ∀ {le1 m1}, PTree.get JJ le1 = some (.Vptr jb (ofs 0)) → Exec.evalExpr ge empty_env le1 m1 jE = some (.Vptr jb (ofs 0)) := fun h => by simp only [Exec.evalExpr, h]; rfl
  rw [jr.fn.journal_sync.fn_body_eq, sync_body]
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_if (v := Val.of_bool (!x.dirty)) (b := !x.dirty) (eval_un ((eval_fld hj.dirty rfl (ej g0) rfl (by omega)).trans G.j.dirty) (by cases x.dirty <;> rfl)) (by simp [typeof]) ?_
  cases hd : x.dirty with
  | false =>
    refine wp_ret (i := ir 0) rfl (by simp only [Exec.evalExpr]) rfl ⟨m, free_empty _, Only.refl _ _, ?_⟩
    rw [hd]; exact ⟨rfl, O.nil _, G⟩
  | true =>
    apply wp_skip
    apply wp_seq; apply wp_seq
    refine wp_calls (O.fsync x.fd) (PTree.gempty _ _) (args1 ((eval_fld hj.fd rfl (ej g0) rfl (by omega)).trans G.j.fd) rfl) rfl ?_
    rintro t1 _ m1 ⟨w1, ok, rfl, ht1⟩
    have G1 := G.sys w1
    refine wp_set (v := .Vint (ir (if ok then 0 else -1))) (eval_tmp (got_call _ _ _)) ?_
    have g1 : PTree.get JJ (PTree.set (idOf 102) (.Vint (ir (if ok then 0 else -1))) (set_opttemp (some (idOf 224)) (.Vint (ir (if ok then 0 else -1))) le0)) = some (.Vptr jb (ofs 0)) := by
      rw [temps_gso _ _ (by decide)]; exact (temps_gso _ _ (by decide)).trans g0
    have r1 : PTree.get (idOf 102) (PTree.set (idOf 102) (.Vint (ir (if ok then 0 else -1))) (set_opttemp (some (idOf 224)) (.Vint (ir (if ok then 0 else -1))) le0)) = some (.Vint (ir (if ok then 0 else -1))) := temps_gss _ _ _
    revert g1 r1; generalize PTree.set (idOf 102) (Common.Values.val.Vint (ir (if ok then 0 else -1))) (set_opttemp (some (idOf 224)) (.Vint (ir (if ok then 0 else -1))) le0) = le1; intro g1 r1
    -- the directory, once
    apply wp_seq; apply wp_seq; apply wp_skip
    refine wp_if (v := Val.of_bool (!x.dirs)) (b := !x.dirs) (eval_un ((eval_fld hj.dirs rfl (ej g1) rfl (by omega)).trans G1.j.dirs) (by cases x.dirs <;> rfl)) (by simp [typeof]) ?_
    have fin : ∀ {t2 m2 dirs v m'}, O.ops x.fd t2 = [.sync ok] → Only (JW O.toOs jb) m m2 → Only (JW O.toOs jb) m2 m' → v = .Vint (ir (if ok then 0 else -1)) →
        Jown O.toOs m' jb (if ok then { x with dirs := dirs, dur := x.len, dirty := false } else { x with dirs := dirs, len := x.dur, based := false, dirty := false }) →
        (syncSpec O.toOs jb x name).post [] m t2 v m' := fun {t2 m2 dirs v m'} ht w w' hv G' => by
      refine ⟨w.trans w', ?_⟩
      rw [hd, ite_eq_left rfl]; exact ⟨ok, dirs, hv, ht, by cases ok <;> exact G'⟩
    cases hdi : x.dirs with
    | true =>
      apply wp_skip
      refine wp_syncTail (O := O.toOs) (y := { x with dirs := x.dirs }) hj rfl g1 r1 G1 fun m' w G' => fin (dirs := x.dirs) ?_ (sysJ w1) w rfl G'
      simp only [O.app, O.nil, ht1, List.append_nil, List.nil_append]
    | false =>
      apply wp_seq
      refine wp_calls (O.dirsync jb 40 name) (PTree.gempty _ _) (args1 (v := .Vptr jb (ofs 40)) (eval_fldA hname rfl (ej g1)) rfl) ⟨rfl, ?_, hz⟩ ?_
      · exact hheld.only w1 fun _ _ h => h.elim G.js G.je
      rintro t2 _ m2 ⟨w2, ht2, dok, rfl⟩
      have G2 := G1.sys w2
      refine wp_setJ (n := 4) hj.dirs G2 (x' := { x with dirs := dok }) ?_ rfl rfl (by decide) (by omega) (v := Val.of_bool dok) (w := Val.of_bool dok) (eval_un (eval_tmp (got_call _ _ _)) (not_ok dok)) ?_ ?_ (fun _ w l => G2.j.putDirs (b := dok) w l) fun m3 w3 G3 => ?_
      · exact (temps_gso _ _ (by decide)).trans g1
      · cases dok <;> rfl
      · cases dok <;> rfl
      refine wp_syncTail (O := O.toOs) (y := { x with dirs := dok }) hj rfl ((temps_gso _ _ (by decide)).trans g1) ((temps_gso _ _ (by decide)).trans r1) G3 fun m' w G' => fin (dirs := dok) ?_ (sysJ w1) ((sysJ w2).trans (w3.trans w)) rfl G'
      simp only [O.app, O.nil, ht1, ht2, List.append_nil, List.nil_append]

#print axioms sync_ok

#print axioms saved_ok

end Homeros.Reader
