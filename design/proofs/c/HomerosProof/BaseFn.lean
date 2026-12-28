import HomerosProof.BaseAll

/-! # `replay_base` meets its contract -/

namespace Homeros.Reader

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

/-- What `replay_base` calls, and the layout of its structures. -/
structure Glob (xi : ExternalCalls) (ge : genv) (err g : block) : Prop where
  lay : Layout ge
  rd : sizeof ge.genv_cenv tRd = zOfInt 24
  id : IdLayout ge
  take : takeFn xi ge
  cmp : cmpFn xi ge
  copy : Copies xi ge
  sum : sumFn xi ge
  hash : hashFn xi ge
  len : lenFn xi ge
  err : errFn xi ge err
  magic : Genv.find_symbol ge.genv_genv jr.id.MAGIC = some g

/-- The caller's places are apart, and none is in the old text's blocks `F`. -/
structure Apart' (O : Out) (D : Dst) (fb : block) (F : block → Prop) : Prop where
  er : O.err ≠ O.r
  ej : O.err ≠ O.j
  gr : O.g ≠ O.r
  ge : O.g ≠ O.err
  jr : O.j ≠ O.r
  fj : fb ≠ O.j
  fg : fb ≠ O.g
  fr : fb ≠ O.r
  fe : fb ≠ O.err
  ti : D.t ≠ D.i
  tu : D.t ≠ D.u
  iu : D.i ≠ D.u
  j : O.j ≠ D.t ∧ O.j ≠ D.i ∧ O.j ≠ D.u
  r : O.r ≠ D.t ∧ O.r ≠ D.i ∧ O.r ≠ D.u
  err : O.err ≠ D.t ∧ O.err ≠ D.i ∧ O.err ≠ D.u
  file : fb ≠ D.t ∧ fb ≠ D.i ∧ fb ≠ D.u
  F : ∀ b, F b → b ≠ D.t ∧ b ≠ D.i ∧ b ≠ D.u ∧ b ≠ O.j ∧ b ≠ O.r ∧ b ≠ fb ∧ b ≠ O.err
  ta : D.to % 8 = 0
  ia : D.io % 8 = 0
  ua : D.uo % 4 = 0
  tf : D.to + 8 < 2 ^ 64
  jf : D.io + 40 < 2 ^ 64
  uf : D.uo + 4 < 2 ^ 64

/-- Before: the bytes `s` are to be read, the file is called `fn` (or has no
name yet), and `*t` is `p`. -/
structure Before {xi ge} (T : TextLib xi ge) (m : mem) (O : Out) (D : Dst) (fb : block) (fo so : Nat) (s fn : List UInt8) (p : val) (F : block → Prop) : Prop where
  rd : Rd m O.r O.ro O.j so s true
  file : File m fb fo fn
  tp : Mem.load Mptr m D.t (zOfInt D.to) = some p
  was : Was T m p F
  rt : Room m D.t D.to 8
  ri : Room m D.i D.io 40
  ru : Room m D.u D.uo 4
  err : Room m O.err 0 4
  magic : Held m O.g 0 (NAME ++ [2])
  jv : Mem.valid_block m O.j
  fit : so + s.length + 32 < 2 ^ 64
  x : ∀ b i, ¬ O.X b i
  apart : Apart' O D fb F

/-- What it may write: `*r` and `errno`; the file's name; `*t`, `*id` and `*state`. -/
abbrev WQuiet (O : Out) (b : block) (i : Z) : Prop := Span O.r O.ro 24 b i ∨ b = O.err
abbrev WName (O : Out) (fb : block) (fo : Nat) (b : block) (i : Z) : Prop := WQuiet O b i ∨ Span fb fo 4096 b i
abbrev WAll (O : Out) (D : Dst) (fb : block) (fo : Nat) (b : block) (i : Z) : Prop := WName O fb fo b i ∨ D.At b i

/-- After: what it returns, and what is true then. -/
inductive After {xi ge} (T : TextLib xi ge) (m : mem) (O : Out) (D : Dst) (fb : block) (fo so : Nat) (s fn : List UInt8) (F : block → Prop) : Int → mem → Prop
  | none {m'} : ¬ Newer s → ¬ Whole s → Thru (fun _ => False) (WQuiet O) m m' → After T m O D fb fo so s fn F 0 m'
  | newer {m'} : Newer s → Thru (fun _ => False) (WQuiet O) m m' → After T m O D fb fo so s fn F (-1) m'
  | other {m'} : Whole s → ¬ Named fn (bName s) → Thru (fun _ => False) (WName O fb fo) m m' → After T m O D fb fo so s fn F (-1) m'
  | memory {m'} : Whole s → Named fn (bName s) → Mem.load Mptr m' D.t (zOfInt D.to) = some NULL → Thru F (WAll O D fb fo) m m' → After T m O D fb fo so s fn F (-1) m'
  | done {m' x} : Whole s → Named fn (bName s) → Rd m' O.r O.ro O.j (so + (bA s + bN s + 4)) (s.drop (bA s + bN s + 4)) true →
      (∃ y, Held m' fb fo (bName s ++ 0 :: y)) → Mem.load Mptr m' D.t (zOfInt D.to) = some (.Vptr x (ofs 0)) → T.Is m' x (bText s) →
      (∀ b, T.foot m' x b → ¬ Mem.valid_block m b) → Flds m' D.i D.io (bId s) → Mem.load .Mint32 m' D.u (zOfInt D.uo) = some (.Vint (ir (bSt s))) →
      Thru F (WAll O D fb fo) m m' → After T m O D fb fo so s fn F 1 m'

/-- The contract of `replay_base`. -/
def baseSpec {xi ge} (T : TextLib xi ge) (O : Out) (D : Dst) (fb : block) (fo so : Nat) (s fn : List UInt8) (p : val) (F : block → Prop) : FunSpec where
  pre args m := args = [.Vptr O.r (ofs O.ro), .Vptr fb (ofs fo), .Vptr D.t (ofs D.to), .Vptr D.u (ofs D.uo), .Vptr D.i (ofs D.io)] ∧ Before T m O D fb fo so s fn p F
  post _ m tr v m' := tr = E0 ∧ ∃ i, v = .Vint (ir i) ∧ After T m O D fb fo so s fn F i m'

theorem _root_.Homeros.Thru.trans' {F F' : block → Prop} {W W' : block → Z → Prop} {m m' m'' : mem} (h : Thru F W m m') (h' : Thru F' W' m' m'') (hF : ∀ b, Mem.valid_block m b → F' b → F b)
    (hW : ∀ b i, Mem.valid_block m b → W' b i → W b i) : Thru F W m m'' :=
  ⟨Mem.unchanged_on_trans _ _ _ _ h.rest (Mem.unchanged_on_implies _ _ _ _ h'.rest fun b i hp _ => ⟨h.valid hp.1, fun h => hp.2.1 (hF b hp.1 h), fun h => hp.2.2 (hW b i hp.1 h)⟩),
    fun b i k p hv hn hp => h'.perm b i k p (h.valid hv) (fun h => hn (hF b hv h)) (h.perm b i k p hv hn hp)⟩

theorem _root_.Homeros.Only.thru {W : block → Z → Prop} {m m' : mem} (h : Only W m m') : Thru (fun _ => False) W m m' :=
  ⟨Mem.unchanged_on_implies _ _ _ _ h.rest fun _ _ hp _ => hp.2.2, fun _ _ _ _ _ _ hp => h.perm _ _ _ _ hp⟩

/-- What the body of the function owes, its variables in `e`. -/
abbrev retPost {xi ge} (T : TextLib xi ge) (m₀ : mem) (O : Out) (D : Dst) (fb : block) (fo so : Nat) (s fn : List UInt8) (p : val) (F : block → Prop) : Post where
  normal := fun t e _ m => ∃ m', Mem.free_list m (blocks_of_env ge e) = some m' ∧ (baseSpec T O D fb fo so s fn p F).post [] m₀ t .Vundef m'
  ret := fun t v m' => (baseSpec T O D fb fo so s fn p F).post [] m₀ t v m'

theorem base_ok {xi ge} {T : TextLib xi ge} (K : TextMake T) (O : Out) (G : Glob xi ge O.err O.g) (D : Dst) (fb : block) (fo so : Nat) (s fn : List UInt8) (p : val) (F : block → Prop) :
    Satisfies xi ge (.Internal jr.fn.replay_base) (baseSpec T O D fb fo so s fn p F) := by
  let le0 := PTree.set TID (.Vptr D.i (ofs D.io)) (PTree.set TSTATE (.Vptr D.u (ofs D.uo)) (PTree.set TP (.Vptr D.t (ofs D.to)) (PTree.set TFILE (.Vptr fb (ofs fo))
    (PTree.set R (.Vptr O.r (ofs O.ro)) (create_undef_temps jr.fn.replay_base.fn_temps)))))
  have hnd : (jr.fn.replay_base.fn_vars.map Prod.fst).Nodup := by decide
  refine satisfies_internal (Entry := fun _ m₀ e le m => Entered ge m₀ jr.fn.replay_base.fn_vars empty_env e m ∧ le = le0) ?_ ?_
  · rintro args m ⟨rfl, -⟩
    obtain ⟨e, m1, ha, h⟩ := enter ge jr.fn.replay_base.fn_vars m empty_env hnd
    exact ⟨e, le0, m1, ⟨norepet_of_nodup hnd, norepet_of_nodup (by decide),
      fun x y hx hy => (by decide : ∀ x ∈ _, ∀ y ∈ _, x ≠ y) x hx y hy, ha, rfl⟩, h, rfl⟩
  rintro args m₀ ⟨rfl, B⟩
  rw [triple_iff_wp]
  rintro e le m₁ ⟨hE, rfl⟩
  rw [jr.fn.replay_base.fn_body_eq]
  have hA := B.apart
  -- the variables' blocks
  have hv : ∀ v : Vr, ∃ b, PTree.get v.id e = some (b, v.ty) ∧ ¬ Mem.valid_block m₀ b ∧ Own m₁ b (sizeof ge.genv_cenv v.ty) := fun v => by
    obtain ⟨b, t, ht, h1, h2, -, h3⟩ := hE.new v.id (by cases v <;> decide)
    have : t = v.ty := by
      have h : ∀ x ∈ jr.fn.replay_base.fn_vars, ∀ w : Vr, x.1 = w.id → x.2 = w.ty := by
        intro x hx w
        simp only [jr.fn.replay_base, List.mem_cons, List.not_mem_nil, or_false] at hx
        rcases hx with rfl | rfl | rfl | rfl | rfl | rfl | rfl | rfl | rfl <;> cases w <;> first | exact fun _ => rfl | exact fun h => absurd h (by decide)
      exact h _ ht v rfl
    subst this
    exact ⟨b, h1, h2, h3⟩
  obtain ⟨V, hV⟩ := Classical.axiomOfChoice hv
  have hVg := fun v => (hV v).1
  have hVn := fun v => (hV v).2.1
  have hVo := fun v => (hV v).2.2
  have ids : ∀ i, i ∈ [VM, VPL, VF, VLEN, HH, VMT, VST, VS, VID] → ∃ v : Vr, i = v.id := fun i hi => by
    simp only [List.mem_cons, List.not_mem_nil, or_false] at hi
    rcases hi with rfl | rfl | rfl | rfl | rfl | rfl | rfl | rfl | rfl <;> first
      | exact ⟨.m, rfl⟩ | exact ⟨.pl, rfl⟩ | exact ⟨.f, rfl⟩ | exact ⟨.len, rfl⟩ | exact ⟨.h, rfl⟩ | exact ⟨.mt, rfl⟩ | exact ⟨.st, rfl⟩ | exact ⟨.s, rfl⟩ | exact ⟨.c, rfl⟩
  have hnone : ∀ i, i ∉ [VM, VPL, VF, VLEN, HH, VMT, VST, VS, VID] → PTree.get i e = none := fun i hi => by
    rw [hE.old i fun h => hi ((by decide : ∀ x ∈ jr.fn.replay_base.fn_vars.map Prod.fst, x ∈ [VM, VPL, VF, VLEN, HH, VMT, VST, VS, VID]) i h)]
    exact PTree.gempty _ _
  have inE : InEnv e V := ⟨hVg, hnone, fun v w h => by
    have hid : v.id = w.id := hE.apart v.id w.id (V v) v.ty w.ty (by cases v <;> decide) (hVg v) (by rw [h]; exact hVg w) fun k b t hk => by
      rw [show PTree.get k (empty_env : env) = none from PTree.gempty _ _] at hk; cases hk
    clear h; revert hid; cases v <;> cases w <;> first | exact fun _ => rfl | exact fun h => absurd h (by decide)⟩
  have hsz : ∀ v : Vr, intOfZ (sizeof ge.genv_cenv v.ty) = v.size := fun v => by
    cases v <;> first | rfl | (show intOfZ (sizeof ge.genv_cenv tId) = _; rw [G.id.size]; rfl)
  -- older blocks
  have new : ∀ {b}, Mem.valid_block m₀ b → ∀ v, V v ≠ b := fun hb v h => hVn v (h ▸ hb)
  have vr := valid_room B.rd.room (by omega)
  have ve := valid_room B.err (by omega)
  have vt := valid_room B.rt (by omega)
  have vi := valid_room B.ri (by omega)
  have vu := valid_room B.ru (by omega)
  have vg : Mem.valid_block m₀ O.g := B.magic.valid (by decide)
  have vf : Mem.valid_block m₀ fb := B.file.held.valid (by simp)
  have hold : ∀ b, F b → Mem.valid_block m₀ b := fun b hb => by
    rcases B.was with ⟨-, h⟩ | ⟨x, t, -, h1, h2⟩
    · exact absurd hb (h b)
    · subst h2; exact K.old h1 hb
  have far : ∀ X, (∀ b i, X b i → b = fb) → Far V { O with X := X } := fun X hX =>
    ⟨new vr, new B.jv, new ve, hA.er, hA.ej, new vg, hA.gr, hA.ge, fun b i h => by rw [hX b i h]; exact ⟨hA.fj, hA.fg, hA.fr, new vf⟩⟩
  have rooms : ∀ X, Rooms m₁ V { O with X := X } := fun X => ⟨fun v => (hVo v).room (hsz v), B.err.keep hE.only⟩
  have ctx : ∀ X, (∀ b i, X b i → b = fb) → Ctx xi ge e V { O with X := X } m₁ := fun X hX =>
    ⟨G.lay, G.take, G.cmp, G.err, inE, far X hX, rooms X, G.magic, B.magic.only hE.only fun _ _ h => h⟩
  have k0 : ∀ {P : block → Z → Prop}, Mem.unchanged_on P m₀ m₁ := Mem.unchanged_on_implies _ _ _ _ hE.only.rest fun _ _ _ _ h => h
  have was1 : Was T m₁ p F := by
    rcases B.was with h | ⟨x, t, h1, h2, h3⟩
    · exact .inl h
    · obtain ⟨h4, h5⟩ := T.keep h2 k0
      exact .inr ⟨x, t, h1, h4, h3.trans (funext fun b => propext (h5 b).symm)⟩
  -- returning
  have close : ∀ {m i}, (∀ v, Own m (V v) (sizeof ge.genv_cenv v.ty)) →
      (∀ m3, Mem.unchanged_on (fun b _ => ∀ v, V v ≠ b) m m3 → (∀ b i k p, (∀ v, V v ≠ b) → Mem.perm m b i k p → Mem.perm m3 b i k p) → After T m₀ O D fb fo so s fn F i m3) →
      Rets ge e (retPost T m₀ O D fb fo so s fn p F) i m := fun {m i} hO hQ => by
    have hx : ∀ {b}, (∀ v, V v ≠ b) → ∀ i t, PTree.get i e ≠ some (b, t) := fun h i t hi => by
      by_cases hin : i ∈ [VM, VPL, VF, VLEN, HH, VMT, VST, VS, VID]
      · obtain ⟨v, rfl⟩ := ids i hin
        rw [hVg v] at hi; cases hi; exact h v rfl
      · rw [hnone i hin] at hi; cases hi
    obtain ⟨m3, h1, h2, h3⟩ := leave' hE m fun i b t hi => by
      by_cases hin : i ∈ [VM, VPL, VF, VLEN, HH, VMT, VST, VS, VID]
      · obtain ⟨v, rfl⟩ := ids i hin
        rw [hVg v] at hi; cases hi; exact hO v
      · rw [hnone i hin] at hi; cases hi
    exact ⟨m3, h1, rfl, i, rfl, hQ m3 (Mem.unchanged_on_implies _ _ _ _ h2 fun _ _ h _ => hx h) fun b i k p h => h3 b i k p (hx h)⟩
  have ownO : ∀ {W m}, Only W m₁ m → ∀ v, Own m (V v) (sizeof ge.genv_cenv v.ty) := fun h v i hi => h.perm _ _ _ _ (hVo v i hi)
  have last : ∀ {F W m' m3}, Thru F W m₀ m' → Mem.unchanged_on (fun b _ => ∀ v, V v ≠ b) m' m3 → (∀ b i k p, (∀ v, V v ≠ b) → Mem.perm m' b i k p → Mem.perm m3 b i k p) → Thru F W m₀ m3 :=
    fun h h2 h3 => ⟨Mem.unchanged_on_trans _ _ _ _ h.rest (Mem.unchanged_on_implies _ _ _ _ h2 fun _ _ hp _ => new hp.1),
      fun b i k p hv hF hp => h3 b i k p (new hv) (h.perm b i k p hv hF hp)⟩
  have hq : ∀ {m}, Only (Mine V O) m₁ m → Thru (fun _ => False) (WQuiet O) m₀ m := fun h =>
    (hE.only.mono fun _ _ h => h.elim).thru.trans' h.thru (fun _ _ h => h) fun b i hb h => h.elim (fun ⟨v, h⟩ => absurd h.symm (new hb v)) fun h => h.elim .inl fun h => h.elim .inr fun h => absurd h (B.x b i)
  have hn : ∀ {m}, Only (Mine V (O.named fb fo)) m₁ m → Thru (fun _ => False) (WName O fb fo) m₀ m := fun h =>
    (hE.only.mono fun _ _ h => h.elim).thru.trans' h.thru (fun _ _ h => h) fun b i hb h => h.elim (fun ⟨v, h⟩ => absurd h.symm (new hb v)) fun h => h.elim (fun h => .inl (.inl h)) fun h => h.elim (fun h => .inl (.inr h)) .inr
  have hall : ∀ {m m'}, Only (Mine V (O.named fb fo)) m₁ m → Thru F (D.W V) m m' → Thru F (WAll O D fb fo) m₀ m' := fun h h' => by
    have h1 : Thru F (WAll O D fb fo) m₀ _ := ⟨Mem.unchanged_on_implies _ _ _ _ (hn h).rest fun _ _ hp _ => ⟨hp.1, id, fun h => hp.2.2 (.inl h)⟩, fun b i k p hv _ hp => (hn h).perm b i k p hv id hp⟩
    exact h1.trans' h' (fun _ _ h => h) fun b i hb h => h.elim .inr fun h => absurd h.symm (new hb _)
  have hFV : ∀ v, ¬ F (V v) := fun v h => hVn v (hold _ h)
  have ownT : ∀ {m m'}, Only (Mine V (O.named fb fo)) m₁ m → Thru F (D.W V) m m' → ∀ v, Own m' (V v) (sizeof ge.genv_cenv v.ty) := fun h h' v i hi =>
    h'.perm _ _ _ _ (valid_room ((rooms O.X).v v |>.keep h) (by cases v <;> decide)) (hFV v) (ownO h v i hi)
  have sep : Sep D V O fb F := ⟨⟨hA.ti, hA.tu, hA.iu, fun w => ⟨new vt w, new vi w, new vu w⟩, hA.j, hA.r, hA.ta, hA.ia, hA.ua, hA.tf, hA.jf, hA.uf⟩, hA.err, hA.file, hA.fe, hFV,
    fun h => (hA.F _ h).1 rfl, fun h => (hA.F _ h).2.1 rfl, fun h => (hA.F _ h).2.2.1 rfl, fun h => (hA.F _ h).2.2.2.1 rfl, fun h => (hA.F _ h).2.2.2.2.1 rfl, fun h => (hA.F _ h).2.2.2.2.2.1 rfl,
    fun h => (hA.F _ h).2.2.2.2.2.2 rfl⟩
  have rd1 : Rd m₁ O.r O.ro O.j so s true := B.rd.keep hE.only.rest (fun _ h => h) fun _ h => h
  show Wp xi ge _ _ (retPost T m₀ O D fb fo so s fn p F) _ _ _
  refine wp_base K (so := so) (s := s) (fb := fb) (fo := fo) (fn := fn) (F := F) (p := p) (ctx O.X fun b i h => absurd h (B.x b i)) B.x (ctx _ fun b i h => h.1) G.id G.copy G.sum G.hash G.len rfl
    ⟨Only.refl _ _, rd1, fun _ h => by cases h⟩ ⟨rd1.src, hA.jr, B.fit⟩ ⟨B.file.held.only hE.only fun _ _ h => h, B.file.str, fun h => (B.file.room h).keep hE.only, B.file.short, B.file.fit⟩ sep
    (load_keep B.tp hE.only.rest fun _ h => h) was1 (B.rt.keep hE.only) (B.ri.keep hE.only) (B.ru.keep hE.only) ?_ ?_ ?_ ?_ ?_ ?_
  · intro x hx
    simp only [params, List.mem_cons, List.not_mem_nil, or_false] at hx
    rcases hx with rfl | rfl | rfl | rfl | rfl <;> simp (config := {decide := true}) only [le0, temps_gso, temps_gss]
  · exact fun m h h1 h2 => close (ownO h) fun m3 hu hp => .none h1 h2 (last (hq h) hu hp)
  · exact fun m h h1 => close (ownO h) fun m3 hu hp => .newer h1 (last (hq h) hu hp)
  · exact fun m h h1 h2 => close (ownO h) fun m3 hu hp => .other h1 h2 (last (hn h) hu hp)
  · exact fun m m' h h' h1 h2 h3 => close (ownT h h') fun m3 hu hp => .memory h1 h2 (load_keep h3 hu fun _ => new vt) (last (hall h h') hu hp)
  · intro m m' x h h' h1 h2 rd ⟨y, hy⟩ hl hI hnew hid hst
    refine close (ownT h h') fun m3 hu hp => ?_
    have hfoot : ∀ b, T.foot m' x b → ∀ v, V v ≠ b := fun b hb v hv => hnew b hb (hv ▸ valid_room ((rooms O.X).v v |>.keep h) (by cases v <;> decide))
    obtain ⟨hI3, hf3⟩ := T.keep hI (Mem.unchanged_on_implies _ _ _ _ hu fun b _ hb _ => hfoot b hb)
    exact .done h1 h2 (rd.keep hu (fun _ => new vr) fun _ => new B.jv) ⟨y, hy.keep hu fun _ _ => new vf⟩ (load_keep hl hu fun _ => new vt) hI3
      (fun b hb hv => hnew b ((hf3 b).1 hb) ((hn h).valid hv)) (fun y hy => load_keep (hid y hy) hu fun _ => new vi) (load_keep hst hu fun _ => new vu) (last (hall h h') hu hp)

#print axioms base_ok
end Homeros.Reader
