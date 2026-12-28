import HomerosProof.Vars

/-! # `journal_edit` (src/file/journal.c) -/

namespace Homeros.Reader

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

variable {xi : ExternalCalls} {ge : genv} {f : function} {Q : Post} {e : env} {le : temp_env} {m m' : mem}

abbrev appendFn {xi ge} (O : Os xi ge) : Prop := ∀ jb x vb vo ps, Calls xi ge (idOf 154) [tptr tJ, tptr tV, tint] tint (appendSpec O jb x vb vo ps)
abbrev sumsFn (xi : ExternalCalls) (ge : genv) : Prop := ∀ vb vo ps qs h, Calls xi ge (idOf 149) [tuint, tptr tV, tint] tuint (sumsSpec vb vo ps qs h)

/-- Through the freeing of the variables. -/
theorem Jown.leave {O : Os xi ge} {jb : block} {x : Jr} {m₀ m3 : mem} (h : Jown O m jb x) (hv : Mem.valid_block m₀ jb) (hm : Mem.valid_block m jb) (hu : Mem.unchanged_on (fun b _ => Mem.valid_block m₀ b) m m3) : Jown O m3 jb x :=
  ⟨fun y hy => load_keep (h.j y hy) hu fun _ => hv, fun i hi => (hu.unchanged_on_perm jb i _ _ hv hm).1 (h.room i hi), h.js, h.je⟩

theorem eval_ix' {i : ident} {b : block} {N : Z} {k : Nat} (hi : PTree.get i e = some (b, .Tarray tulong N at0)) (hk : k < 2 ^ 31) :
    Exec.evalExpr ge e le m (.Ebinop .Oadd (.Evar i (.Tarray tulong N at0)) (ci k tint) (tptr tulong)) = some (.Vptr b (ofs (0 + 8 * k))) := by
  refine eval_bin (eval_array hi) (w := .Vint (ir k)) (by simp only [Exec.evalExpr]) ?_
  rw [← ofs_mul8 0 k hk]; rfl

/-- `x[k] = n;` -/
theorem wp_put64 {i : ident} {b : block} {N : Z} {k K n : Nat} {a : expr} {w : val} (hi : PTree.get i e = some (b, .Tarray tulong N at0)) (hk : k + 1 ≤ K) (hK : K < 2 ^ 31) (hr : Room m b 0 (8 * K))
    (ha : Exec.evalExpr ge e le m a = some w) (hw : sem_cast w (typeof a) tulong m = some (.Vlong (lr n))) (hn : n < 2 ^ 64)
    (hq : ∀ m', Wrote b (0 + 8 * k) 8 m m' → Held m' b (0 + 8 * k) (Homeros.le 8 n) → Q.normal E0 e le m') : Wp xi ge f (skip1 (.Sassign (at_ (.Evar i (.Tarray tulong N at0)) (ci k tint)) a)) Q e le m := by
  obtain ⟨m', hs, hW, -, -⟩ := store_ok (o := 0 + 8 * k) .Mint64 (.Vlong (lr n)) (n := 8) rfl (fun j hj => hr j ⟨by have := hj.1; omega, by have := hj.2; omega⟩) (by show (0 + 8 * k) % 8 = 0; omega)
  exact wp_put (eval_ix' hi (by omega)) (by omega) ha hw hs (hq m' hW (Held.of_store64 hn hs))

/-- The first bytes of a record, up to its sum. -/
def recE (pos ndel : Nat) (ins : List UInt8) (st : Nat) : List UInt8 := Homeros.le 8 pos ++ (Homeros.le 8 ndel ++ (Homeros.le 8 ins.length ++ (Homeros.le 4 st ++ ins)))
def recB (pos ndel : Nat) (ins : List UInt8) (st : Nat) : List UInt8 := recE pos ndel ins st ++ Homeros.le 4 (sum0 (recE pos ndel ins st)).toNat

/-- `journal_edit`: the record behind the journal and 0; or -1, a part of it, and no base; or -1 at once without a base. -/
def editSpec (O : Os xi ge) (jb : block) (x : Jr) (ip : val) (ins : List UInt8) (pos ndel st : Nat) : FunSpec where
  pre args m := args = [.Vptr jb (ofs 0), .Vlong (lr pos), .Vlong (lr ndel), ip, .Vlong (lr ins.length), .Vint (ir st)] ∧ Jown O m jb x ∧ PcOk m ⟨ip, ins⟩ ∧ Loose (JW O jb) ⟨ip, ins⟩ ∧
    Room m O.err 0 4 ∧ Mem.valid_block m O.sig ∧ pos < 2 ^ 64 ∧ ndel < 2 ^ 64 ∧ st < 2 ^ 32 ∧ ins.length + 32 < 2 ^ 63
  post _ m t v m' := Thru (fun _ => False) (JW O jb) m m' ∧
    if x.based then
      (v = .Vint (ir 0) ∧ Put O x.fd t (recB pos ndel ins st) ∧ ∃ ms, Jown O m' jb { x with len := x.len + (recB pos ndel ins st).length, dirty := true, ms := ms }) ∨
      (v = .Vint (ir (-1)) ∧ ∃ q, Put O x.fd t q ∧ q <+: recB pos ndel ins st ∧ (q = [] ∨ q.length < (recB pos ndel ins st).length) ∧ Jown O m' jb { x with based := false })
    else v = .Vint (ir (-1)) ∧ O.ops x.fd t = [] ∧ Jown O m' jb x

abbrev eV : ident := idOf 110
abbrev stV : ident := idOf 160
abbrev sV : ident := idOf 114
abbrev vV : ident := idOf 148
abbrev arrE : expr := .Evar eV (tarray tulong 3)
abbrev noBase : statement := skip1 (.Sifthenelse (.Eunop .Onotbool (jf 16 tint) tint)
  (.Ssequence (.Ssequence (skip1 (.Scall (some (idOf 221)) (.Evar (idOf 117) (tfun [] (tptr tint))) [])) (.Sassign (.Ederef (tmp 221 (tptr tint)) tint) (ci 22 tint))) (retS neg1)) .Sskip)
abbrev editTail : statement := .Ssequence (.Ssequence (skip1 (.Scall (some (idOf 222)) (.Evar (idOf 149) (tfun [tuint, tptr tV, tint] tuint)) [ci (-2128831035) tuint, .Evar vV (tarray tV 4), ci 3 tint])) (.Sassign (.Evar sV tuint) (tmp 222 tuint)))
  (.Ssequence (skip1 (.Sset (idOf 17) (jf 17 tulong)))
    (.Ssequence (.Ssequence (skip1 (.Scall (some (idOf 223)) (.Evar (idOf 154) (tfun [tptr tJ, tptr tV, tint] tint)) [.Etempvar JJ (tptr tJ), .Evar vV (tarray tV 4), ci 4 tint]))
        (.Sifthenelse (.Eunop .Onotbool (tmp 223 tint) tint) (retS (ci 0 tint)) .Sskip))
      (.Ssequence (skip1 (.Sassign (jf 17 tulong) (tmp 17 tulong))) (.Ssequence (skip1 (.Sassign (jf 16 tint) (ci 0 tint))) (retS neg1)))))
kernel_rfl edit_body : jr.body.journal_edit = .Ssequence (skip1 (.Sassign (at_ arrE (ci 0 tint)) (tmp 36 tulong))) (.Ssequence (skip1 (.Sassign (at_ arrE (ci 1 tint)) (tmp 37 tulong)))
  (.Ssequence (skip1 (.Sassign (at_ arrE (ci 2 tint)) (tmp 38 tulong))) (.Ssequence (skip1 (.Sassign (.Evar stV tuint) (tmp 40 tuint))) (.Ssequence noBase
    (slotS vV (zOfInt 4) 0 (.Ecast arrE (tptr .Tvoid)) (.Esizeof (tarray tulong 3) tulong)
      (slotS vV (zOfInt 4) 1 (.Ecast (addr stV tuint) (tptr .Tvoid)) (ci 4 tint)
        (slotS vV (zOfInt 4) 2 (.Ecast (tmp 39 (tptr tschar)) (tptr .Tvoid)) (tmp 38 tulong)
          (slotS vV (zOfInt 4) 3 (.Ecast (addr sV tuint) (tptr .Tvoid)) (ci 4 tint) editTail)))))))) 

theorem jedit_ok (O : Os xi ge) (hl : VLayout ge) (hj : JLayout ge) (ha : appendFn O) (hs : sumsFn xi ge) (jb : block) (x : Jr) (ip : val) (ins : List UInt8) (pos ndel st : Nat) :
    Satisfies xi ge (.Internal jr.fn.journal_edit) (editSpec O jb x ip ins pos ndel st) := by
  let le0 := PTree.set (idOf 40) (.Vint (ir st)) (PTree.set (idOf 38) (.Vlong (lr ins.length)) (PTree.set (idOf 39) ip (PTree.set (idOf 37) (.Vlong (lr ndel))
    (PTree.set (idOf 36) (.Vlong (lr pos)) (PTree.set JJ (.Vptr jb (ofs 0)) (create_undef_temps jr.fn.journal_edit.fn_temps))))))
  have hnd : (jr.fn.journal_edit.fn_vars.map Prod.fst).Nodup := by decide
  refine satisfies_internal (Entry := fun _ m₀ e le m => Entered ge m₀ jr.fn.journal_edit.fn_vars empty_env e m ∧ le = le0) ?_ ?_
  · rintro args m ⟨rfl, -⟩
    obtain ⟨e, m1, ha, h⟩ := enter ge jr.fn.journal_edit.fn_vars m empty_env hnd
    exact ⟨e, le0, m1, ⟨norepet_of_nodup hnd, norepet_of_nodup (by decide), fun x y hx hy => (by decide : ∀ x ∈ _, ∀ y ∈ _, x ≠ y) x hx y hy, ha, rfl⟩, h, rfl⟩
  rintro args m₀ ⟨rfl, G, hip, hil, herr, hsig, hpos, hndel, hst, hins⟩
  rw [triple_iff_wp]
  rintro e le m₁ ⟨hE, rfl⟩
  obtain ⟨V, L⟩ := lcl hE hnd
  have iE : (eV, tarray tulong 3) ∈ jr.fn.journal_edit.fn_vars := .head _
  have iT : (stV, tuint) ∈ jr.fn.journal_edit.fn_vars := .tail _ (.head _)
  have iS : (sV, tuint) ∈ jr.fn.journal_edit.fn_vars := .tail _ (.tail _ (.head _))
  have iV : (vV, tarray tV 4) ∈ jr.fn.journal_edit.fn_vars := .tail _ (.tail _ (.tail _ (.head _)))
  have vj : Mem.valid_block m₀ jb := valid_room G.room (by omega)
  have ve : Mem.valid_block m₀ O.err := valid_room herr (by omega)
  let W := Loc jr.fn.journal_edit.fn_vars V (JW O jb)
  have toW : ∀ {x o n b i}, x ∈ jr.fn.journal_edit.fn_vars → Span (V x.1) o n b i → W b i := fun hx h => .inl ⟨_, hx, h.1⟩
  have ne : ∀ {x y}, x ∈ jr.fn.journal_edit.fn_vars → y ∈ jr.fn.journal_edit.fn_vars → x.1 ≠ y.1 → V x.1 ≠ V y.1 := fun hx hy h h' => h (L.inj _ hx _ hy h')
  have g0 : PTree.get JJ le0 = some (.Vptr jb (ofs 0)) := by simp (config := {decide := true}) only [le0, temps_gso, temps_gss]
  have ej : ∀ {le1 m1}, PTree.get JJ le1 = some (.Vptr jb (ofs 0)) → Exec.evalExpr ge e le1 m1 jE = some (.Vptr jb (ofs 0)) := fun h => by simp only [Exec.evalExpr, h]; rfl
  have G1 : Jown O m₁ jb x := ⟨G.j.keep hE.only fun _ _ h => h, G.room.keep hE.only, G.js, G.je⟩
  -- the journal after a write in a variable
  have Gv : ∀ {m m' y o n}, y ∈ jr.fn.journal_edit.fn_vars → Jown O m jb x → Wrote (V y.1) o n m m' → Jown O m' jb x := fun hy h w =>
    ⟨h.j.keep w fun _ _ hs => L.old vj hy hs.1.symm, h.room.keep w, h.js, h.je⟩
  have hsz : intOfZ (sizeof ge.genv_cenv (tarray tV 4)) = 64 := by
    show intOfZ (ZArith.BinInt.Z.mul (sizeof ge.genv_cenv tV) _) = 64
    rw [hl.size]; rfl
  rw [jr.fn.journal_edit.fn_body_eq, edit_body]
  apply wp_seq
  refine wp_put64 (k := 0) (K := 3) (n := pos) (w := .Vlong (lr pos)) (L.get _ iE) (by omega) (by omega) (L.room (Only.refl W _) iE rfl) (eval_tmp ?_) rfl hpos fun m2 w2 h2 => ?_
  · simp (config := {decide := true}) only [le0, temps_gso, temps_gss]
  apply wp_seq
  refine wp_put64 (k := 1) (K := 3) (n := ndel) (w := .Vlong (lr ndel)) (L.get _ iE) (by omega) (by omega) (L.room w2 iE rfl) (eval_tmp ?_) rfl hndel fun m3 w3 h3 => ?_
  · simp (config := {decide := true}) only [le0, temps_gso, temps_gss]
  apply wp_seq
  refine wp_put64 (k := 2) (K := 3) (n := ins.length) (w := .Vlong (lr ins.length)) (L.get _ iE) (by omega) (by omega) (L.room ((w2.mono fun _ _ => toW iE).trans (w3.mono fun _ _ => toW iE)) iE rfl) (eval_tmp ?_) rfl (by omega) fun m4 w4 h4 => ?_
  · simp (config := {decide := true}) only [le0, temps_gso, temps_gss]
  have W4 : Only W m₁ m4 := (w2.mono fun _ _ => toW iE).trans ((w3.mono fun _ _ => toW iE).trans (w4.mono fun _ _ => toW iE))
  have hE4 : Held m4 (V eV) 0 (Homeros.le 8 pos ++ (Homeros.le 8 ndel ++ Homeros.le 8 ins.length)) := by
    refine Held.append ((h2.only w3 fun i hi hs => ?_).only w4 fun i hi hs => ?_) (Held.append (h3.only w4 fun i hi hs => ?_) h4)
    all_goals (have := hi.1; have := hi.2; have := hs.2.1; have := hs.2.2; simp only [le_length] at *; omega)
  have G4 := Gv iE (Gv iE (Gv iE G1 w2) w3) w4
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_vset (n := 4) (v := .Vint (ir st)) (w := .Vint (ir st)) (L.get _ iT) rfl rfl (L.room W4 iT rfl) (eval_tmp (temps_gss _ _ _)) rfl fun m5 w5 h5 => ?_
  have W5 : Only W m₁ m5 := W4.trans (w5.mono fun _ _ => toW iT)
  have hT5 := Held.of_store32 hst h5
  have hE5 := hE4.only w5 fun _ _ hs => ne iE iT (by decide) hs.1
  have G5 := Gv iT G4 w5
  -- without a base
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_if (v := Val.of_bool (!x.based)) (b := !x.based) (eval_un ((eval_fld hj.based rfl (ej g0) rfl (by omega)).trans G5.j.based) (by cases x.based <;> rfl)) (by simp [typeof]) ?_
  cases hb : x.based with
  | false =>
    apply wp_seq; apply wp_seq
    refine wp_calls O.errno (L.none _ (by decide)) (vargs := []) rfl rfl ?_
    rintro _ _ m5' ⟨rfl, hm, rfl⟩
    obtain rfl : m5 = m5' := hm.symm
    obtain ⟨m6, hs6, w6, -, -⟩ := store_ok (o := 0) .Mint32 (.Vint (ir 22)) (n := 4) rfl ((herr.keep hE.only).keep W5) rfl
    have W6 : Only W m₁ m6 := W5.trans (w6.mono fun _ _ h => .inr (.inr (.inl h.1)))
    refine wp_assign (loc := O.err) (ofs := ofs 0) (bf := .Full) (v := .Vint (ir 22)) (v2 := .Vint (ir 22)) (m' := m6) ?_ (by simp only [Exec.evalExpr]) rfl ?_ ?_
    · simp only [Exec.evalLvalue, Exec.evalExpr, got_call]
    · show Mem.store _ _ _ (Ptrofs.unsigned _) _ = _
      rw [unsigned_ofs (by omega)]; exact hs6
    obtain ⟨m7, h1, h2', h3'⟩ := L.leave W6
    refine wp_ret (i := ir (-1)) rfl (by simp only [Exec.evalExpr]; rfl) rfl ⟨m7, h1, h3', ?_⟩
    rw [hb]
    refine ⟨rfl, by simp only [O.app, O.nil, List.append_nil], Jown.leave ⟨G5.j.keep w6 fun _ _ h => G5.je h.1, G5.room.keep w6, G5.js, G5.je⟩ vj (valid_room (G5.room.keep w6) (by omega)) h2'⟩
  | true =>
  apply wp_skip
  -- the pieces
  let p0 : Pc := ⟨.Vptr (V eV) (ofs 0), Homeros.le 8 pos ++ (Homeros.le 8 ndel ++ Homeros.le 8 ins.length)⟩
  let p1 : Pc := ⟨.Vptr (V stV) (ofs 0), Homeros.le 4 st⟩
  let p2 : Pc := ⟨ip, ins⟩
  have hv := L.get _ iV
  have rv : ∀ {m}, Only W m₁ m → Room m (V vV) 0 (16 * 4) := fun w => L.room w iV hsz
  have wv : ∀ {m m'}, Only W m₁ m → Wrote (V vV) 0 (16 * 4) m m' → Only W m₁ m' := fun w w' => w.trans (w'.mono fun _ _ => toW iV)
  refine wp_slot hl (K := 4) (p := p0) hv (Slots.nil _ _) rfl (by omega) (by omega) (rv W5) (.inl ⟨_, _, rfl⟩) (eval_cast (eval_array (L.get _ iE)) rfl) rfl (fun _ _ => ⟨by simp only [Exec.evalExpr]; rfl, rfl⟩) fun m6 w6 s6 => ?_
  have W6 := wv W5 w6
  refine wp_slot hl (K := 4) (p := p1) hv s6 rfl (by omega) (by omega) (rv W6) (.inl ⟨_, _, rfl⟩) (eval_cast (eval_addr' (L.get _ iT)) rfl) rfl (fun _ _ => ⟨by simp only [Exec.evalExpr]; rfl, rfl⟩) fun m7 w7 s7 => ?_
  have W7 := wv W6 w7
  refine wp_slot hl (K := 4) (p := p2) (w1 := ip) (w2 := .Vlong (lr ins.length)) hv s7 rfl (by omega) (by omega) (rv W7) hip.ptr (eval_cast (v := ip) (w := ip) (eval_tmp ?_) ?_) ?_ (fun _ _ => ⟨eval_tmp ?_, rfl⟩) fun m8 w8 s8 => ?_
  · simp (config := {decide := true}) only [le0, temps_gso, temps_gss]
  · exact (show sem_cast ip (tptr tschar) (tptr .Tvoid) m7 = some ip by rcases hip.ptr with ⟨b, o, h⟩ | ⟨n, h⟩ <;> (dsimp only at h; rw [h]; rfl))
  · show sem_cast ip (tptr .Tvoid) (tptr .Tvoid) m7 = some ip
    rcases hip.ptr with ⟨b, o, h⟩ | ⟨n, h⟩ <;> (dsimp only at h; rw [h]; rfl)
  · simp (config := {decide := true}) only [le0, temps_gso, temps_gss]
  have W8 := wv W7 w8
  let sm := sum0 (recE pos ndel ins st)
  let p3 : Pc := ⟨.Vptr (V sV) (ofs 0), Homeros.le 4 sm.toNat⟩
  refine wp_slot hl (K := 4) (p := p3) hv s8 rfl (by omega) (by omega) (rv W8) (.inl ⟨_, _, rfl⟩) (eval_cast (eval_addr' (L.get _ iS)) rfl) rfl (fun _ _ => ⟨by simp only [Exec.evalExpr]; rfl, rfl⟩) fun m9 w9 s9 => ?_
  have W9 := wv W8 w9
  have w59 : Only (Span (V vV) 0 (16 * 4)) m5 m9 := w6.trans (w7.trans (w8.trans w9))
  have hE9 : Held m9 (V eV) 0 p0.s := hE5.only w59 fun _ _ hs => ne iE iV (by decide) hs.1
  have hT9 : Held m9 (V stV) 0 p1.s := hT5.only w59 fun _ _ hs => ne iT iV (by decide) hs.1
  have G9 := Gv iV G5 w59
  have old : ∀ {m}, Only W m₁ m → PcOk m p2 := fun {m} w => ⟨hip.ptr, hip.short, by
    by_cases hz : ins = []
    · exact .inl hz
    · obtain ⟨b, o, h1, h2, h3⟩ := hip.at_.resolve_left hz
      exact .inr ⟨b, o, h1, L.held w h2 (h2.valid (List.length_pos_iff.2 hz)) fun i hi => hil b o h1 h3 i hi, h3⟩⟩
  have ok0 : ∀ {m}, Held m (V eV) 0 p0.s → PcOk m p0 := fun h => ⟨.inl ⟨_, _, rfl⟩, by simp only [p0, List.length_append, le_length]; omega, .inr ⟨_, _, rfl, h, by simp only [p0, List.length_append, le_length]; omega⟩⟩
  have ok1 : ∀ {m}, Held m (V stV) 0 p1.s → PcOk m p1 := fun h => ⟨.inl ⟨_, _, rfl⟩, by simp only [p1, le_length]; omega, .inr ⟨_, _, rfl, h, by simp only [p1, le_length]; omega⟩⟩
  have cat3 : cat [p0, p1, p2] = recE pos ndel ins st := by simp [cat, p0, p1, p2, recE]
  have cat4 : cat [p0, p1, p2, p3] = recB pos ndel ins st := by simp [cat, p0, p1, p2, p3, recB, recE, sm]
  have s3 : Slots m9 (V vV) [p0, p1, p2] := fun i hi => by
    have h := s9 i (by simp at hi ⊢; omega)
    rwa [show ([] ++ [p0] ++ [p1] ++ [p2] ++ [p3])[i]'(by simp at hi ⊢; omega) = [p0, p1, p2][i] from List.getElem_append_left (as := [p0, p1, p2]) (bs := [p3]) hi] at h
  have ok3 : ∀ {m}, Only W m₁ m → Held m (V eV) 0 p0.s → Held m (V stV) 0 p1.s → ∀ p ∈ [p0, p1, p2], PcOk m p := fun w h1 h2 p hp => by
    simp only [List.mem_cons, List.not_mem_nil, or_false] at hp
    rcases hp with rfl | rfl | rfl
    · exact ok0 h1
    · exact ok1 h2
    · exact old w
  -- the sum
  apply wp_seq; apply wp_seq
  refine wp_calls (hs (V vV) 0 [p0, p1, p2] [] 2166136261#32) (L.none _ (by decide)) (vargs := [.Vint (Hash.ofBV 2166136261#32), .Vptr (V vV) (ofs 0), .Vint (ir 3)])
    (argsC (v := .Vint (ir (-2128831035))) (by simp only [Exec.evalExpr]) ((rfl : _ = some (Common.Values.val.Vint (ir (-2128831035)))).trans (by rw [show ir (-2128831035) = Hash.ofBV 2166136261#32 from by decide +kernel])) (argsC (eval_array hv) rfl (args1 (v := .Vint (ir 3)) (by simp only [Exec.evalExpr]) rfl)))
    ⟨rfl, by rw [List.append_nil]; exact s3.vec (ok3 W9 hE9 hT9) (show 3 < 2 ^ 31 by decide)⟩ ?_
  rintro _ _ m9' ⟨rfl, hm, rfl⟩
  obtain rfl : m9 = m9' := hm.symm
  rw [cat3]
  refine wp_vset (n := 4) (v := .Vint (Hash.ofBV sm)) (L.get _ iS) rfl rfl (L.room W9 iS rfl) (eval_tmp (got_call _ _ _)) rfl fun m10 w10 h10 => ?_
  have W10 : Only W m₁ m10 := W9.trans (w10.mono fun _ _ => toW iS)
  have hS10 : Held m10 (V sV) 0 p3.s := Held.of_store32 sm.isLt h10
  have hE10 := hE9.only w10 fun _ _ hs => ne iE iS (by decide) hs.1
  have hT10 := hT9.only w10 fun _ _ hs => ne iT iS (by decide) hs.1
  have G10 := Gv iS G9 w10
  have s10 := s9.keep w10 fun _ _ hs => ne iV iS (by decide) hs.1
  have g1 : PTree.get JJ (set_opttemp (some (idOf 222)) (.Vint (Hash.ofBV sm)) le0) = some (.Vptr jb (ofs 0)) := (temps_gso _ _ (by decide)).trans g0
  show Wp xi ge _ _ _ e (set_opttemp (some (idOf 222)) (Common.Values.val.Vint (Hash.ofBV sm)) le0) m10
  revert g1; generalize set_opttemp (some (idOf 222)) (Common.Values.val.Vint (Hash.ofBV sm)) le0 = le1; intro g1
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_set (v := .Vlong (lr x.len)) ((eval_fld hj.len rfl (ej g1) rfl (by omega)).trans G10.j.len) ?_
  have g2 : PTree.get JJ (PTree.set (idOf 17) (.Vlong (lr x.len)) le1) = some (.Vptr jb (ofs 0)) := (temps_gso _ _ (by decide)).trans g1
  have n2 : PTree.get (idOf 17) (PTree.set (idOf 17) (.Vlong (lr x.len)) le1) = some (.Vlong (lr x.len)) := temps_gss _ _ _
  show Wp xi ge _ _ _ e (PTree.set (idOf 17) (Common.Values.val.Vlong (lr x.len)) le1) m10
  revert g2 n2; generalize PTree.set (idOf 17) (Common.Values.val.Vlong (lr x.len)) le1 = le2; intro g2 n2
  -- the record
  apply wp_seq; apply wp_seq
  have given : Given O m10 jb x (V vV) 0 [p0, p1, p2, p3] := by
    refine ⟨G10.j, G10.room, s10.vec ?_ (show 4 < 2 ^ 31 by decide), rv W10, rfl, ?_, G10.js, G10.je, fun h => L.old vj iV h.symm, L.old hsig iV, L.old ve iV, ?_⟩
    · intro p hp
      rcases List.mem_append.1 (show p ∈ [p0, p1, p2] ++ [p3] from hp) with hp | hp
      · exact ok3 W10 hE10 hT10 p hp
      · rw [List.mem_singleton.1 hp]
        exact ⟨.inl ⟨_, _, rfl⟩, by simp only [p3, le_length]; omega, .inr ⟨_, _, rfl, hS10, by simp only [p3, le_length]; omega⟩⟩
    · have loc : ∀ {y s}, y ∈ jr.fn.journal_edit.fn_vars → y.1 ≠ vV → Loose (AW O jb (V vV) 0 4) ⟨.Vptr (V y.1) (ofs 0), s⟩ := fun hy hn b o h _ i _ hh => by
        simp only [Common.Values.val.Vptr.injEq] at h
        obtain ⟨rfl, -⟩ := h
        exact hh.elim (L.old hsig hy) fun hh => hh.elim (L.old ve hy) fun hh => hh.elim (fun hh => ne hy iV hn hh.1) fun hh => L.old vj hy hh.1
      intro p hp
      simp only [List.mem_cons, List.not_mem_nil, or_false] at hp
      rcases hp with rfl | rfl | rfl | rfl
      · exact loc iE (by decide)
      · exact loc iT (by decide)
      · intro b o h1 h2 i hi hh
        have hz : 0 < ins.length := by have := hi.1; have := hi.2; dsimp only [p2] at *; omega
        have hvb : Mem.valid_block m₀ b := by
          obtain ⟨b', o', h3, h4, -⟩ := hip.at_.resolve_left (List.length_pos_iff.1 hz)
          rw [show ip = _ from h1] at h3
          simp only [Common.Values.val.Vptr.injEq] at h3
          rw [h3.1]; exact h4.valid hz
        exact hil b o h1 h2 i hi (hh.elim .inl fun hh => .inr (hh.elim .inl fun hh => .inr (hh.elim (fun hh => absurd hh.1.symm (L.old hvb iV)) id)))
      · exact loc iS (by decide)
    · rw [cat4]; simp only [recB, recE, List.length_append, le_length]; omega
  refine wp_calls (ha jb x (V vV) 0 [p0, p1, p2, p3]) (L.none _ (by decide)) (argsC (eval_tmp g2) rfl (argsC (eval_array hv) rfl (args1 (v := .Vint (ir 4)) (by simp only [Exec.evalExpr]) rfl))) ⟨rfl, given⟩ ?_
  rintro t v m11 ⟨w11, hcase⟩
  rw [cat4] at hcase
  have W11 : Only W m₁ m11 := W10.trans (w11.mono fun b i h => h.elim (fun h => .inr (.inl h)) fun h => h.elim (fun h => .inr (.inr (.inl h))) fun h => h.elim (fun h => toW iV h) fun h => .inr (.inr (.inr h)))
  have r11 := G10.room.keep w11
  have ops : ∀ {t' s}, O.ops x.fd t' = O.ops x.fd t → Put O x.fd t s → Put O x.fd t' s := fun h ⟨ws, h1, h2⟩ => ⟨ws, h.trans h1, h2⟩
  rcases hcase with ⟨rfl, hput, ms, hJ⟩ | ⟨rfl, q, l, hput, hq1, hq2, hJ⟩
  · refine wp_if (v := Val.of_bool true) (b := true) (eval_un (eval_tmp (got_call _ _ _)) ((notI _).trans (by decide +kernel))) (by simp [typeof]) ?_
    obtain ⟨m12, h1, h2', h3'⟩ := L.leave W11
    refine wp_ret (i := ir 0) rfl (by simp only [Exec.evalExpr]) rfl ⟨m12, h1, h3', ?_⟩
    rw [ite_eq_left hb]
    refine .inl ⟨rfl, ?_, ms, Jown.leave ⟨hJ, r11, G.js, G.je⟩ vj (valid_room r11 (by omega)) h2'⟩
    exact ops (by simp only [O.app, O.nil, List.append_nil, List.nil_append]) hput
  · refine wp_if (v := Val.of_bool false) (b := false) (eval_un (eval_tmp (got_call _ _ _)) ((notI _).trans (by decide +kernel))) (by simp [typeof]) ?_
    apply wp_skip
    have G11 : Jown O m11 jb { x with len := l } := ⟨hJ, r11, G.js, G.je⟩
    have g3 : PTree.get JJ (set_opttemp (some (idOf 223)) (.Vint (ir (-1))) le2) = some (.Vptr jb (ofs 0)) := (temps_gso _ _ (by decide)).trans g2
    have n3 : PTree.get (idOf 17) (set_opttemp (some (idOf 223)) (.Vint (ir (-1))) le2) = some (.Vlong (lr x.len)) := (temps_gso _ _ (by decide)).trans n2
    apply wp_seq; apply wp_seq; apply wp_skip
    refine wp_setJ (n := 8) hj.len G11 g3 rfl rfl (by decide) (by omega) (eval_tmp n3) rfl rfl (fun _ w l => G11.j.putLen w l) fun m12 w12 G12 => ?_
    apply wp_seq; apply wp_seq; apply wp_skip
    refine wp_setJ (n := 4) hj.based G12 g3 rfl rfl (by decide) (by omega) (v := .Vint (ir 0)) (w := .Vint (ir 0)) (by simp only [Exec.evalExpr]) rfl rfl (fun _ w l => G12.j.putBased (b := false) w l) fun m13 w13 G13 => ?_
    obtain ⟨m14, h1, h2', h3'⟩ := L.leave (W11.trans ((w12.trans w13).mono fun _ _ h => .inr h))
    refine wp_ret (i := ir (-1)) rfl (by simp only [Exec.evalExpr]; rfl) rfl ⟨m14, h1, h3', ?_⟩
    rw [ite_eq_left hb]
    refine .inr ⟨rfl, q, ?_, hq1, hq2, G13.leave vj (valid_room G13.room (by omega)) h2'⟩
    exact ops (by simp only [O.app, O.nil, List.append_nil, List.nil_append]) hput

#print axioms jedit_ok

end Homeros.Reader
