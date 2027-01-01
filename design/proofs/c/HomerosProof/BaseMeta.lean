import HomerosProof.BaseHead

/-! # `replay_base`: from the file's name to the text -/

namespace Homeros.Reader

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

section
variable {xi : ExternalCalls} {ge : genv} {f : function} {Q : Post} {e : env} {le : temp_env} {m m₁ : mem} {V : Vr → block} {O : Out} {so : Nat}
  {s : List UInt8} {k : Bool} {vs : List (Vr × List UInt8)} {ts : List (ident × val)}

/-- `r->p += w; r->n -= w;` -/
theorem wp_move {rest : statement} {w : expr} {n : Nat} (C : Ctx xi ge e V O m₁) (h : St m₁ V O m so s k vs) (gR : PTree.get R le = some (.Vptr O.r (ofs O.ro)))
    (hn : n ≤ s.length) (htw : typeof w = tulong) (hw : ∀ m', Wrote O.r O.ro 24 m m' → Exec.evalExpr ge e le m' w = some (.Vlong (lr n)))
    (hq : ∀ m', St m₁ V O m' (so + n) (s.drop n) k vs → Wp xi ge f rest Q e le m') :
    Wp xi ge f (.Ssequence (moveP w) (.Ssequence (moveN w) rest)) Q e le m := by
  have fit := h.rd.fit; have fits := h.rd.fits; have al := h.rd.align
  have nr : ∀ {c l a k : Nat}, (a + k ≤ c ∨ c + l ≤ a) → ∀ i, Within a k i → ¬ Span O.r c l O.r i := fun h i hi hs => by
    have := hi.1; have := hi.2; have := hs.2.1; have := hs.2.2; omega
  apply wp_seq
  refine wp_fld (isRd_star gR) C.lay.p rfl (n := 8) rfl (by omega) (by show _ % 8 = 0; omega) h.rd.room fit
    (w := .Vptr O.j (ofs (so + n))) (v := .Vptr O.j (ofs (so + n)))
    (eval_bin (h.p C.lay gR) (hw m (Only.refl _ _)) (by rw [htw]; exact congrArg (fun x => some (Vptr O.j x)) (plus_ofs so n))) rfl rfl fun m2 hW2 hp2 => ?_
  have hW2' : Wrote O.r O.ro 24 m m2 := hW2.mono fun _ _ h => ⟨h.1, by have := h.2.1; have := h.2.2; exact ⟨by omega, by omega⟩⟩
  have hn2 := hW2.load h.rd.n (n := 8) rfl (nr (by omega))
  have hk2 := hW2.load h.rd.ok (n := 4) rfl (nr (by omega))
  apply wp_seq
  refine wp_fld (isRd_star gR) C.lay.n rfl (n := 8) rfl (by omega) (by show _ % 8 = 0; omega) (h.rd.room.keep hW2) fit
    (w := .Vlong (lr (s.drop n).length)) (v := .Vlong (lr (s.drop n).length))
    (eval_bin (by rw [rval (e := e) (m := m2) (t := tulong) (isRd_star gR) C.lay.n rfl (by omega)]; exact hn2) (eval_cast (hw m2 hW2') (by rw [htw]; rfl)) (by
      simp only [typeof, sub_ll, lr_sub]; rw [List.length_drop, Int.ofNat_sub hn])) rfl rfl fun m3 hW3 hn3 => ?_
  have hW : Wrote O.r O.ro 24 m m3 := hW2'.trans (hW3.mono fun _ _ h => ⟨h.1, by have := h.2.1; have := h.2.2; exact ⟨by omega, by omega⟩⟩)
  refine hq m3 ⟨h.only.trans (hW.mono fun _ _ h => .inr (.inl h)), ⟨hW3.load hp2 (n := 8) rfl (nr (by omega)), hn3, hW3.load hk2 (n := 4) rfl (nr (by omega)),
    h.rd.room.keep hW, ?_, h.rd.apart, al, fit, by simp; omega⟩, fun x hx => (h.vs x hx).only hW fun _ _ h => C.far.r _ h.1⟩
  have hsp := h.rd.src
  rw [← List.take_append_drop n s] at hsp
  have hsp := hsp.split.2
  rw [show (s.take n).length = n by simp [hn]] at hsp
  exact hsp.only hW fun _ _ h' => h.rd.apart h'.1

/-! ## Several `take`s -/

def outE : Vr → expr
  | .m => mA | .f => fA | .h => hA | .pl => addr VPL tulong | .len => addr VLEN tulong | .mt => addr VMT tlong | .st => addr VST tuint | .s => addr VS tuint | .c => addr VID tId
def szE : Vr → expr
  | .f => .Esizeof (tarray tulong 4) tulong | v => ci v.size tint
abbrev takeV (v : Vr) : statement := takeR (outE v) (szE v)

def total (l : List Vr) : Nat := (l.map Vr.size).sum
/-- What they read. -/
def got : List Vr → List UInt8 → List (Vr × List UInt8) → List (Vr × List UInt8)
  | [], _, vs => vs
  | v :: l, s, vs => got l (s.drop v.size) ((v, s.take v.size) :: vs)

theorem wp_takeV {rest : statement} {v : Vr} (C : Ctx xi ge e V O m₁) (h : St m₁ V O m so s k vs) (gR : PTree.get R le = some (.Vptr O.r (ofs O.ro)))
    (hv : (vs.map Prod.fst).contains v = false)
    (hyes : ∀ m', k = true → v.size ≤ s.length → St m₁ V O m' (so + v.size) (s.drop v.size) true ((v, s.take v.size) :: vs) → Wp xi ge f rest Q e le m')
    (hno : ∀ m', after s k v.size = false → St m₁ V O m' so s false vs → (∀ l, Held m (V v) 0 l → Held m' (V v) 0 l) → Wp xi ge f rest Q e le m') :
    Wp xi ge f (.Ssequence (takeV v) rest) Q e le m := by
  have ho : ∃ vo, Exec.evalExpr ge e le m (outE v) = some vo ∧ sem_cast vo (typeof (outE v)) (tptr .Tvoid) m = some (.Vptr (V v) (ofs 0)) := by
    refine ⟨.Vptr (V v) (ofs 0), ?_, by cases v <;> rfl⟩
    have g := C.inE.get v
    cases v <;> first | exact eval_array g | exact eval_addr' g
  have hn : ∃ vn, Exec.evalExpr ge e le m (szE v) = some vn ∧ sem_cast vn (typeof (szE v)) tulong m = some (.Vlong (lr v.size)) := by
    cases v <;> exact ⟨_, by simp only [szE, Exec.evalExpr]; rfl, rfl⟩
  obtain ⟨vo, ho, hoc⟩ := ho
  obtain ⟨vn, hn, hnc⟩ := hn
  exact wp_takeR C.take C.inE C.far h gR ho hoc hn hnc (C.rooms.v v) hv (by cases v <;> decide) hyes hno

theorem wp_takes {rest : statement} (C : Ctx xi ge e V O m₁) (gR : PTree.get R le = some (.Vptr O.r (ofs O.ro))) :
    ∀ (l : List Vr) {m : mem} {so : Nat} {s : List UInt8} {k : Bool} {vs : List (Vr × List UInt8)}, St m₁ V O m so s k vs → (l ++ vs.map Prod.fst).Nodup →
      (∀ m', k = true → total l ≤ s.length → St m₁ V O m' (so + total l) (s.drop (total l)) true (got l s vs) → Wp xi ge f rest Q e le m') →
      (∀ m' so' s', ¬ (k = true ∧ total l ≤ s.length) → St m₁ V O m' so' s' false vs → Wp xi ge f rest Q e le m') →
      Wp xi ge f (seqs (l.map takeV) rest) Q e le m
  | [], m, so, s, k, vs, h, _, hyes, hno => by
    cases k with
    | true => exact hyes m rfl (Nat.zero_le _) h
    | false => exact hno m _ _ (fun h => by cases h.1) h
  | v :: l, m, so, s, k, vs, h, hnd, hyes, hno => by
    rw [List.cons_append, List.nodup_cons] at hnd
    have hv : (vs.map Prod.fst).contains v = false := by
      rw [Bool.eq_false_iff, ne_eq, List.contains_iff_mem]; exact fun hx => hnd.1 (List.mem_append.2 (.inr hx))
    have ht : total (v :: l) = v.size + total l := by simp [total]
    refine wp_takeV C h gR hv (fun m' hk hs h' => ?_) fun m' ha h' _ => ?_
    · refine wp_takes C gR l h' ?_ (fun m'' _ hs' h'' => ?_) fun m'' so' s' hn h'' => ?_
      · rw [List.map_cons]
        exact (List.perm_middle.nodup_iff).2 (List.nodup_cons.2 hnd)
      · rw [List.length_drop] at hs'
        rw [List.drop_drop, Nat.add_assoc, ← ht] at h''
        exact hyes m'' hk (by omega) h''
      · refine hno m'' so' s' (fun ⟨_, h2⟩ => hn ⟨rfl, ?_⟩) (h''.sub fun x hx => .tail _ hx)
        rw [List.length_drop]; omega
    · refine wp_takes C gR l h' hnd.2 (fun _ hk => by cases hk) fun m'' so' s' _ h'' => hno m'' so' s' (fun ⟨h1, h2⟩ => ?_) h''
      simp only [after, h1, Bool.true_and, decide_eq_false_iff_not] at ha; omega

/-! ## The name, the metadata and the text -/

theorem wp_shortB {rest : statement} (C : Ctx xi ge e V O m₁) (hf : f.fn_return = tint) (h : St m₁ V O m so s k vs) {n : List UInt8}
    (hp : k = true → (.len, n) ∈ vs ∧ n.length = 8) (g : Tmp le ts) (hR : (R, .Vptr O.r (ofs O.ro)) ∈ ts) (h1 : (ts.map Prod.fst).contains (idOf 231) = false)
    (hret : ¬ (k = true ∧ num n ≤ s.length) → Rets ge e Q 0 m)
    (hq : ∀ le', k = true → num n ≤ s.length → Tmp le' ts → Wp xi ge f rest Q e le' m) :
    Wp xi ge f (.Ssequence shortB rest) Q e le m := by
  have fit := h.rd.fits
  apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_orS (p := !k) (q := decide (s.length < num n)) (h.nok C.lay (g _ hR)) rfl rfl (fun hk => ?_) ?_
  · obtain ⟨hp1, hp2⟩ := hp (by simpa using hk)
    have hn := num_lt n
    rw [hp2] at hn
    refine eval_bin (eval_v64 (C.inE.get .len) (h.vs _ hp1) hp2) (h.n C.lay (g _ hR)) ?_
    simp only [typeof, Exec.gt_ll]; rw [lr_ltu (by omega) (by simpa using hn)]
  refine wp_thenRet (temps_gss _ _ _) (fun hb => wp_ret0 hf (hret fun ⟨a, b⟩ => ?_)) fun hb => ?_
  · rw [a, decide_eq_false (by omega)] at hb; cases hb
  · have hb : k = true ∧ num n ≤ s.length := by simpa using hb
    exact hq _ hb.1 hb.2 (g.set _ _ h1)

theorem Ctx.gone (C : Ctx xi ge e V O m₁) {m m' : mem} {v : Vr} {l : List UInt8} (h : Held m (V v) 0 l) (hW : Wrote O.r O.ro 24 m m') : Held m' (V v) 0 l :=
  h.only hW fun _ _ h => C.far.r _ h.1

/-- What is read of a base's head after `magic` and the name's length `n`. -/
abbrev metaL : List Vr := [.f, .mt, .st, .len]

/-- From behind the name's length to the sum: the name is passed, the metadata
read, the text passed and the sum read; when the bytes run out, 0. -/
theorem wp_metaB (C : Ctx xi ge e V O m₁) (hf : f.fn_return = tint) {pl : List UInt8}
    (h : St m₁ V O m so s true vs) (hvs : vs.map Prod.fst = [.pl, .m, .h]) (hp : (.pl, pl) ∈ vs) (hpl : pl.length = 8) (hn : num pl ≤ s.length)
    (g : Tmp le ts) (hR : (R, .Vptr O.r (ofs O.ro)) ∈ ts) (h1 : (ts.map Prod.fst).contains FP = false) (h2 : (ts.map Prod.fst).contains TBASE = false)
    (h3 : (ts.map Prod.fst).contains (idOf 231) = false)
    (hret : ∀ m, Only (Mine V O) m₁ m → ¬ (num pl + 52 + at8 s (num pl + 44) + 4 ≤ s.length) → Rets ge e Q 0 m)
    (hq : ∀ le' m', num pl + 52 + at8 s (num pl + 44) + 4 ≤ s.length →
      St m₁ V O m' (so + (num pl + 52 + at8 s (num pl + 44) + 4)) (s.drop (num pl + 52 + at8 s (num pl + 44) + 4)) true
        ((.s, (s.drop (num pl + 52 + at8 s (num pl + 44))).take 4) :: (.len, (s.drop (num pl + 44)).take 8) :: (.st, (s.drop (num pl + 40)).take 4) ::
          (.mt, (s.drop (num pl + 32)).take 8) :: (.f, (s.drop (num pl)).take 32) :: vs) →
      Tmp le' ((TBASE, .Vptr O.j (ofs (so + (num pl + 52)))) :: (FP, .Vptr O.j (ofs so)) :: ts) → Wp xi ge f judgeB Q e le' m') :
    Wp xi ge f metaB Q e le m := by
  have hpv : Held m (V .pl) 0 pl := h.vs (.pl, pl) hp
  have hle := num_lt pl
  rw [hpl] at hle
  simp only [metaB, seqs]
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_set (h.p C.lay (g _ hR)) ?_
  replace g := g.put FP (.Vptr O.j (ofs so)) h1
  revert g; generalize PTree.set FP (.Vptr O.j (ofs so)) le = le1; intro g
  have hR1 : (R, .Vptr O.r (ofs O.ro)) ∈ (FP, .Vptr O.j (ofs so)) :: ts := .tail _ hR
  have h21 : (((FP, .Vptr O.j (ofs so)) :: ts).map Prod.fst).contains TBASE = false := by
    rw [List.map_cons, List.contains_cons, h2]; rfl
  have h31 : (((FP, .Vptr O.j (ofs so)) :: ts).map Prod.fst).contains (idOf 231) = false := by
    rw [List.map_cons, List.contains_cons, h3]; rfl
  have hw : ∀ m', Wrote O.r O.ro 24 m m' → Exec.evalExpr ge e le1 m' plV = some (.Vlong (lr (num pl))) := fun m' hW =>
    eval_v64 (C.inE.get .pl) (C.gone hpv hW) hpl
  refine wp_move C h (g _ hR1) hn rfl hw fun m2 hs2 => ?_
  refine wp_takes C (g _ hR1) metaL hs2 (by rw [hvs]; decide) (fun m3 _ hs hs3 => ?_) fun m3 so' s' hs hs3 => ?_
  rotate_left
  · refine wp_shortB C hf hs3 (n := []) (fun h => by cases h) g hR1 h31 (fun _ => hret _ hs3.only fun h => hs ⟨rfl, ?_⟩) fun _ h => by cases h
    rw [List.length_drop]; show 52 ≤ _; omega
  have hs : 52 ≤ (s.drop (num pl)).length := hs
  rw [List.length_drop] at hs
  have hs3 : St m₁ V O m3 (so + (num pl + 52)) (s.drop (num pl + 52)) true ((.len, (s.drop (num pl + 44)).take 8) :: (.st, (s.drop (num pl + 40)).take 4) ::
          (.mt, (s.drop (num pl + 32)).take 8) :: (.f, (s.drop (num pl)).take 32) :: vs) := by
    have := hs3
    simp only [got, metaL, List.drop_drop] at this
    rw [← Nat.add_assoc]; exact this
  have hlv : Held m3 (V .len) 0 ((s.drop (num pl + 44)).take 8) := hs3.vs (.len, _) (.head _)
  have hnl : ((s.drop (num pl + 44)).take 8).length = 8 := by simp; omega
  refine wp_shortB C hf hs3 (fun _ => ⟨.head _, hnl⟩) g hR1 h31 (fun hc => hret _ hs3.only fun h => hc ⟨rfl, ?_⟩) fun le2 _ hn2 g => ?_
  · rw [List.length_drop]; show at8 _ _ ≤ _; omega
  have hn2 : at8 s (num pl + 44) ≤ _ := hn2
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_set (hs3.p C.lay (g _ hR1)) ?_
  replace g := g.put TBASE (.Vptr O.j (ofs (so + (num pl + 52)))) h21
  revert g; generalize PTree.set TBASE (.Vptr O.j (ofs (so + (num pl + 52)))) le2 = le3; intro g
  have hR2 := List.Mem.tail (TBASE, val.Vptr O.j (ofs (so + (num pl + 52)))) hR1
  have hw : ∀ m', Wrote O.r O.ro 24 m3 m' → Exec.evalExpr ge e le3 m' lenV = some (.Vlong (lr (at8 s (num pl + 44)))) := fun m' hW =>
    eval_v64 (C.inE.get .len) (C.gone hlv hW) hnl
  refine wp_move C hs3 (g _ hR2) hn2 rfl hw fun m4 hs4 => ?_
  rw [List.drop_drop, Nat.add_assoc] at hs4
  refine wp_takeV (v := .s) C hs4 (g _ hR2) (by simp only [List.map_cons, hvs]; rfl) (fun m5 _ h4 hs5 => ?_) fun m5 ha hs5 _ => ?_
  · apply wp_seq; apply wp_seq; apply wp_skip
    refine wp_if (v := Val.of_bool false) (b := false) (hs5.nok C.lay (g _ hR2)) (by simp [typeof]) (wp_skip ?_)
    rw [List.drop_drop, Nat.add_assoc] at hs5
    have h4 : 4 ≤ (s.drop (num pl + 52 + at8 s (num pl + 44))).length := h4
    rw [List.length_drop] at h4
    exact hq le3 m5 (by omega) hs5 g
  · apply wp_seq; apply wp_seq; apply wp_skip
    refine wp_if (v := Val.of_bool true) (b := true) (hs5.nok C.lay (g _ hR2)) (by simp [typeof]) (wp_ret0 hf (hret _ hs5.only fun h => ?_))
    have ha : ¬ 4 ≤ (s.drop (num pl + 52 + at8 s (num pl + 44))).length := by simpa [after, Vr.size] using ha
    rw [List.length_drop] at ha; omega
end

end Homeros.Reader
