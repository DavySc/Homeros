import HomerosProof.JHead

/-! # `journal_base` (src/file/journal.c, with the sum taken before the write) -/

namespace Homeros.Reader

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

variable {xi : ExternalCalls} {ge : genv} {f : function} {Q : Post} {e : env} {le : temp_env} {m m' : mem}

abbrev idE (i : Nat) (t : type) : expr := .Efield (.Ederef (tmp 35 (tptr tId)) tId) (idOf i) t
abbrev putF (k : Int) (a : expr) : statement := skip1 (.Sassign (at_ fvE (ci k tint)) a)
abbrev lenAt : statement := .Ssequence (skip1 (.Scall (some (idOf 224)) (.Evar (idOf 91) (tfun [tptr tschar] tulong)) [nameE])) (.Sassign (.Evar PL tulong) (tmp 224 tulong))
abbrev lenTx : statement := .Ssequence (skip1 (.Scall (some (idOf 225)) (.Evar (idOf 132) (tfun [tptr tT] tulong)) [tmp 33 (tptr tT)])) (.Sassign (.Evar NV tulong) (tmp 225 tulong))

kernel_rfl jbase_body : jr.body.journal_base = .Ssequence (skip1 (.Sifthenelse (jf 16 tint) (retS (ci 0 tint)) .Sskip)) (.Ssequence lenAt (.Ssequence (putF 0 (.Ecast (idE 9 tint) tulong)) (.Ssequence (putF 1 (idE 10 tulong))
  (.Ssequence (putF 2 (idE 11 tulong)) (.Ssequence (putF 3 (idE 12 tulong)) (.Ssequence (skip1 (.Sassign (.Evar MT tlong) (idE 13 tlong))) (.Ssequence (skip1 (.Sassign (.Evar ST tuint) (tmp 40 tuint))) (.Ssequence lenTx (headS writeJ)))))))))

theorem jbase_label (k : cont) : find_label FAIL jr.body.journal_base k = some (failJ, .Kseq failR k) := by rw [jbase_body]; rfl

/-- A file's identity: whether it is there, its device, number, size and time. -/
structure Ident where
  (there dev ino size time : Nat)
structure Ident.Ok (d : Ident) : Prop where
  there : d.there < 2 ^ 31
  dev : d.dev < 2 ^ 64
  ino : d.ino < 2 ^ 64
  size : d.size < 2 ^ 64
  time : d.time < 2 ^ 64
def Ident.four (d : Ident) : List UInt8 := Homeros.le 8 d.there ++ (Homeros.le 8 d.dev ++ (Homeros.le 8 d.ino ++ Homeros.le 8 d.size))
structure IdAt (m : mem) (b : block) (o : Nat) (d : Ident) : Prop where
  there : Mem.load .Mint32 m b (zOfInt (o + 0 : Nat)) = some (.Vint (ir d.there))
  dev : Mem.load .Mint64 m b (zOfInt (o + 8 : Nat)) = some (.Vlong (lr d.dev))
  ino : Mem.load .Mint64 m b (zOfInt (o + 16 : Nat)) = some (.Vlong (lr d.ino))
  size : Mem.load .Mint64 m b (zOfInt (o + 24 : Nat)) = some (.Vlong (lr d.size))
  time : Mem.load .Mint64 m b (zOfInt (o + 32 : Nat)) = some (.Vlong (lr d.time))
  fit : o + 40 < 2 ^ 64

/-- A base's bytes: the head, the text, the sum. -/
def baseH (p : List UInt8) (d : Ident) (st n : Nat) : List UInt8 := MAG ++ (Homeros.le 8 p.length ++ (p ++ (d.four ++ (Homeros.le 8 d.time ++ (Homeros.le 4 st ++ Homeros.le 8 n)))))
def baseB (p : List UInt8) (d : Ident) (st : Nat) (tx : List UInt8) : List UInt8 := baseH p d st tx.length ++ restB (baseH p d st tx.length) tx

/-- `journal_base`: nothing when there is a base; else the journal is cut at its length and the base is written behind it,
and it gives 0; or it gives -1 and the journal is as long as it was, what was written of the base cut off if the system would. -/
def jbaseSpec (O : Os xi ge) (T : TextLib xi ge) (jb : block) (x : Jr) (g xb ib : block) (io : Nat) (p y tx : List UInt8) (d : Ident) (st : Nat) : FunSpec where
  pre args m := args = [.Vptr jb (ofs 0), .Vptr xb (ofs 0), .Vint (ir st), .Vptr ib (ofs io)] ∧ Jown O m jb x ∧ Names O ge m g jb p y ∧ T.Is m xb tx ∧ IdAt m ib io d ∧ d.Ok ∧
    (∀ b, T.foot m xb b → Mem.valid_block m b ∧ b ≠ O.sig ∧ b ≠ O.err ∧ b ≠ jb) ∧ Mem.valid_block m O.sig ∧ Mem.valid_block m O.err ∧ st < 2 ^ 32 ∧ tx.length < 2 ^ 63
  post _ m t v m' := Thru (fun _ => False) (JW O jb) m m' ∧
    if x.based then v = .Vint (ir 0) ∧ O.ops x.fd t = [] ∧ Jown O m' jb x
    else (v = .Vint (ir 0) ∧ (∃ ws : List (List UInt8), O.ops x.fd t = .cut x.len :: ws.map .write ∧ ws.flatten = baseB p d st tx) ∧
        ∃ ms, Jown O m' jb { x with based := true, len := x.len + (baseB p d st tx).length, dirty := true, ms := ms }) ∨
      (v = .Vint (ir (-1)) ∧ O.ops x.fd t = [] ∧ Jown O m' jb x) ∨
      (v = .Vint (ir (-1)) ∧ (∃ ws : List (List UInt8), ws.flatten <+: baseB p d st tx ∧ ws.flatten.length < (baseB p d st tx).length ∧
          (O.ops x.fd t = .cut x.len :: (ws.map .write ++ [.cut x.len]) ∨ O.ops x.fd t = .cut x.len :: ws.map .write)) ∧
        ∃ d' ms, Jown O m' jb { x with dirty := d', ms := ms } ∧ (x.dirty = true → d' = true))

theorem jbase_ok (O : Sys xi ge) (T : TextLib xi ge) (hl : VLayout ge) (hj : JLayout ge) (hi : IdLayout ge) (ha : appendFn O.toOs) (hs : sumsFn xi ge) (hr : readFn T) (hst : sumFn xi ge) (hh : hashFn xi ge) (hn : lenFn xi ge)
    (jb : block) (x : Jr) (g xb ib : block) (io : Nat) (p y tx : List UInt8) (d : Ident) (st : Nat) : Satisfies xi ge (.Internal jr.fn.journal_base) (jbaseSpec O.toOs T jb x g xb ib io p y tx d st) := by
  let le0 := PTree.set (idOf 35) (.Vptr ib (ofs io)) (PTree.set (idOf 40) (.Vint (ir st)) (PTree.set TX (.Vptr xb (ofs 0)) (PTree.set JJ (.Vptr jb (ofs 0)) (create_undef_temps jr.fn.journal_base.fn_temps))))
  have hnd : (jr.fn.journal_base.fn_vars.map Prod.fst).Nodup := by decide
  refine satisfies_internal (Entry := fun _ m₀ e le m => Entered ge m₀ jr.fn.journal_base.fn_vars empty_env e m ∧ le = le0) ?_ ?_
  · rintro args m ⟨rfl, -⟩
    obtain ⟨e, m1, ha, h⟩ := enter ge jr.fn.journal_base.fn_vars m empty_env hnd
    exact ⟨e, le0, m1, ⟨norepet_of_nodup hnd, norepet_of_nodup (by decide), fun x y hx hy => (by decide : ∀ x ∈ _, ∀ y ∈ _, x ≠ y) x hx y hy, ha, rfl⟩, h, rfl⟩
  rintro args m₀ ⟨rfl, G, M, hT, hI, hd, hft, hsig, herr, hst32, hsh⟩
  rw [triple_iff_wp]
  rintro e le m₁ ⟨hE, rfl⟩
  obtain ⟨V, L⟩ := lcl hE hnd
  have vj : Mem.valid_block m₀ jb := valid_room G.room (by omega)
  have B : BE O T jr.fn.journal_base jb xb tx m₀ e m₁ V := ⟨L, vj, hsig, herr, hT, hft, rfl, fun k => by rw [jr.fn.journal_base.fn_body_eq]; exact jbase_label k, hj, hl, ha⟩
  have g0 : PTree.get JJ le0 = some (.Vptr jb (ofs 0)) := by simp (config := {decide := true}) only [le0, temps_gso, temps_gss]
  have gX0 : PTree.get TX le0 = some (.Vptr xb (ofs 0)) := by simp (config := {decide := true}) only [le0, temps_gso, temps_gss]
  have gS0 : PTree.get (idOf 40) le0 = some (.Vint (ir st)) := by simp (config := {decide := true}) only [le0, temps_gso, temps_gss]
  have gI0 : PTree.get (idOf 35) le0 = some (.Vptr ib (ofs io)) := temps_gss _ _ _
  have ej : ∀ {le1 m1}, PTree.get JJ le1 = some (.Vptr jb (ofs 0)) → Exec.evalExpr ge e le1 m1 jE = some (.Vptr jb (ofs 0)) := fun h => by simp only [Exec.evalExpr, h]; rfl
  have G1 : Jown O.toOs m₁ jb x := ⟨G.j.keep hE.only fun _ _ h => h, G.room.keep hE.only, G.js, G.je⟩
  rw [jr.fn.journal_base.fn_body_eq, jbase_body]
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_if (v := Val.of_bool x.based) (b := x.based) ((eval_fld hj.based rfl (ej g0) rfl (by omega)).trans G1.j.based) (by simp [typeof]) ?_
  cases hb : x.based with
  | true =>
    obtain ⟨m3, h1, h2, h3⟩ := L.leave (Only.refl (Loc bvs V (JW O.toOs jb)) m₁)
    refine wp_ret (i := ir 0) rfl (by simp only [Exec.evalExpr]) rfl ⟨m3, h1, h3, ?_⟩
    rw [ite_eq_left hb]
    exact ⟨rfl, by simp only [O.app, O.nil, List.append_nil], G1.leave vj (valid_room G1.room (by omega)) h2⟩
  | false =>
  apply wp_skip
  -- only variables are written until the head is ready
  let LW : block → Z → Prop := fun b _ => ∃ z ∈ bvs, b = V z.1
  have toL : ∀ {x o n b i}, x ∈ bvs → Span (V x.1) o n b i → LW b i := fun hx h => ⟨_, hx, h.1⟩
  have ne : ∀ {x y}, x ∈ bvs → y ∈ bvs → x.1 ≠ y.1 → V x.1 ≠ V y.1 := fun hx hy h h' => h (L.inj _ hx _ hy h')
  have toB : ∀ {m}, Only LW m₁ m → Only (BW O.toOs jb V) m₁ m := fun w => w.mono fun _ _ h => .inl h
  have old : ∀ {m c b o v}, Only LW m₁ m → Mem.load c m₀ b (zOfInt (o : Nat)) = some v → Mem.load c m b (zOfInt (o : Nat)) = some v := fun {m c b o v} w h =>
    w.load (n := (intOfZ (size_chunk c)).toNat) (hE.only.load (n := (intOfZ (size_chunk c)).toNat) h (by cases c <;> rfl) fun _ _ h => h) (by cases c <;> rfl) fun _ _ ⟨_, hz, hh⟩ => L.old (valid_load h) hz hh.symm
  have hfit := hI.fit
  -- the name's length
  apply wp_seq; apply wp_seq
  refine wp_calls (hn jb 4136 p y) (L.none _ (by decide)) (args1 (eval_fldA M.fld rfl (ej g0)) rfl) ⟨rfl, M.name.only hE.only fun _ _ h => h, M.str⟩ ?_
  rintro _ _ m1' ⟨rfl, hm, rfl⟩
  obtain rfl : m₁ = m1' := hm.symm
  have hpsh := M.short
  refine wp_vset (n := 8) (v := .Vlong (lr p.length)) (L.get _ iPL) rfl rfl (L.room (Only.refl LW _) iPL rfl) (eval_tmp (got_call _ _ _)) rfl fun m2 w2 l2 => ?_
  have h2 := Held.of_store64 (by omega) l2
  have W2 : Only LW m₁ m2 := w2.mono fun _ _ => toL iPL
  have g1 : ∀ {i v}, PTree.get i le0 = some v → i ≠ idOf 224 → PTree.get i (set_opttemp (some (idOf 224)) (.Vlong (lr p.length)) le0) = some v := fun h h1 => (temps_gso _ _ h1).trans h
  have gJ := g1 g0 (by decide); have gX := g1 gX0 (by decide); have gS := g1 gS0 (by decide); have gI := g1 gI0 (by decide)
  show Wp xi ge _ _ _ e (set_opttemp (some (idOf 224)) (Common.Values.val.Vlong (lr p.length)) le0) m2
  clear g1
  revert gJ gX gS gI
  generalize set_opttemp (some (idOf 224)) (Common.Values.val.Vlong (lr p.length)) le0 = le1
  intro gJ gX gS gI
  have ei : ∀ {m}, Exec.evalExpr ge e le1 m (.Ederef (tmp 35 (tptr tId)) tId) = some (.Vptr ib (ofs io)) := by intro m; simp only [Exec.evalExpr, gI]; rfl
  -- the identity
  have rF : ∀ {m}, Only LW m₁ m → Room m (V FV) 0 (8 * 4) := fun w => L.room w iFV rfl
  apply wp_seq
  refine wp_put64 (k := 0) (K := 4) (n := d.there) (w := .Vlong (lr d.there)) (L.get _ iFV) (by omega) (by omega) (rF W2) (eval_cast ((eval_fld hi.f0 rfl ei rfl (by omega)).trans (old W2 hI.there)) ?_) rfl (by have := hd.there; omega) fun m3 w3 h3 => ?_
  · refine (rfl : _ = some (Common.Values.val.Vlong (cast_int_long .Signed (ir d.there)))).trans ?_
    rw [cast_int_long_ir (show InInt (d.there : Int) by have := hd.there; omega)]
  have W3 := W2.trans (w3.mono fun _ _ => toL iFV)
  apply wp_seq
  refine wp_put64 (k := 1) (K := 4) (n := d.dev) (w := .Vlong (lr d.dev)) (L.get _ iFV) (by omega) (by omega) (rF W3) ((eval_fld hi.f1 rfl ei rfl (by omega)).trans (old W3 hI.dev)) rfl hd.dev fun m4 w4 h4 => ?_
  have W4 := W3.trans (w4.mono fun _ _ => toL iFV)
  apply wp_seq
  refine wp_put64 (k := 2) (K := 4) (n := d.ino) (w := .Vlong (lr d.ino)) (L.get _ iFV) (by omega) (by omega) (rF W4) ((eval_fld hi.f2 rfl ei rfl (by omega)).trans (old W4 hI.ino)) rfl hd.ino fun m5 w5 h5 => ?_
  have W5 := W4.trans (w5.mono fun _ _ => toL iFV)
  apply wp_seq
  refine wp_put64 (k := 3) (K := 4) (n := d.size) (w := .Vlong (lr d.size)) (L.get _ iFV) (by omega) (by omega) (rF W5) ((eval_fld hi.f3 rfl ei rfl (by omega)).trans (old W5 hI.size)) rfl hd.size fun m6 w6 h6 => ?_
  have W6 := W5.trans (w6.mono fun _ _ => toL iFV)
  have hF : Held m6 (V FV) 0 d.four := by
    refine Held.append (((h3.only w4 fun i hi hs => ?_).only w5 fun i hi hs => ?_).only w6 fun i hi hs => ?_) (Held.append ((h4.only w5 fun i hi hs => ?_).only w6 fun i hi hs => ?_) (Held.append (h5.only w6 fun i hi hs => ?_) h6))
    all_goals (have := hi.1; have := hi.2; have := hs.2.1; have := hs.2.2; simp only [le_length] at *; omega)
  have wf : Only (Span (V FV) 0 32) m2 m6 := by
    refine (w3.mono ?_).trans ((w4.mono ?_).trans ((w5.mono ?_).trans (w6.mono ?_))) <;> exact fun b i h => ⟨h.1, by have := h.2.1; omega, by have := h.2.2; omega⟩
  have p6 := h2.only wf fun _ _ hs => ne iPL iFV (by decide) hs.1
  -- the time and the state
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_vset (n := 8) (v := .Vlong (lr d.time)) (L.get _ iMT) rfl rfl (L.room W6 iMT rfl) ((eval_fld hi.f4 rfl ei rfl (by omega)).trans (old W6 hI.time)) rfl fun m7 w7 l7 => ?_
  have h7 := Held.of_store64 hd.time l7
  have W7 := W6.trans (w7.mono fun _ _ => toL iMT)
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_vset (n := 4) (v := .Vint (ir st)) (L.get _ iST) rfl rfl (L.room W7 iST rfl) (eval_tmp gS) rfl fun m8 w8 l8 => ?_
  have h8 := Held.of_store32 hst32 l8
  have W8 := W7.trans (w8.mono fun _ _ => toL iST)
  -- the text's length
  apply wp_seq; apply wp_seq
  refine wp_calls (T.len xb tx) (L.none _ (by decide)) (args1 (eval_tmp gX) rfl) ⟨rfl, (B.text (toB W8)).1⟩ ?_
  rintro _ _ m8' ⟨rfl, hm, rfl⟩
  obtain rfl : m8 = m8' := hm.symm
  refine wp_vset (n := 8) (v := .Vlong (lr tx.length)) (L.get _ iNV) rfl rfl (L.room W8 iNV rfl) (eval_tmp (got_call _ _ _)) rfl fun m9 w9 l9 => ?_
  have h9 := Held.of_store64 (by omega) l9
  have W9 := W8.trans (w9.mono fun _ _ => toL iNV)
  have W9' := toB W9
  have G9 : Jown O.toOs m9 jb x := ⟨G1.j.keep W9 fun _ _ ⟨_, hz, hh⟩ => L.old vj hz hh.symm, G1.room.keep W9, G.js, G.je⟩
  have hcat : cat (hps V g jb p d.four d.time st tx.length) = baseH p d st tx.length := by simp [cat, baseH]
  have hfour : d.four.length = 32 := by simp only [Ident.four, List.length_append, le_length]
  refine wp_jhead B hs M hfour ((temps_gso _ _ (by decide)).trans gX) ((temps_gso _ _ (by decide)).trans gJ) W9' G9 (((p6.only w7 fun _ _ hs => ne iPL iMT (by decide) hs.1).only w8 fun _ _ hs => ne iPL iST (by decide) hs.1).only w9 fun _ _ hs => ne iPL iNV (by decide) hs.1)
    (((hF.only w7 fun _ _ hs => ne iFV iMT (by decide) hs.1).only w8 fun _ _ hs => ne iFV iST (by decide) hs.1).only w9 fun _ _ hs => ne iFV iNV (by decide) hs.1)
    ((h7.only w8 fun _ _ hs => ne iMT iST (by decide) hs.1).only w9 fun _ _ hs => ne iMT iNV (by decide) hs.1) (h8.only w9 fun _ _ hs => ne iST iNV (by decide) hs.1) h9 fun le2 m10 R => ?_
  have back : ∀ {m z}, Only (BW O.toOs jb V) m₁ m → Jown O.toOs m jb z → ∃ m3, Mem.free_list m (blocks_of_env ge e) = some m3 ∧ Thru (fun _ => False) (JW O.toOs jb) m₀ m3 ∧ Jown O.toOs m3 jb z := fun w J => by
    obtain ⟨m3, h1, h2, h3⟩ := L.leave w
    exact ⟨m3, h1, h3, J.leave vj (valid_room J.room (by omega)) h2⟩
  refine wp_write B hr hst hh hsh R (fun t m' w ho J => ?_) fun t ho => ⟨fun t' m' d' ms w J ⟨ws, h1, h2⟩ hd' => ?_, fun t' m' d' ms w J hdy ⟨ws, h1, h2, h3⟩ => ?_⟩
  · obtain ⟨m3, h1, h2, h3⟩ := back w J
    refine ⟨m3, h1, h2, ?_⟩
    rw [ite_eq_right (by rw [hb]; decide)]
    exact .inr (.inl ⟨rfl, by simp only [O.app, O.nil, List.append_nil, List.nil_append, ho], h3⟩)
  · obtain ⟨m3, h4, h5, h6⟩ := back w J
    refine ⟨m3, h4, h5, ?_⟩
    rw [ite_eq_right (by rw [hb]; decide)]
    rw [hcat] at h2 h6
    subst hd'
    exact .inl ⟨rfl, ⟨ws, by simp only [O.app, O.nil, List.append_nil, List.nil_append, ho, h1, List.singleton_append], h2⟩, ms, h6⟩
  · obtain ⟨m3, h4, h5, h6⟩ := back w J
    refine ⟨m3, h4, h5, ?_⟩
    rw [ite_eq_right (by rw [hb]; decide)]
    rw [hcat] at h1 h2
    exact .inr (.inr ⟨rfl, ⟨ws, h1, h2, h3.imp (fun h => by simp only [O.app, O.nil, List.append_nil, List.nil_append, ho, h, List.singleton_append]) fun h => by simp only [O.app, O.nil, List.append_nil, List.nil_append, ho, h, List.singleton_append]⟩, d', ms, h6, hdy⟩)

#print axioms jbase_ok

end Homeros.Reader
