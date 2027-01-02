import HomerosProof.Saved

/-! # A function's variables in memory, by name; and an array of pieces filled in -/

namespace Homeros.Reader

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

theorem _root_.Homeros.Held.of_store32 {m m' : mem} {b : block} {o n : Nat} (hn : n < 2 ^ 32)
    (h : Mem.store .Mint32 m b (zOfInt o) (.Vint (ir n)) = some m') : Held m' b o (le 4 n) := by
  have := Mem.loadbytes_store_same _ _ _ _ _ _ h
  unfold Held
  rw [le_length, ← bytes_le]
  refine this.trans ?_
  show some (inj_bytes (bytes_of_int 4 (Lib.Integers.Int.unsigned (ir n)))) = _
  congr 3
  apply intOfZ_injective
  rw [intOfZ_Int_unsigned, bv32_repr, intOfZ_zOfInt, BitVec.toNat_ofInt]
  omega

variable {xi : ExternalCalls} {ge : genv} {f : function} {Q : Post} {e : env} {le : temp_env} {m m' : mem}

/-- The variable `i` is in block `V i`; `m₀` is the memory of the call, `m₁` that of the body's start. -/
structure Lcl (ge : genv) (m₀ : mem) (vars : List (ident × type)) (e : env) (m₁ : mem) (V : ident → block) : Prop where
  ent : Entered ge m₀ vars empty_env e m₁
  get : ∀ x ∈ vars, PTree.get x.1 e = some (V x.1, x.2)
  new : ∀ x ∈ vars, ¬ Mem.valid_block m₀ (V x.1)
  own : ∀ x ∈ vars, Homeros.Own m₁ (V x.1) (sizeof ge.genv_cenv x.2)
  inj : ∀ x ∈ vars, ∀ y ∈ vars, V x.1 = V y.1 → x.1 = y.1
  none : ∀ i, i ∉ vars.map Prod.fst → PTree.get i e = none

theorem lcl {m₀ m₁ : mem} {vars : List (ident × type)} (h : Entered ge m₀ vars empty_env e m₁) (hn : (vars.map Prod.fst).Nodup) : ∃ V, Lcl ge m₀ vars e m₁ V := by
  have hu : ∀ {l : List (ident × type)}, (l.map Prod.fst).Nodup → ∀ {i t u}, (i, t) ∈ l → (i, u) ∈ l → t = u := by
    intro l
    induction l with
    | nil => intro _ _ _ _ h; cases h
    | cons y l ih =>
      intro hn i t u h1 h2
      have hy := List.nodup_cons.1 hn
      cases h1 with
      | head => cases h2 with
        | head => rfl
        | tail _ h2 => exact absurd (List.mem_map_of_mem h2) hy.1
      | tail _ h1 => cases h2 with
        | head => exact absurd (List.mem_map_of_mem h1) hy.1
        | tail _ h2 => exact ih hy.2 h1 h2
  have he : ∀ i, PTree.get i (empty_env : env) = Option.none := fun i => PTree.gempty _ _
  have hv : ∀ i, ∃ b, ∀ t, (i, t) ∈ vars → PTree.get i e = some (b, t) ∧ ¬ Mem.valid_block m₀ b ∧ Homeros.Own m₁ b (sizeof ge.genv_cenv t) := fun i => by
    by_cases hi : i ∈ vars.map Prod.fst
    · obtain ⟨b, t, ht, h1, h2, -, h3⟩ := h.new i hi
      exact ⟨b, fun u hu' => by rw [hu hn hu' ht]; exact ⟨h1, h2, h3⟩⟩
    · exact ⟨m₀.nextblock, fun t ht => absurd (List.mem_map_of_mem ht) hi⟩
  obtain ⟨V, hV⟩ := Classical.axiomOfChoice hv
  exact ⟨V, h, fun x hx => (hV x.1 x.2 hx).1, fun x hx => (hV x.1 x.2 hx).2.1, fun x hx => (hV x.1 x.2 hx).2.2,
    fun x hx y hy hxy => h.apart x.1 y.1 (V x.1) x.2 y.2 (List.mem_map_of_mem hx) (hV _ _ hx).1 (by rw [hxy]; exact (hV _ _ hy).1) (fun k b t hk => by rw [he k] at hk; cases hk),
    fun i hi => by rw [h.old i hi, he]⟩

/-- What the body writes: its variables, and `W`. -/
def Loc (vars : List (ident × type)) (V : ident → block) (W : block → Z → Prop) (b : block) (i : Z) : Prop := (∃ x ∈ vars, b = V x.1) ∨ W b i

section
variable {m₀ m₁ : mem} {vars : List (ident × type)} {V : ident → block} {W : block → Z → Prop}

theorem Lcl.old (L : Lcl ge m₀ vars e m₁ V) {b : block} (hb : Mem.valid_block m₀ b) {x} (hx : x ∈ vars) : V x.1 ≠ b := fun h => L.new x hx (h ▸ hb)

/-- What an older block held it holds, but for `W`. -/
theorem Lcl.held (L : Lcl ge m₀ vars e m₁ V) (w : Only (Loc vars V W) m₁ m) {b : block} {o : Nat} {s : List UInt8} (h : Held m₀ b o s) (hb : Mem.valid_block m₀ b)
    (hW : ∀ i, Within o s.length i → ¬ W b i) : Held m b o s :=
  (h.only L.ent.only fun _ _ h => h).only w fun i hi h => h.elim (fun ⟨_, hx, h⟩ => L.old hb hx h.symm) (hW i hi)

/-- Returning. -/
theorem Lcl.leave (L : Lcl ge m₀ vars e m₁ V) (w : Only (Loc vars V W) m₁ m) :
    ∃ m3, Mem.free_list m (blocks_of_env ge e) = some m3 ∧ Mem.unchanged_on (fun b _ => Mem.valid_block m₀ b) m m3 ∧ Thru (fun _ => False) W m₀ m3 := by
  obtain ⟨m3, h1, h2, h3⟩ := Homeros.leave L.ent m fun i b t hi => by
    by_cases hx : i ∈ vars.map Prod.fst
    · obtain ⟨x, hx', rfl⟩ := List.mem_map.1 hx
      have hx := hx'
      rw [L.get x hx] at hi; cases hi
      exact fun o ho => w.perm _ _ _ _ (L.own x hx o ho)
    · rw [L.none i hx] at hi; cases hi
  refine ⟨m3, h1, h2, ⟨?_, fun b i k p hb _ hp => h3 b i k p hb (w.perm _ _ _ _ (L.ent.only.perm _ _ _ _ hp))⟩⟩
  refine Mem.unchanged_on_trans _ _ _ _ (Mem.unchanged_on_implies _ _ _ _ L.ent.only.rest fun _ _ _ _ h => h)
    (Mem.unchanged_on_trans _ _ _ _ (Mem.unchanged_on_implies _ _ _ _ w.rest fun b i h _ h' => ?_) (Mem.unchanged_on_implies _ _ _ _ h2 fun _ _ h _ => h.1))
  exact h'.elim (fun ⟨_, hx, h'⟩ => L.old h.1 hx h'.symm) h.2.2

/-- The variables are writable. -/
theorem Lcl.room (L : Lcl ge m₀ vars e m₁ V) (w : Only W m₁ m) {x} (hx : x ∈ vars) {n : Nat} (hn : intOfZ (sizeof ge.genv_cenv x.2) = n) : Room m (V x.1) 0 n :=
  ((L.own x hx).room hn).keep w
end

/-! ## Statements -/

/-- `x = a;` -/
theorem wp_vset {i : ident} {b : block} {t : type} {c : memory_chunk} {n : Nat} {a : expr} {v w : val} (hi : PTree.get i e = some (b, t)) (hc : access_mode t = .By_value c)
    (hn : intOfZ (size_chunk c) = n) (hr : Room m b 0 n) (ha : Exec.evalExpr ge e le m a = some w) (hw : sem_cast w (typeof a) t m = some v)
    (hq : ∀ m', Wrote b 0 n m m' → Mem.store c m b (zOfInt (0 : Nat)) v = some m' → Q.normal E0 e le m') : Wp xi ge f (.Sassign (.Evar i t) a) Q e le m := by
  obtain ⟨m', hs, hW, -, -⟩ := store_ok (o := 0) c v hn hr (Nat.zero_mod _)
  refine wp_assign (lval_var hi) ha hw ?_ (hq m' hW hs)
  simp only [Exec.assignLoc, typeof, hc]
  show Mem.store _ _ _ (Ptrofs.unsigned _) _ = _
  rw [unsigned_ofs (by omega)]; exact hs

/-- The array's first pieces are `ps`. -/
def Slots (m : mem) (vb : block) (ps : List Pc) : Prop := ∀ i (h : i < ps.length),
  Mem.load Mptr m vb (zOfInt (0 + 16 * i : Nat)) = some ps[i].v ∧ Mem.load .Mint64 m vb (zOfInt (0 + 16 * i + 8 : Nat)) = some (.Vlong (lr ps[i].s.length))

theorem Slots.vec {vb ps} (h : Slots m vb ps) (ok : ∀ p ∈ ps, PcOk m p) (hf : ps.length < 2 ^ 31) : Vec m vb 0 ps :=
  ⟨fun i hi => (h i hi).1, fun i hi => (h i hi).2, ok, by omega, hf⟩

theorem Slots.keep {vb ps W} (h : Slots m vb ps) (w : Only W m m') (hW : ∀ i, Within 0 (16 * ps.length) i → ¬ W vb i) : Slots m' vb ps := fun i hi =>
  ⟨w.load (h i hi).1 (n := 8) rfl fun j hj => hW j ⟨by have := hj.1; omega, by have := hj.2; omega⟩,
   w.load (h i hi).2 (n := 8) rfl fun j hj => hW j ⟨by have := hj.1; omega, by have := hj.2; omega⟩⟩

theorem Slots.nil (m vb) : Slots m vb [] := fun _ h => absurd h (Nat.not_lt_zero _)

theorem Slots.snoc {vb ps} {p : Pc} (h : Slots m vb ps) (h1 : Mem.load Mptr m vb (zOfInt (0 + 16 * ps.length : Nat)) = some p.v)
    (h2 : Mem.load .Mint64 m vb (zOfInt (0 + 16 * ps.length + 8 : Nat)) = some (.Vlong (lr p.s.length))) : Slots m vb (ps ++ [p]) := fun i hi => by
  by_cases hlt : i < ps.length
  · rw [List.getElem_append_left hlt]; exact h i hlt
  · have : i = ps.length := by rw [List.length_append, List.length_singleton] at hi; omega
    subst this
    simp only [List.getElem_concat_length]; exact ⟨h1, h2⟩

abbrev vK (v : ident) (N : Z) (k : Nat) : expr := .Ederef (.Ebinop .Oadd (.Evar v (.Tarray tV N at0)) (ci k tint) (tptr tV)) tV
abbrev slotS (v : ident) (N : Z) (k : Nat) (a n : expr) (rest : statement) : statement :=
  .Ssequence (skip1 (.Sassign (.Efield (vK v N k) IB (tptr .Tvoid)) a)) (.Ssequence (skip1 (.Sassign (.Efield (vK v N k) IL tulong) n)) rest)

theorem eval_vK (hl : VLayout ge) {v : ident} {N : Z} {vb : block} {k : Nat} (hv : PTree.get v e = some (vb, .Tarray tV N at0)) (hk : k < 2 ^ 31) :
    Exec.evalExpr ge e le m (vK v N k) = some (.Vptr vb (ofs (0 + 16 * k))) := by
  have h : Exec.evalExpr ge e le m (.Ebinop .Oadd (.Evar v (.Tarray tV N at0)) (ci k tint) (tptr tV)) = some (.Vptr vb (ofs (0 + 16 * k))) := by
    refine eval_bin (eval_array hv) (w := .Vint (ir k)) (by simp only [Exec.evalExpr]) ?_
    rw [← ofs_mul16 0 k hk, ← hl.size]; rfl
  simp only [Exec.evalExpr] at h ⊢
  simp only [h]; rfl

/-- `v[k] = PIECE(a, n);` -/
theorem wp_slot (hl : VLayout ge) {v : ident} {N : Z} {vb : block} {ps : List Pc} {k K : Nat} {a n : expr} {rest : statement} {p : Pc} {w1 w2 : val} (hv : PTree.get v e = some (vb, .Tarray tV N at0))
    (h : Slots m vb ps) (hk : ps.length = k) (hK : k + 1 ≤ K) (hK2 : K < 2 ^ 31) (hr : Room m vb 0 (16 * K)) (hp : (∃ b o, p.v = .Vptr b (ofs o)) ∨ ∃ n, p.v = .Vlong n)
    (ha : Exec.evalExpr ge e le m a = some w1) (hac : sem_cast w1 (typeof a) (tptr .Tvoid) m = some p.v)
    (hn : ∀ m', Wrote vb 0 (16 * K) m m' → Exec.evalExpr ge e le m' n = some w2 ∧ sem_cast w2 (typeof n) tulong m' = some (.Vlong (lr p.s.length)))
    (hq : ∀ m', Wrote vb 0 (16 * K) m m' → Slots m' vb (ps ++ [p]) → Wp xi ge f rest Q e le m') : Wp xi ge f (slotS v N k a n rest) Q e le m := by
  subst hk
  have sub : ∀ {d b i}, d + 8 ≤ 16 → Span vb (0 + 16 * ps.length + d) 8 b i → Span vb 0 (16 * K) b i := fun hd hs => ⟨hs.1, by have := hs.2.1; omega, by have := hs.2.2; omega⟩
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_sfld (n := 8) hl.base rfl (eval_vK hl hv (by omega)) rfl rfl (by show (0 + 16 * ps.length + 0) % 8 = 0; omega) (fun j hj => hr j ⟨by have := hj.1; omega, by have := hj.2; omega⟩) (by omega) ha hac
    (by rcases hp with ⟨b, o, hp⟩ | ⟨n, hp⟩ <;> rw [hp] <;> rfl) fun m1 w1' l1 => ?_
  obtain ⟨hn1, hn2⟩ := hn m1 (w1'.mono fun _ _ => sub (d := 0) (by omega))
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_sfld (n := 8) hl.len rfl (eval_vK hl hv (by omega)) rfl rfl (by show (0 + 16 * ps.length + 8) % 8 = 0; omega) (fun j hj => hr.keep w1' j ⟨by have := hj.1; omega, by have := hj.2; omega⟩) (by omega) hn1 hn2
    rfl fun m2 w2' l2 => ?_
  have hW := (w1'.mono fun _ _ => sub (d := 0) (by omega)).trans (w2'.mono fun _ _ => sub (d := 8) (by omega))
  have h2 := ((h.keep w1' fun i hi hs => by have := hi.2; have := hs.2.1; omega).keep w2' fun i hi hs => by have := hi.2; have := hs.2.1; omega).snoc (p := p)
    (w2'.load l1 (n := 8) rfl fun i hi hs => by have := hi.2; have := hs.2.1; omega) l2
  exact hq m2 hW h2

end Homeros.Reader
