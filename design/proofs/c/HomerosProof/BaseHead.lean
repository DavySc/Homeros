import HomerosProof.BaseIn

/-! # `replay_base`: the head of a base -/

namespace Homeros

open CompCert4Lean CompCert4Lean.Common.Values CompCert4Lean.Common.Memory CompCert4Lean.Common.AST
open CompCert4Lean.Common.Memdata CompCert4Lean.Common.Memtype
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word

/-- A byte as the C's `char`, which is signed. -/
def sval (a : UInt8) : Int := if a.toNat < 128 then a.toNat else a.toNat - 256

theorem Held.char_at {m : mem} {b : block} {o : Nat} {s : List UInt8} (h : Held m b o s) {i : Nat} (hi : i < s.length) :
    Mem.load .Mint8signed m b (zOfInt (o + i : Nat)) = some (.Vint (ir (sval s[i]))) := by
  have h1 : Held m b (o + i) [s[i]] := by
    have : s = s.take i ++ ([s[i]] ++ s.drop (i + 1)) := by simp
    rw [this] at h
    have := h.split.2.split.1
    simpa [Nat.min_eq_left (Nat.le_of_lt hi)] using this
  rw [Mem.loadbytes_load .Mint8signed m b _ _ h1 ⟨zOfInt (o + i : Nat), intOfZ_injective (by
    rw [intOfZ_mul, intOfZ_zOfInt, show intOfZ (align_chunk .Mint8signed) = 1 from rfl]; omega)⟩]
  generalize s[i] = a
  have key : ∀ n : Fin 256, bv32 (Lib.Integers.Int.sign_ext (zOfInt 8) (Lib.Integers.Int.repr
      (int_of_bytes [Lib.Integers.Byte.repr (zOfInt (n.val : Nat))]))) = bv32 (ir (if n.val < 128 then (n.val : Int) else (n.val : Int) - 256)) := by decide +kernel
  exact congrArg (fun x => some (Common.Values.val.Vint x)) (bv32_inj.1 (key ⟨a.toNat, a.toNat_lt⟩))

theorem sval_in (a : UInt8) : InInt (sval a) := by
  have := a.toNat_lt; unfold sval; split <;> exact ⟨by omega, by omega⟩

/-- A zero byte stored. -/
theorem store_zero {m : mem} {b : block} {o : Nat} (hr : Room m b o 1) :
    ∃ m', Mem.store .Mint8signed m b (zOfInt o) (.Vint (ir 0)) = some m' ∧ Wrote b o 1 m m' ∧ Held m' b o [0] := by
  obtain ⟨m', hs, hW, -, -⟩ := store_ok .Mint8signed (.Vint (ir 0)) (n := 1) rfl hr (Nat.mod_one _)
  exact ⟨m', hs, hW, Mem.loadbytes_store_same _ _ _ _ _ _ hs⟩

end Homeros

namespace Homeros.Reader

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

/-! ## The C library, assumed -/

/-- `memcmp`: 0 when the bytes are the same, and only then. -/
abbrev cmpFn (xi : ExternalCalls) (ge : genv) : Prop := ∀ ab ao bb bo x y, Calls xi ge jr.id.memcmp [tptr .Tvoid, tptr .Tvoid, tulong] tint
  { pre := fun args m => args = [.Vptr ab (ofs ao), .Vptr bb (ofs bo), .Vlong (lr x.length)] ∧ Held m ab ao x ∧ Held m bb bo y ∧ x.length = y.length
    post := fun _ m tr v m' => tr = E0 ∧ m' = m ∧ ∃ i, v = .Vint i ∧ Lib.Integers.Int.eq i Lib.Integers.Int.zero = decide (x = y) }

/-- `errno` is a place of its own. -/
abbrev errFn (xi : ExternalCalls) (ge : genv) (b : block) : Prop := Calls xi ge (idOf 121) [] (tptr tint)
  { pre := fun args _ => args = []
    post := fun _ m tr v m' => tr = E0 ∧ m' = m ∧ v = .Vptr b (ofs 0) }

def NAME : List UInt8 := [104, 111, 109, 101, 114, 111, 115]

/-- What holds all through `replay_base`. -/
structure Ctx (xi : ExternalCalls) (ge : genv) (e : env) (V : Vr → block) (O : Out) (m₁ : mem) : Prop where
  lay : Layout ge
  take : takeFn xi ge
  cmp : cmpFn xi ge
  err : errFn xi ge O.err
  inE : InEnv e V
  far : Far V O
  rooms : Rooms m₁ V O
  magic : Genv.find_symbol ge.genv_genv jr.id.MAGIC = some O.g
  magicIs : Held m₁ O.g 0 (NAME ++ [2])

section
variable {xi : ExternalCalls} {ge : genv} {f : function} {Q : Post} {e : env} {le : temp_env} {m m₁ : mem} {V : Vr → block} {O : Out} {so : Nat}
  {s : List UInt8} {k : Bool} {vs : List (Vr × List UInt8)} {ts : List (ident × val)}

/-! ## Characters -/

theorem ofs_mul1 (o k : Nat) (hk : k < 2 ^ 31) :
    Ptrofs.add (ofs o) (Ptrofs.mul (Ptrofs.repr (zOfInt 1)) (Ptrofs.of_ints (ir k))) = ofs (o + k) := by
  apply bvp_inj.1
  rw [bvp_add, bvp_mul, bvp_repr, bvp_repr, bvp_repr, bvp_of_ints, toInt_ir ⟨by omega, by omega⟩, intOfZ_zOfInt, intOfZ_zOfInt, intOfZ_zOfInt,
    ← BitVec.ofInt_mul, ← BitVec.ofInt_add]; congr 1; omega

theorem eval_ixc {b : block} {o : Nat} {p : expr} {n : Z} (hp : Exec.evalExpr ge e le m p = some (.Vptr b (ofs o))) (ht : typeof p = tptr tschar ∨ typeof p = .Tarray tschar n at0)
    (k : Nat) (hk : k < 2 ^ 31) : Exec.evalExpr ge e le m (.Ebinop .Oadd p (ci k tint) (tptr tschar)) = some (.Vptr b (ofs (o + k))) := by
  refine eval_bin (w := .Vint (ir k)) hp (by simp only [Exec.evalExpr]) ?_
  rw [← ofs_mul1 o k hk]
  rcases ht with ht | ht <;> rw [ht] <;> rfl

theorem eval_atc {b : block} {o : Nat} {p i : expr} (h : Exec.evalExpr ge e le m (.Ebinop .Oadd p i (tptr tschar)) = some (.Vptr b (ofs o))) (hf : o < 2 ^ 64) :
    Exec.evalExpr ge e le m (atc p i) = Mem.load .Mint8signed m b (zOfInt o) := by
  simp only [Exec.evalExpr] at h ⊢
  simp only [h]
  show Mem.load _ _ _ (Ptrofs.unsigned _) = _
  rw [unsigned_ofs hf]

theorem Ctx.gA (C : Ctx xi ge e V O m₁) : Exec.evalExpr ge e le m magicA = some (.Vptr O.g (ofs 0)) := by
  simp only [Exec.evalExpr, Exec.lvalOfVar, C.inE.none jr.id.MAGIC (by decide), C.magic]; rfl
theorem Ctx.mA (C : Ctx xi ge e V O m₁) : Exec.evalExpr ge e le m mA = some (.Vptr (V .m) (ofs 0)) := eval_array (C.inE.get .m)
theorem Ctx.magicAt (C : Ctx xi ge e V O m₁) (h : Only (Mine V O) m₁ m) : Held m O.g 0 (NAME ++ [2]) :=
  C.magicIs.only h fun _ _ hs => hs.elim (fun ⟨v, hv⟩ => C.far.g v hv.symm) fun hs => hs.elim (fun h => C.far.gr h.1) fun hs => hs.elim C.far.ge fun h => (C.far.x _ _ h).2.1 rfl

/-! ## Setting the arrays to zero -/

theorem wp_zeroM {rest : statement} (C : Ctx xi ge e V O m₁) (n : Nat) (hn : n < 8) (h : St m₁ V O m so s k vs) (hv : (vs.map Prod.fst).contains .m = false)
    (hz : Held m (V .m) 0 (List.replicate n 0))
    (hq : ∀ m', St m₁ V O m' so s k vs → Held m' (V .m) 0 (List.replicate (n + 1) 0) → Wp xi ge f rest Q e le m') :
    Wp xi ge f (.Ssequence (zeroM n) rest) Q e le m := by
  have hr : Room m (V .m) 0 8 := (C.rooms.v .m).keep h.only
  obtain ⟨m', hs, hW, h1⟩ := store_zero (m := m) (b := V .m) (o := 0 + n) fun i hi => hr i ⟨by have := hi.1; omega, by have := hi.2; omega⟩
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_assign (loc := V .m) (ofs := ofs (0 + n)) (bf := .Full) (v := .Vint (ir 0)) (v2 := .Vint (ir 0)) (m' := m') ?_ (by simp only [Exec.evalExpr]) rfl ?_ ?_
  · simp only [Exec.evalLvalue, eval_ixc C.mA (.inr rfl) n (by omega)]
  · show Mem.store _ _ _ (Ptrofs.unsigned _) _ = _
    rw [unsigned_ofs (by omega)]; exact hs
  · refine hq m' (h.step C.far C.inE.inj hW hv) ?_
    rw [← List.replicate_append_replicate]
    refine (hz.only hW fun i hi hs => ?_).append (by rw [List.length_replicate]; exact h1)
    have := hi.2; have := hs.2.1; simp at *; omega

theorem wp_zeroH {rest : statement} (C : Ctx xi ge e V O m₁) (n : Nat) (hn : n < 4) (h : St m₁ V O m so s k vs) (hv : (vs.map Prod.fst).contains .h = false)
    (hz : Held m (V .h) 0 (List.replicate (8 * n) 0))
    (hq : ∀ m', St m₁ V O m' so s k vs → Held m' (V .h) 0 (List.replicate (8 * (n + 1)) 0) → Wp xi ge f rest Q e le m') :
    Wp xi ge f (.Ssequence (zeroH n) rest) Q e le m := by
  have hr : Room m (V .h) 0 32 := (C.rooms.v .h).keep h.only
  obtain ⟨m', hs, hW, -, -⟩ := store_ok (m := m) (b := V .h) (o := 0 + 8 * n) .Mint64 (.Vlong (lr (0 : Nat))) (n := 8) rfl
    (fun i hi => hr i ⟨by have := hi.1; omega, by have := hi.2; omega⟩) (by show _ % 8 = 0; omega)
  apply wp_seq
  refine wp_put (eval_ix (o := 0) (k := n) (eval_array (C.inE.get .h)) (.inr rfl) (by simp only [Exec.evalExpr]) rfl (by omega)) (by omega)
    (w := .Vint (ir 0)) (by simp only [Exec.evalExpr]) rfl hs (hq m' (h.step C.far C.inE.inj hW hv) ?_)
  rw [show 8 * (n + 1) = 8 * n + 8 by omega, ← List.replicate_append_replicate]
  refine Held.append (hz.only hW fun i hi hs => ?_) (by rw [List.length_replicate, ← le_zero 8]; exact Held.of_store64 (by decide) hs)
  have := hi.2; have := hs.2.1; simp at *; omega

/-- `b = r->p`, `m` and `h` zero. -/
theorem wp_headB {rest : statement} (C : Ctx xi ge e V O m₁) (h : St m₁ V O m so s k []) (g : Tmp le ts) (hR : (R, .Vptr O.r (ofs O.ro)) ∈ ts)
    (hT : (ts.map Prod.fst).contains TB = false)
    (hq : ∀ le' m', St m₁ V O m' so s k [(.h, List.replicate 32 0), (.m, List.replicate 8 0)] → Tmp le' ((TB, .Vptr O.j (ofs so)) :: ts) → Wp xi ge f rest Q e le' m') :
    Wp xi ge f (seqs headB rest) Q e le m := by
  simp only [seqs]
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_set (h.p C.lay (g _ hR)) ?_
  have g := g.put TB (.Vptr O.j (ofs so)) hT
  revert g; generalize PTree.set TB (.Vptr O.j (ofs so)) le = le1; intro g
  refine wp_zeroM C 0 (by decide) h rfl (Held.nil _ _ _) fun m h z => ?_
  refine wp_zeroM C 1 (by decide) h rfl z fun m h z => ?_
  refine wp_zeroM C 2 (by decide) h rfl z fun m h z => ?_
  refine wp_zeroM C 3 (by decide) h rfl z fun m h z => ?_
  refine wp_zeroM C 4 (by decide) h rfl z fun m h z => ?_
  refine wp_zeroM C 5 (by decide) h rfl z fun m h z => ?_
  refine wp_zeroM C 6 (by decide) h rfl z fun m h z => ?_
  refine wp_zeroM C 7 (by decide) h rfl z fun m h z => ?_
  replace h := h.add z
  refine wp_zeroH C 0 (by decide) h rfl (Held.nil _ _ _) fun m h z => ?_
  refine wp_zeroH C 1 (by decide) h rfl z fun m h z => ?_
  refine wp_zeroH C 2 (by decide) h rfl z fun m h z => ?_
  refine wp_zeroH C 3 (by decide) h rfl z fun m h z => ?_
  exact hq le1 m (h.add z) g

/-! ## `errno`, and returning -/

theorem wp_errS {rest : statement} (C : Ctx xi ge e V O m₁) (t : Nat) (h : St m₁ V O m so s k vs) (g : Tmp le ts) (hT : (ts.map Prod.fst).contains (idOf t) = false)
    (hq : ∀ le' m', Wrote O.err 0 4 m m' → St m₁ V O m' so s k vs → Tmp le' ts → Wp xi ge f rest Q e le' m') :
    Wp xi ge f (.Ssequence (errS t) rest) Q e le m := by
  apply wp_seq; apply wp_seq
  refine wp_calls C.err (C.inE.none _ (by decide)) (vargs := []) rfl rfl ?_
  rintro _ _ _ ⟨rfl, rfl, rfl⟩
  have g' := g.set (idOf t) (.Vptr O.err (ofs 0)) hT
  have gt : PTree.get (idOf t) (PTree.set (idOf t) (.Vptr O.err (ofs 0)) le) = some (.Vptr O.err (ofs 0)) := temps_gss _ _ _
  show Wp xi ge f _ _ e (PTree.set (idOf t) (.Vptr O.err (ofs 0)) le) _
  revert g' gt; generalize PTree.set (idOf t) (.Vptr O.err (ofs 0)) le = le1; intro g' gt
  obtain ⟨m', hs, hW, -, -⟩ := store_ok (o := 0) .Mint32 (.Vint (ir 17)) (n := 4) rfl (C.rooms.err.keep h.only) rfl
  refine wp_assign (loc := O.err) (ofs := ofs 0) (bf := .Full) (v := .Vint (ir 17)) (v2 := .Vint (ir 17)) (m' := m') ?_ (by simp only [Exec.evalExpr]) rfl ?_ ?_
  · simp only [Exec.evalLvalue, Exec.evalExpr, gt]
  · show Mem.store _ _ _ (Ptrofs.unsigned _) _ = _
    rw [unsigned_ofs (by omega)]; exact hs
  · refine hq le1 m' hW ⟨h.only.trans (hW.mono fun _ _ h => .inr (.inr (.inl h.1))), ?_, fun x hx => (h.vs x hx).only hW fun _ _ hs => C.far.err _ hs.1⟩ g'
    have hr := C.far.er.symm; have hj := C.far.ej.symm
    exact ⟨hW.load h.rd.p (n := 8) rfl fun _ _ h => hr h.1, hW.load h.rd.n (n := 8) rfl fun _ _ h => hr h.1,
      hW.load h.rd.ok (n := 4) rfl fun _ _ h => hr h.1, h.rd.room.keep hW, h.rd.src.only hW fun _ _ h => hj h.1, h.rd.apart, h.rd.align, h.rd.fit, h.rd.fits⟩

/-- What it takes to return `i`. -/
def Rets (ge : genv) (e : env) (Q : Post) (i : Int) (m : mem) : Prop :=
  ∃ m', Mem.free_list m (blocks_of_env ge e) = some m' ∧ Q.ret E0 (.Vint (ir i)) m'

theorem wp_neg1 (hf : f.fn_return = tint) (h : Rets ge e Q (-1) m) : Wp xi ge f (retS neg1) Q e le m := wp_ret hf (by simp only [Exec.evalExpr]; rfl) rfl h
theorem wp_ret0 (hf : f.fn_return = tint) (h : Rets ge e Q 0 m) : Wp xi ge f (retS (ci 0 tint)) Q e le m := wp_ret hf (by simp only [Exec.evalExpr]) rfl h

theorem of_boolT (b : Bool) : sem_cast (Val.of_bool b) tint tbool m = some (Val.of_bool b) := by cases b <;> rfl
theorem castT (i : Lib.Integers.int) : sem_cast (.Vint i) tint tbool m = some (Val.of_bool (!Lib.Integers.Int.eq i Lib.Integers.Int.zero)) := by
  show some (Common.Values.val.Vint (if Lib.Integers.Int.eq i Lib.Integers.Int.zero then _ else _)) = _
  cases Lib.Integers.Int.eq i Lib.Integers.Int.zero <;> rfl
theorem notI (i : Lib.Integers.int) : sem_unary_operation .Onotbool (.Vint i) tint m = some (Val.of_bool (Lib.Integers.Int.eq i Lib.Integers.Int.zero)) := by
  show some (Val.of_bool (!!Lib.Integers.Int.eq i Lib.Integers.Int.zero)) = _
  rw [Bool.not_not]

/-- `t = memcmp(a, b, n);`, then what follows with `t`. -/
theorem wp_cmpS {rest : statement} (hcmp : cmpFn xi ge) (hnone : PTree.get jr.id.memcmp e = none) (t : Nat) {a b n : expr} {va vb vn : val} {ab bb : block} {ao bo : Nat} {x y : List UInt8}
    (ha : Exec.evalExpr ge e le m a = some va) (hac : sem_cast va (typeof a) (tptr .Tvoid) m = some (.Vptr ab (ofs ao)))
    (hb : Exec.evalExpr ge e le m b = some vb) (hbc : sem_cast vb (typeof b) (tptr .Tvoid) m = some (.Vptr bb (ofs bo)))
    (hn : Exec.evalExpr ge e le m n = some vn) (hnc : sem_cast vn (typeof n) tulong m = some (.Vlong (lr x.length)))
    (hx : Held m ab ao x) (hy : Held m bb bo y) (hl : x.length = y.length)
    (hq : ∀ i, Lib.Integers.Int.eq i Lib.Integers.Int.zero = decide (x = y) → Wp xi ge f rest Q e (PTree.set (idOf t) (.Vint i) le) m) :
    Wp xi ge f (.Ssequence (cmpS t a b n) rest) Q e le m := by
  apply wp_seq
  refine wp_calls (hcmp ab ao bb bo x y) hnone (argsC ha hac (argsC hb hbc (args1 hn hnc))) ⟨rfl, hx, hy, hl⟩ ?_
  rintro _ _ _ ⟨rfl, rfl, i, rfl, hi⟩
  exact hq i hi

/-! ## Is it a newer build's? -/

/-- `m`'s last byte, the format's number. -/
abbrev ver (mb : List UInt8) : Int := sval (mb.getD 7 0)

theorem ver_at {mb : List UInt8} (h : mb.length = 8) : mb[7] = mb.getD 7 0 := by
  rw [List.getD_eq_getElem?_getD, List.getElem?_eq_getElem (by omega)]; rfl

theorem eval_m7 (C : Ctx xi ge e V O m₁) {mb : List UInt8} (h : Held m (V .m) 0 mb) (hl : mb.length = 8) :
    Exec.evalExpr ge e le m (atc mA (ci 7 tint)) = some (.Vint (ir (ver mb))) := by
  refine (eval_atc (eval_ixc C.mA (.inr rfl) 7 (by decide)) (by decide)).trans ?_
  rw [h.char_at (by omega), ver_at hl]

theorem eval_g7 (C : Ctx xi ge e V O m₁) (h : Only (Mine V O) m₁ m) : Exec.evalExpr ge e le m (atc magicA (ci 7 tint)) = some (.Vint (ir 2)) := by
  refine (eval_atc (eval_ixc C.gA (.inr rfl) 7 (by decide)) (by decide)).trans ?_
  rw [(C.magicAt h).char_at (by decide)]; rfl

/-- `m` names a build whose journal is not ours to read. -/
def newerM (mb : List UInt8) : Bool := decide (mb.take 7 = NAME) && decide (2 < ver mb)

theorem wp_newerS {rest : statement} (C : Ctx xi ge e V O m₁) (hf : f.fn_return = tint) (h : St m₁ V O m so s k vs) {mb : List UInt8} (hm : (.m, mb) ∈ vs) (hl : mb.length = 8)
    (g : Tmp le ts) (hR : (R, .Vptr O.r (ofs O.ro)) ∈ ts) (h5 : (ts.map Prod.fst).contains (idOf 225) = false) (h6 : (ts.map Prod.fst).contains (idOf 226) = false)
    (h7 : (ts.map Prod.fst).contains (idOf 227) = false)
    (hret : k = true → newerM mb = true → Rets ge e Q (-1) m)
    (hq : ∀ le', (k = true → newerM mb = false) → Tmp le' ts → Wp xi ge f rest Q e le' m) :
    Wp xi ge f (.Ssequence newerS rest) Q e le m := by
  have hH := h.vs _ hm
  apply wp_seq; apply wp_seq; apply wp_seq
  -- the first two
  suffices H : ∀ {Q : Post}, (∀ le', Tmp le' ts → PTree.get (idOf 225) le' = some (Val.of_bool (k && decide (mb.take 7 = NAME))) → Q.normal E0 e le' m) →
      Wp xi ge f (skip1 (.Sifthenelse kE (.Ssequence (cmpS 226 mA magicA (ci 7 tint)) (.Sset (idOf 225) (.Ecast (.Eunop .Onotbool (tmp 226 tint) tint) tbool)))
        (.Sset (idOf 225) (ci 0 tint)))) Q e le m by
    refine H fun le1 g1 g5 => ?_
    refine wp_if (v := Val.of_bool (k && decide (mb.take 7 = NAME))) (b := k && decide (mb.take 7 = NAME)) (eval_tmp g5) (by simp [typeof]) ?_
    suffices H : ∀ {Q : Post}, (∀ le', Tmp le' ts → PTree.get (idOf 227) le' = some (Val.of_bool (k && newerM mb)) → Q.normal E0 e le' m) →
        Wp xi ge f (if k && decide (mb.take 7 = NAME) then skip1 (.Sset (idOf 227) (.Ecast (.Ebinop .Ogt (atc mA (ci 7 tint)) (atc magicA (ci 7 tint)) tint) tbool))
          else .Sset (idOf 227) (ci 0 tint)) Q e le1 m by
      refine H fun le2 g2 g7 => ?_
      refine wp_thenRet g7 (fun hb => wp_neg1 hf ?_) fun hb => ?_
      · rw [Bool.and_eq_true] at hb; exact hret hb.1 hb.2
      · exact hq le2 (fun hk => by rw [hk, Bool.true_and] at hb; exact hb) g2
    intro Q hQ
    by_cases hc : (k && decide (mb.take 7 = NAME)) = true
    · rw [ite_eq_left hc]
      apply wp_seq; apply wp_skip
      refine wp_set (v := Val.of_bool (decide (2 < ver mb))) (eval_cast (eval_bin (eval_m7 C hH hl) (eval_g7 C h.only) ?_) (of_boolT _)) ?_
      · exact (rfl : _ = some (Val.of_bool (Lib.Integers.Int.lt (ir 2) (ir (ver mb))))).trans (by rw [ir_lt ⟨by omega, by omega⟩ (sval_in _)])
      · refine hQ _ (g1.set _ _ h7) ((temps_gss _ _ _).trans ?_)
        rw [Bool.and_eq_true] at hc; rw [newerM, hc.1, hc.2]; rfl
    · rw [ite_eq_right hc]
      refine wp_set (v := .Vint (ir 0)) (by simp only [Exec.evalExpr]) (hQ _ (g1.set _ _ h7) ((temps_gss _ _ _).trans ?_))
      rw [newerM, ← Bool.and_assoc, Bool.eq_false_iff.2 hc]; rfl
  intro Q hQ
  apply wp_seq; apply wp_skip
  refine wp_if (v := Val.of_bool k) (b := k) ((h.ok C.lay (g _ hR)).trans (by cases k <;> rfl)) (by simp [typeof]) ?_
  cases k with
  | false => exact wp_set (v := .Vint (ir 0)) (by simp only [Exec.evalExpr]) (hQ _ (g.set _ _ h5) (temps_gss _ _ _))
  | true =>
    refine wp_cmpS C.cmp (C.inE.none _ (by decide)) (t := 226) (x := mb.take 7) (y := NAME) C.mA rfl C.gA rfl (vn := .Vint (ir 7)) (by simp only [Exec.evalExpr]) (by rw [List.length_take, hl]; rfl)
      (hH.sub 0 7 (by show 0 + 7 ≤ mb.length; omega)) ((C.magicAt h.only).split.1) (by rw [List.length_take, hl]; rfl) fun i hi => ?_
    refine wp_set (v := Val.of_bool (decide (mb.take 7 = NAME))) (eval_cast (eval_un (eval_tmp (temps_gss _ _ _)) (notI i)) (by rw [hi]; exact of_boolT _)) ?_
    exact hQ _ ((g.set _ _ h6).set _ _ h5) (temps_gss _ _ _)

/-! ## Is it a base at all? -/

/-- `m` is this build's, or an older one's. -/
def magicM (mb : List UInt8) : Bool := decide (mb = NAME ++ [2]) || decide (mb = NAME ++ [1])

/-- `8 - old` bytes of `m` are compared. -/
theorem magicM_eq {mb : List UInt8} (hl : mb.length = 8) :
    decide (mb.take (8 - (decide (ver mb = 1)).toNat) = (NAME ++ [2]).take (8 - (decide (ver mb = 1)).toNat)) = magicM mb := by
  match mb, hl with
  | [a, b, c, d, e, f, g, h], _ =>
    have h1 : (sval h = 1) ↔ h = 1 := by
      have : ∀ n : Fin 256, ((if n.val < 128 then (n.val : Int) else (n.val : Int) - 256) = 1) ↔ n.val = 1 := by decide +kernel
      refine (this ⟨h.toNat, h.toNat_lt⟩).trans ⟨fun h' => UInt8.toNat_inj.1 h', fun h' => by rw [h']; rfl⟩
    by_cases hh : h = 1
    · subst hh; simp [magicM, NAME, ver, h1]
    · simp [magicM, NAME, ver, h1, hh]

theorem wp_oldS {rest : statement} (C : Ctx xi ge e V O m₁) (h : St m₁ V O m so s k vs) {mb : List UInt8} (hm : (.m, mb) ∈ vs) (hl : mb.length = 8)
    (g : Tmp le ts) (h5 : (ts.map Prod.fst).contains TOLD = false)
    (hq : ∀ le', Tmp le' ((TOLD, Val.of_bool (decide (ver mb = 1))) :: ts) → Wp xi ge f rest Q e le' m) : Wp xi ge f (.Ssequence oldS rest) Q e le m := by
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_set (v := Val.of_bool (decide (ver mb = 1))) (eval_bin (eval_m7 C (h.vs _ hm) hl) (w := .Vint (ir 1)) (by simp only [Exec.evalExpr]) ?_) (hq _ (g.put _ _ h5))
  exact (rfl : _ = some (Val.of_bool (Lib.Integers.Int.eq (ir (ver mb)) (ir 1)))).trans (by rw [ir_eq (sval_in _) ⟨by omega, by omega⟩])

theorem eval_len (b : Bool) (h : PTree.get TOLD le = some (Val.of_bool b)) :
    Exec.evalExpr ge e le m (.Ecast (.Ebinop .Osub (ci 8 tint) oldT tint) tulong) = some (.Vlong (lr (8 - b.toNat : Nat))) := by
  simp only [Exec.evalExpr, h]; cases b <;> rfl

theorem wp_magicS {rest : statement} (C : Ctx xi ge e V O m₁) (hf : f.fn_return = tint) (h : St m₁ V O m so s k vs) {mb pl : List UInt8} (hm : (.m, mb) ∈ vs) (hl : mb.length = 8)
    (hp : k = true → (.pl, pl) ∈ vs ∧ pl.length = 8)
    (g : Tmp le ts) (hR : (R, .Vptr O.r (ofs O.ro)) ∈ ts) (hO : (TOLD, Val.of_bool (decide (ver mb = 1))) ∈ ts)
    (h8 : (ts.map Prod.fst).contains (idOf 228) = false) (h9 : (ts.map Prod.fst).contains (idOf 229) = false) (h0 : (ts.map Prod.fst).contains (idOf 230) = false)
    (hret : ¬ (k = true ∧ magicM mb = true ∧ num pl ≤ s.length) → Rets ge e Q 0 m)
    (hq : ∀ le', k = true → magicM mb = true → num pl ≤ s.length → Tmp le' ts → Wp xi ge f rest Q e le' m) :
    Wp xi ge f (.Ssequence magicS rest) Q e le m := by
  have hH := h.vs _ hm
  apply wp_seq; apply wp_seq; apply wp_seq
  suffices H : ∀ {Q : Post}, (∀ le', Tmp le' ts → PTree.get (idOf 228) le' = some (Val.of_bool (!(k && magicM mb))) → Q.normal E0 e le' m) →
      Wp xi ge f (skip1 (.Sifthenelse noOk (.Sset (idOf 228) (ci 1 tint))
        (.Ssequence (cmpS 229 mA magicA (.Ecast (.Ebinop .Osub (ci 8 tint) oldT tint) tulong)) (.Sset (idOf 228) (.Ecast (tmp 229 tint) tbool))))) Q e le m by
    refine H fun le1 g1 g8 => ?_
    suffices H : ∀ {Q : Post}, (∀ le', Tmp le' ts → PTree.get (idOf 230) le' = some (Val.of_bool (!(k && magicM mb && decide (num pl ≤ s.length)))) → Q.normal E0 e le' m) →
        Wp xi ge f (.Sifthenelse (tmp 228 tint) (.Sset (idOf 230) (ci 1 tint)) (skip1 (.Sset (idOf 230) (.Ecast (.Ebinop .Ogt plV nE tint) tbool)))) Q e le1 m by
      refine H fun le2 g2 g0 => ?_
      refine wp_thenRet g0 (fun hb => wp_ret0 hf (hret fun ⟨a, b, c⟩ => ?_)) fun hb => ?_
      · rw [a, b, decide_eq_true c] at hb; cases hb
      · have hb : (k = true ∧ magicM mb = true) ∧ num pl ≤ s.length := by simpa using hb
        exact hq le2 hb.1.1 hb.1.2 hb.2 g2
    intro Q hQ
    refine wp_if (v := Val.of_bool (!(k && magicM mb))) (b := !(k && magicM mb)) (eval_tmp g8) (by simp [typeof]) ?_
    by_cases hc : (k && magicM mb) = true
    · rw [hc] at hQ ⊢
      rw [Bool.and_eq_true] at hc
      obtain ⟨hp1, hp2⟩ := hp hc.1
      have hn := num_lt pl
      rw [hp2] at hn
      have fit := h.rd.fits
      apply wp_seq; apply wp_skip
      refine wp_set (v := Val.of_bool (decide (s.length < num pl))) (eval_cast (eval_bin (eval_v64 (C.inE.get .pl) (h.vs _ hp1) hp2) (h.n C.lay (g1 _ hR))
        (by simp only [typeof, Exec.gt_ll]; rw [lr_ltu (by omega) (by simpa using hn)])) (of_boolT _)) (hQ _ (g1.set _ _ h0) ((temps_gss _ _ _).trans ?_))
      congr 2; simp only [Bool.true_and]
      by_cases hs : num pl ≤ s.length <;> simp [hs, Nat.not_lt.2, Nat.lt_of_not_le]
    · rw [Bool.eq_false_iff.2 hc] at hQ ⊢
      exact wp_set (v := .Vint (ir 1)) (by simp only [Exec.evalExpr]) (hQ _ (g1.set _ _ h0) (temps_gss _ _ _))
  intro Q hQ
  apply wp_seq; apply wp_skip
  refine wp_if (v := Val.of_bool (!k)) (b := !k) (h.nok C.lay (g _ hR)) (by simp [typeof]) ?_
  cases k with
  | false => exact wp_set (v := .Vint (ir 1)) (by simp only [Exec.evalExpr]) (hQ _ (g.set _ _ h8) (temps_gss _ _ _))
  | true =>
    have h7 : 8 - (decide (ver mb = 1)).toNat ≤ 8 := Nat.sub_le _ _
    have hn := eval_len (ge := ge) (e := e) (m := m) _ (g _ hO)
    have hd := magicM_eq hl
    revert h7 hn hd
    generalize 8 - (decide (ver mb = 1)).toNat = n
    intro h7 hn hd
    have hx : (mb.take n).length = n := by rw [List.length_take, hl]; omega
    have hy : ((NAME ++ [2]).take n).length = n := by rw [List.length_take]; exact Nat.min_eq_left h7
    have h1 := hH.sub 0 n (by show 0 + n ≤ mb.length; omega)
    have h2 := (C.magicAt h.only).sub 0 n (by rw [Nat.zero_add]; exact h7)
    rw [List.drop_zero] at h1 h2
    refine wp_cmpS C.cmp (C.inE.none _ (by decide)) (t := 229) C.mA rfl C.gA rfl hn (by rw [hx]; rfl) h1 h2 (hx.trans hy.symm) fun i hi => ?_
    rw [hd] at hi
    refine wp_set (v := Val.of_bool (!magicM mb)) (eval_cast (eval_tmp (temps_gss _ _ _)) (by rw [← hi]; exact castT i)) ?_
    exact hQ _ ((g.set _ _ h9).set _ _ h8) (temps_gss _ _ _)
end

end Homeros.Reader
