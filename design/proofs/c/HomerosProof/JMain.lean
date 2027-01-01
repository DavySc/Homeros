import HomerosProof.JGoes

/-! # The program that keeps a journal

`main` (at the end of jr.c) asks the world what to do and calls the journal's function for it, until there is nothing
more.  `World`: what the world must be like; it is told nothing but what the program's calls tell it. -/

namespace Homeros.Reader

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

abbrev tTold : type := .Tstruct (idOf 31) at0
abbrev cV : ident := idOf 92
abbrev cf (i : Nat) (t : type) : expr := .Efield (.Evar cV tTold) (idOf i) t
abbrev opT : expr := .Etempvar (idOf 203) tint
abbrev isOp (n : Int) (a b : statement) : statement := skip1 (.Sifthenelse (.Ebinop .Oeq opT (ci n tint) tint) a b)
abbrev callJ (i : ident) (ts : List type) (r : type) (as : List expr) : statement := skip1 (.Scall none (.Evar i (tfun ts r)) as)
abbrev turnS : statement := isOp 1 (callJ jr.id.journal_edit [tptr tJ, tulong, tulong, tptr tschar, tulong, tuint] tint [cf 32 (tptr tJ), cf 36 tulong, cf 37 tulong, cf 39 (tptr tschar), cf 38 tulong, cf 40 tuint])
  (isOp 2 (callJ jr.id.journal_base [tptr tJ, tptr tT, tuint, tptr tId] tint [cf 32 (tptr tJ), cf 33 (tptr tT), cf 40 tuint, .Eaddrof (cf 35 tId) (tptr tId)])
    (isOp 3 (callJ jr.id.journal_saved [tptr tJ] .Tvoid [cf 32 (tptr tJ)]) (callJ jr.id.journal_sync [tptr tJ] tint [cf 32 (tptr tJ)])))
abbrev askS : statement := .Ssequence (.Ssequence (.Ssequence (skip1 (.Scall (some (idOf 224)) (.Evar jr.id.told (tfun [tptr tTold] tint)) [.Eaddrof (.Evar cV tTold) (tptr tTold)]))
  (.Sset (idOf 225) (.Ecast (tmp 224 tint) tint))) (.Sset (idOf 203) (tmp 225 tint))) (.Sifthenelse (tmp 225 tint) .Sskip .Sbreak)
kernel_rfl main_body' : jr.body.main = .Ssequence (.Ssequence (.Sloop (.Ssequence askS turnS) .Sskip) (retS (ci 0 tint))) (retS (ci 0 tint))

structure TLayout (ge : genv) : Prop where
  j : Fld ge tTold (idOf 32) 0
  t : Fld ge tTold (idOf 33) 8
  id : Fld ge tTold (idOf 35) 16
  pos : Fld ge tTold (idOf 36) 56
  ndel : Fld ge tTold (idOf 37) 64
  nins : Fld ge tTold (idOf 38) 72
  ins : Fld ge tTold (idOf 39) 80
  state : Fld ge tTold (idOf 40) 88
  size : sizeof ge.genv_cenv tTold = zOfInt 96

variable {xi : ExternalCalls} {ge : genv}

/-- Where things are: the journal, the text, `MAGIC`, the world's own memory; the directory's name, and what lies behind the file's. -/
structure Where where
  (jb xb g scr : block)
  (dn y : Bytes)

/-- The memory between two calls: the journal is `x`, it is of `file`, there is a text; `todo` is what the world will still ask. -/
structure Idle (O : Sys xi ge) (T : TextLib xi ge) (file : Bytes) (W : Where) (todo : mem → Now → List Cmd → Prop) (cb : block) (m : mem) (x : Jr) (w : Now) (cs : List Cmd) : Prop where
  own : Jown O.toOs m W.jb x
  names : Names O.toOs ge m W.g W.jb file W.y
  gv : Mem.valid_block m W.g
  dir : Held m W.jb 40 (W.dn ++ [0])
  dir0 : 0 ∉ W.dn
  text : ∃ s, T.Is m W.xb s
  foot : ∀ b, T.foot m W.xb b → Mem.valid_block m b ∧ b ≠ O.sig ∧ b ≠ O.err ∧ b ≠ W.jb
  sig : Mem.valid_block m O.sig
  err : Room m O.err 0 4
  scr : Mem.valid_block m W.scr ∧ W.scr ≠ O.sig ∧ W.scr ≠ O.err ∧ W.scr ≠ W.jb
  todo : todo m w cs
  away : cb ≠ W.jb ∧ cb ≠ W.g ∧ cb ≠ O.sig ∧ cb ≠ O.err ∧ cb ≠ W.scr ∧ ¬ T.foot m W.xb cb

/-- What is asked, in the variable `c` in block `cb`; the text is the one before the change. -/
structure Asked (O : Sys xi ge) (T : TextLib xi ge) (W : Where) (cb : block) (m : mem) (w : Now) (c : Cmd) (v : val) : Prop where
  j : Mem.load Mptr m cb (zOfInt (0 + 0 : Nat)) = some (.Vptr W.jb (ofs 0))
  t : Mem.load Mptr m cb (zOfInt (0 + 8 : Nat)) = some (.Vptr W.xb (ofs 0))
  text : T.Is m W.xb w.tx
  what : match c with
    | .edit p n i s => v = .Vint (ir 1) ∧ Mem.load .Mint64 m cb (zOfInt (0 + 56 : Nat)) = some (.Vlong (lr p)) ∧ Mem.load .Mint64 m cb (zOfInt (0 + 64 : Nat)) = some (.Vlong (lr n)) ∧
        Mem.load .Mint64 m cb (zOfInt (0 + 72 : Nat)) = some (.Vlong (lr i.length)) ∧ Mem.load .Mint32 m cb (zOfInt (0 + 88 : Nat)) = some (.Vint (ir s)) ∧
        ∃ ip, Mem.load Mptr m cb (zOfInt (0 + 80 : Nat)) = some ip ∧ PcOk m ⟨ip, i⟩ ∧ Loose (JW O.toOs W.jb) ⟨ip, i⟩
    | .base => v = .Vint (ir 2) ∧ IdAt m cb 16 w.d ∧ Mem.load .Mint32 m cb (zOfInt (0 + 88 : Nat)) = some (.Vint (ir w.st))
    | .saved _ => v = .Vint (ir 3)
    | .sync => v = .Vint (ir 4)

/-- The world: from the start (`init`) it asks for `cmds`, one by one; it keeps the text, and leaves the journal and its file alone. -/
structure World (O : Sys xi ge) (T : TextLib xi ge) (file : Bytes) (w₀ : Now) (cmds : List Cmd) (init : block → mem → Prop) where
  W : Where
  x₀ : Jr
  new : x₀.based = false ∧ x₀.len = 0 ∧ x₀.dur = 0 ∧ x₀.dirty = false
  todo : mem → Now → List Cmd → Prop
  keep : ∀ {m m' w cs}, todo m w cs → Mem.unchanged_on (fun b _ => b = W.scr) m m' → todo m' w cs
  told : ∀ cb x w cs, Calls xi ge jr.id.told [tptr tTold] tint
    { pre := fun args m => args = [.Vptr cb (ofs 0)] ∧ Own m cb (zOfInt 96) ∧ (init cb m ∧ x = x₀ ∧ w = w₀ ∧ cs = cmds ∨ Idle O T file W todo cb m x w cs)
      post := fun _ _ t v m' => (∀ fd, O.ops fd t = []) ∧ Own m' cb (zOfInt 96) ∧ match cs with
        | [] => v = .Vint (ir 0)
        | c :: cs => Idle O T file W todo cb m' x (c.next w) cs ∧ Asked O T W cb m' w c v }

/-- What is so once the program has ended: of every moment, and of the end. -/
structure Evening (O : Sys xi ge) (file : Bytes) (w₀ : Now) (cmds : List Cmd) (fd : Nat) (t : trace) : Prop where
  moments : ∀ d, Seen [] (O.ops fd t) d → Moment file w₀ cmds d
  end_ : ∃ w P ok, Goes file w₀ cmds w P ok ∧ P.s.disk = doneBy [] (O.ops fd t)

theorem Can.of {file} : ∀ {cs rest : List Cmd} {w : Now}, Can file (cs ++ rest) w → Can file rest (cs.foldl (fun w c => c.next w) w)
  | [], _, _, h => h
  | _ :: cs, _, _, h => Can.of (cs := cs) h.2.2

theorem Goes.at_ {file w₀ cs w P ok} (h : Goes file w₀ cs w P ok) : w = cs.foldl (fun w c => c.next w) w₀ := by
  induction h with
  | start => rfl
  | call _ _ _ _ _ _ _ _ _ _ _ _ _ ih => rw [List.foldl_append, ← ih]; rfl

section
variable {O : Sys xi ge} {T : TextLib xi ge} {file : Bytes} {W : Where} {todo : mem → Now → List Cmd → Prop} {cb : block} {m m' : mem} {x x' : Jr} {w : Now} {cs : List Cmd}

/-- The journal's functions leave the rest of the world alone. -/
theorem Idle.thru (keep : ∀ {m m' w cs}, todo m w cs → Mem.unchanged_on (fun b _ => b = W.scr) m m' → todo m' w cs) (h : Idle O T file W todo cb m x w cs) (w' : Thru (fun _ => False) (JW O.toOs W.jb) m m') (hj : Jown O.toOs m' W.jb x') : Idle O T file W todo cb m' x' w cs := by
  have vj : Mem.valid_block m W.jb := valid_room h.own.room (by omega)
  have hi : ∀ {o s}, 40 ≤ o → Held m W.jb o s → Held m' W.jb o s := fun {o s} ho hh => hh.keep w'.rest fun i hi => ⟨vj, id, fun h' => h'.elim h.own.js fun h' => h'.elim h.own.je fun h' => by have := h'.2.2; have := hi.1; omega⟩
  obtain ⟨s, hs⟩ := h.text
  have ht := T.keep hs (Mem.unchanged_on_implies _ _ _ _ w'.rest fun b i hf _ => ⟨(h.foot b hf).1, id, fun h' => h'.elim (h.foot b hf).2.1 fun h' => h'.elim (h.foot b hf).2.2.1 fun h' => (h.foot b hf).2.2.2 h'.1⟩)
  exact ⟨hj, { h.names with mag := w'.held h.names.mag h.gv id fun i h' => h'.elim h.names.gs fun h' => h'.elim h.names.ge_ fun h' => h.names.gj h'.1, name := hi (by omega) h.names.name }, w'.valid h.gv, hi (by omega) h.dir, h.dir0,
    ⟨s, ht.1⟩, fun b hb => ⟨w'.valid (h.foot b ((ht.2 b).1 hb)).1, (h.foot b ((ht.2 b).1 hb)).2⟩, w'.valid h.sig, w'.room h.err (valid_room h.err (by omega)) id, ⟨w'.valid h.scr.1, h.scr.2⟩,
    keep h.todo (Mem.unchanged_on_implies _ _ _ _ w'.rest fun b i hb _ => by subst hb; exact ⟨h.scr.1, id, fun h' => h'.elim h.scr.2.1 fun h' => h'.elim h.scr.2.2.1 fun h' => h.scr.2.2.2 h'.1⟩),
    ⟨h.away.1, h.away.2.1, h.away.2.2.1, h.away.2.2.2.1, h.away.2.2.2.2.1, fun h' => h.away.2.2.2.2.2 ((ht.2 _).1 h')⟩⟩

theorem Only.thru {W : block → Z → Prop} (h : Only W m m') : Thru (fun _ => False) W m m' :=
  ⟨Mem.unchanged_on_implies _ _ _ _ h.rest fun _ _ h _ => h.2.2, fun _ _ _ _ _ _ h' => h.perm _ _ _ _ h'⟩
end

/-! ## `main` -/

structure Funs (O : Sys xi ge) (T : TextLib xi ge) : Prop where
  lay : TLayout ge
  edit : ∀ jb x ip ins pos ndel st, Calls xi ge jr.id.journal_edit [tptr tJ, tulong, tulong, tptr tschar, tulong, tuint] tint (editSpec O.toOs jb x ip ins pos ndel st)
  base : ∀ jb x g xb ib io p y tx d st, Calls xi ge jr.id.journal_base [tptr tJ, tptr tT, tuint, tptr tId] tint (jbaseSpec O.toOs T jb x g xb ib io p y tx d st)
  saved : ∀ jb x, Calls xi ge jr.id.journal_saved [tptr tJ] .Tvoid (savedSpec O.toOs jb x)
  sync : ∀ jb x name, Calls xi ge jr.id.journal_sync [tptr tJ] tint (syncSpec O.toOs jb x name)

section
variable {O : Sys xi ge} {T : TextLib xi ge} {file : Bytes} {w₀ : Now} {cmds : List Cmd} {init : block → mem → Prop}

/-- Between two calls. -/
structure Turn' (D : World O T file w₀ cmds init) (cb : block) (n : Nat) (t : trace) (m : mem) (cs rest : List Cmd) (P : Journal.P) (ok : Bool) (x : Jr) (w : Now) : Prop where
  n : n = rest.length
  all : cmds = cs ++ rest
  goes : Goes file w₀ cs w P ok
  rel : Rel x P
  fd : x.fd = D.x₀.fd
  disk : P.s.disk = doneBy [] (O.ops D.x₀.fd t)
  seen : ∀ d, Seen [] (O.ops D.x₀.fd t) d → Moment file w₀ cmds d
  own : Own m cb (zOfInt 96)
  mem : init cb m ∧ x = D.x₀ ∧ w = w₀ ∧ rest = cmds ∨ Idle O T file D.W D.todo cb m x w rest

theorem eval_c {e : env} {le : temp_env} {m : mem} {cb : block} (h : PTree.get cV e = some (cb, tTold)) : Exec.evalExpr ge e le m (.Evar cV tTold) = some (.Vptr cb (ofs 0)) := by
  simp only [Exec.evalExpr, Exec.lvalOfVar, h]; rfl

theorem main_ok (F : Funs O T) (D : World O T file w₀ cmds init) (hw : w₀.Ok file) (hc : Can file cmds w₀) : Satisfies xi ge (.Internal jr.fn.main)
    { pre := fun args m => args = [] ∧ ∀ cb m₁, Mem.alloc m .Z0 (zOfInt 96) = (m₁, cb) → init cb m₁
      post := fun _ _ t v _ => v = .Vint (ir 0) ∧ Evening O file w₀ cmds D.x₀.fd t } := by
  let le0 := create_undef_temps jr.fn.main.fn_temps
  have hnd : (jr.fn.main.fn_vars.map Prod.fst).Nodup := by decide
  refine satisfies_internal (Entry := fun _ m₀ e le m => (Entered ge m₀ jr.fn.main.fn_vars empty_env e m ∧ ∀ cb t, PTree.get cV e = some (cb, t) → Mem.alloc m₀ .Z0 (zOfInt 96) = (m, cb)) ∧ le = le0) ?_ ?_
  · rintro args m ⟨rfl, -⟩
    obtain ⟨e, m1, ha, h⟩ := enter ge jr.fn.main.fn_vars m empty_env hnd
    refine ⟨e, le0, m1, ⟨norepet_of_nodup hnd, norepet_of_nodup (by decide), fun _ _ hx => (by cases hx), ha, rfl⟩, ⟨h, fun cb t hg => ?_⟩, rfl⟩
    cases ha with | cons _ _ _ _ _ m2 b _ _ hal ha =>
    cases ha with | nil =>
    obtain ⟨rfl, -⟩ := Prod.mk.inj (Option.some.inj ((PTree.gss _ _ _).symm.trans hg))
    rw [← F.lay.size]; exact hal
  rintro args m₀ ⟨rfl, hinit⟩
  rw [triple_iff_wp]
  rintro e le m₁ ⟨⟨hE, hal⟩, rfl⟩
  obtain ⟨V, L⟩ := lcl hE hnd
  have iC : (cV, tTold) ∈ jr.fn.main.fn_vars := .head _
  have gC := L.get _ iC
  have oC := L.own _ iC
  have nC := L.new _ iC
  rw [F.lay.size] at oC
  revert gC oC nC
  generalize V cV = cb
  intro gC oC nC
  have en : ∀ i, i ≠ cV → PTree.get i e = none := fun i h => L.none i (fun hm => h (List.mem_singleton.1 hm))
  -- the block of `c` can be freed at the end
  have free : ∀ {m}, Own m cb (zOfInt 96) → ∃ m', Mem.free_list m (blocks_of_env ge e) = some m' := fun {m} h => by
    obtain ⟨m', h1, -⟩ := leave L.ent m fun i b t hi => by
      by_cases hic : i = cV
      · subst hic; rw [gC] at hi; cases hi; rw [F.lay.size]; exact h
      · rw [en i hic] at hi; cases hi
    exact ⟨m', h1⟩
  rw [jr.fn.main.fn_body_eq, main_body']
  apply wp_seq; apply wp_seq
  refine wp_loop (I := fun n t e' _ m => e' = e ∧ ∃ cs rest P ok x w, Turn' D cb n t m cs rest P ok x w)
    (J := fun n t e' _ m => e' = e ∧ ∃ n' < n, ∃ cs rest P ok x w, Turn' D cb n' t m cs rest P ok x w) ?_ ?_ (n := cmds.length)
    ⟨rfl, [], cmds, P0 file w₀, true, D.x₀, w₀, rfl, rfl, .start, ⟨D.new.1, D.new.2.1, D.new.2.2.1, D.new.2.2.2⟩, rfl, by rw [O.nil]; rfl,
      fun d hd => by rw [O.nil] at hd; exact ⟨[], w₀, P0 file w₀, true, P0 file w₀, List.nil_prefix, .start, .inl rfl, fun _ => .inl rfl, hd.nil.symm⟩, oC, .inl ⟨hinit _ _ (hal _ _ gC), rfl, rfl, rfl⟩⟩
  · rintro n t e' le m ⟨rfl, cs, rest, P, ok, x, w, I⟩
    apply wp_seq; apply wp_seq; apply wp_seq; apply wp_seq
    refine wp_calls (D.told cb x w rest) (en _ (by decide)) (args1 (v := .Vptr cb (ofs 0)) (by simp only [Exec.evalExpr, Exec.evalLvalue, Exec.lvalOfVar, gC]; rfl) rfl) ⟨rfl, I.own, I.mem⟩ ?_
    rintro t1 v m1 ⟨hq, o1, hv⟩
    have ho : ∀ t2, O.ops D.x₀.fd (t ++ (t1 ++ t2)) = O.ops D.x₀.fd t ++ O.ops D.x₀.fd t2 := fun t2 => by rw [O.app, O.app, hq, List.nil_append]
    have vcast : ∀ {k : Nat} {le' m}, PTree.get (idOf 224) le' = some (Common.Values.val.Vint (ir k)) → Exec.evalExpr ge e' le' m (.Ecast (tmp 224 tint) tint) = some (.Vint (ir k)) := fun h => eval_cast (eval_tmp h) rfl
    cases rest with
    | nil =>
      subst hv
      refine wp_set (vcast (k := 0) (temps_gss _ _ _)) ?_
      refine wp_set (eval_tmp (temps_gss _ _ _)) ?_
      refine wp_if (v := .Vint (ir (0 : Nat))) (b := false) (eval_tmp ((temps_gso _ _ (by decide)).trans (temps_gss _ _ _))) rfl ?_
      apply wp_break
      obtain ⟨m', hf⟩ := free o1
      have ht : ∀ t2, O.ops D.x₀.fd t2 = [] → Evening O file w₀ cmds D.x₀.fd (t ++ (t1 ++ t2)) := fun t2 h2 => by
        have e1 := ho t2
        rw [h2, List.append_nil] at e1
        have e2 : cmds = cs := I.all.trans (List.append_nil _)
        exact ⟨fun d hd => I.seen d (e1 ▸ hd), w, P, ok, e2 ▸ I.goes, by rw [e1]; exact I.disk⟩
      apply wp_seq; apply wp_skip; apply wp_return_some_eval
      simp only [Exec.evalExpr, typeof, hf]
      refine ⟨rfl, ?_⟩
      have := ht E0 (O.nil _)
      simp only [append_E0] at this ⊢
      exact this
    | cons c rest =>
      obtain ⟨hI, hA⟩ := hv
      have hcan : Can file (c :: rest) w := I.goes.at_ ▸ Can.of (I.all ▸ hc)
      have fin : ∀ {t2 m2 x' P' ok'}, Thru (fun _ => False) (JW O.toOs D.W.jb) m1 m2 → Took O.toOs file w₀ cs c w P ok (O.ops x.fd t2) m2 D.W.jb x.fd x' P' ok' →
          ∃ n' < n, ∃ cs rest P ok x w, Turn' D cb n' (t ++ (t1 ++ t2)) m2 cs rest P ok x w := fun {t2 m2 x' P' ok'} ht K => by
        have hall : cmds = cs ++ [c] ++ rest := by rw [List.append_assoc]; exact I.all
        have hf := I.fd
        refine ⟨rest.length, by rw [I.n]; exact Nat.lt_succ_self _, cs ++ [c], rest, P', ok', x', c.next w, rfl, hall, K.goes, K.rel, K.fd.trans hf, ?_, fun d hd => ?_,
          fun o ho => ht.perm _ _ _ _ (valid_room (o1.room (n := 96) (intOfZ_zOfInt _)) (by omega)) id (o1 o ho), .inr (hI.thru D.keep ht K.own)⟩
        · rw [ho, K.disk, I.disk, hf]; exact (List.foldl_append ..).symm
        · rw [ho] at hd
          rcases Seen.append hd with hd | hd
          · exact I.seen d hd
          · rw [← I.disk, ← hf] at hd
            obtain ⟨Q, h1, h2, h3⟩ := K.seen d hd
            exact ⟨cs, w, P, ok, Q, I.all ▸ List.prefix_append _ _, I.goes, h1, h2, h3⟩
      have hj := hA.j
      have ec : ∀ {le' m}, Exec.evalExpr ge e' le' m (.Evar cV tTold) = some (.Vptr cb (ofs 0)) := eval_c gC
      have ej : ∀ {le'}, Exec.evalExpr ge e' le' m1 (cf 32 (tptr tJ)) = some (.Vptr D.W.jb (ofs 0)) := (eval_fld F.lay.j rfl ec rfl (by omega)).trans hA.j
      have eop : ∀ {k : Nat} (j : Nat) {le'}, PTree.get (idOf 203) le' = some (.Vint (ir k)) → Exec.evalExpr ge e' le' m1 (.Ebinop .Oeq opT (ci j tint) tint) = some (Val.of_bool (Lib.Integers.Int.eq (ir k) (ir j))) :=
        by intro k j le' h; exact eval_bin (eval_tmp h) (w := .Vint (ir j)) rfl rfl
      cases c with
      | edit p k i s =>
        obtain ⟨rfl, h1, h2, h3, h4, ip, h5, h6, h7⟩ := hA.what
        have hx := hcan.2.1.fits
        have ht := hx.state
        obtain ⟨hc1, hc2⟩ := hcan.1
        have hl := ((I.goes.run hw).inv.fits.text)
        rw [I.goes.now] at hl
        have hl : w.tx.length < 2 ^ 54 := hl
        refine wp_set (vcast (k := 1) (temps_gss _ _ _)) ?_
        refine wp_set (eval_tmp (temps_gss _ _ _)) ?_
        refine wp_if (v := .Vint (ir (1 : Nat))) (b := true) (eval_tmp ((temps_gso _ _ (by decide)).trans (temps_gss _ _ _))) rfl ?_
        apply wp_skip
        have g : PTree.get (idOf 203) (PTree.set (idOf 203) (Common.Values.val.Vint (ir (1 : Nat))) (PTree.set (idOf 225) (.Vint (ir (1 : Nat))) (set_opttemp (some (idOf 224)) (.Vint (ir (1 : Nat))) le))) = some (.Vint (ir (1 : Nat))) := temps_gss _ _ _
        show Wp xi ge _ turnS _ e' _ m1
        revert g
        generalize PTree.set (idOf 203) (Common.Values.val.Vint (ir (1 : Nat))) (PTree.set (idOf 225) (.Vint (ir (1 : Nat))) (set_opttemp (some (idOf 224)) (.Vint (ir (1 : Nat))) le)) = le1
        intro g
        apply wp_seq; apply wp_skip
        refine wp_if (b := true) (eop (1 : Nat) g) rfl ?_
        apply wp_seq; apply wp_skip
        have ci' : sem_cast ip (tptr tschar) (tptr tschar) m1 = some ip := by rcases h6.ptr with ⟨b, o, h⟩ | ⟨n, h⟩ <;> rw [show ip = _ from h] <;> rfl
        refine wp_calls' (F.edit D.W.jb x ip i p k s) (en _ (by decide)) (argsC ej rfl (argsC ((eval_fld F.lay.pos rfl ec rfl (by omega)).trans h1) rfl (argsC ((eval_fld F.lay.ndel rfl ec rfl (by omega)).trans h2) rfl
          (argsC ((eval_fld F.lay.ins rfl ec rfl (by omega)).trans h5) ci' (argsC ((eval_fld F.lay.nins rfl ec rfl (by omega)).trans h3) rfl (args1 ((eval_fld F.lay.state rfl ec rfl (by omega)).trans h4) rfl))))))
          ⟨rfl, hI.own, h6, h7, hI.err, hI.sig, by omega, by omega, ht, by omega⟩ ?_
        rintro t2 v2 m2 hp
        obtain ⟨x', P', K⟩ := edit_took hw I.goes I.rel hc1 hc2 hcan.2.1 hp
        exact ⟨rfl, by have := fin hp.1 K; simp only [append_E0, E0_append] at this ⊢; exact this⟩
      | base =>
        obtain ⟨rfl, h1, h2⟩ := hA.what
        have hx := hcan.2.1
        have hl : w.tx.length < 2 ^ 54 := hx.fits.text
        refine wp_set (vcast (k := 2) (temps_gss _ _ _)) ?_
        refine wp_set (eval_tmp (temps_gss _ _ _)) ?_
        refine wp_if (v := .Vint (ir (2 : Nat))) (b := true) (eval_tmp ((temps_gso _ _ (by decide)).trans (temps_gss _ _ _))) rfl ?_
        apply wp_skip
        have g : PTree.get (idOf 203) (PTree.set (idOf 203) (Common.Values.val.Vint (ir (2 : Nat))) (PTree.set (idOf 225) (.Vint (ir (2 : Nat))) (set_opttemp (some (idOf 224)) (.Vint (ir (2 : Nat))) le))) = some (.Vint (ir (2 : Nat))) := temps_gss _ _ _
        show Wp xi ge _ turnS _ e' _ m1
        revert g
        generalize PTree.set (idOf 203) (Common.Values.val.Vint (ir (2 : Nat))) (PTree.set (idOf 225) (.Vint (ir (2 : Nat))) (set_opttemp (some (idOf 224)) (.Vint (ir (2 : Nat))) le)) = le1
        intro g
        apply wp_seq; apply wp_skip
        refine wp_if (b := false) (eop (1 : Nat) g) rfl ?_
        apply wp_seq; apply wp_skip
        refine wp_if (b := true) (eop (2 : Nat) g) rfl ?_
        apply wp_seq; apply wp_skip
        refine wp_calls' (F.base D.W.jb x D.W.g D.W.xb cb 16 file D.W.y w.tx w.d w.st) (en _ (by decide)) (argsC ej rfl (argsC ((eval_fld F.lay.t rfl ec rfl (by omega)).trans hA.t) rfl
          (argsC ((eval_fld F.lay.state rfl ec rfl (by omega)).trans h2) rfl (args1 (v := .Vptr cb (ofs 16)) (by simp only [Exec.evalExpr, lval_fld F.lay.id rfl ec]) rfl))))
          ⟨rfl, hI.own, hI.names, hA.text, h1, hx.id, hI.foot, hI.sig, valid_room hI.err (by omega), hx.fits.state, by omega⟩ ?_
        rintro t2 v2 m2 hp
        obtain ⟨x', P', K⟩ := base_took hw I.goes I.rel hp
        exact ⟨rfl, by have := fin hp.1 K; simp only [append_E0, E0_append] at this ⊢; exact this⟩
      | saved d =>
        obtain rfl := hA.what
        refine wp_set (vcast (k := 3) (temps_gss _ _ _)) ?_
        refine wp_set (eval_tmp (temps_gss _ _ _)) ?_
        refine wp_if (v := .Vint (ir (3 : Nat))) (b := true) (eval_tmp ((temps_gso _ _ (by decide)).trans (temps_gss _ _ _))) rfl ?_
        apply wp_skip
        have g : PTree.get (idOf 203) (PTree.set (idOf 203) (Common.Values.val.Vint (ir (3 : Nat))) (PTree.set (idOf 225) (.Vint (ir (3 : Nat))) (set_opttemp (some (idOf 224)) (.Vint (ir (3 : Nat))) le))) = some (.Vint (ir (3 : Nat))) := temps_gss _ _ _
        show Wp xi ge _ turnS _ e' _ m1
        revert g
        generalize PTree.set (idOf 203) (Common.Values.val.Vint (ir (3 : Nat))) (PTree.set (idOf 225) (.Vint (ir (3 : Nat))) (set_opttemp (some (idOf 224)) (.Vint (ir (3 : Nat))) le)) = le1
        intro g
        apply wp_seq; apply wp_skip
        refine wp_if (b := false) (eop (1 : Nat) g) rfl ?_
        apply wp_seq; apply wp_skip
        refine wp_if (b := false) (eop (2 : Nat) g) rfl ?_
        apply wp_seq; apply wp_skip
        refine wp_if (b := true) (eop (3 : Nat) g) rfl ?_
        apply wp_seq; apply wp_skip
        refine wp_calls' (F.saved D.W.jb x) (en _ (by decide)) (args1 ej rfl) ⟨rfl, hI.own⟩ ?_
        rintro t2 v2 m2 hp
        obtain ⟨x', P', ok', K⟩ := saved_took I.goes I.rel hcan.2.1 hp
        exact ⟨rfl, by have := fin (Only.thru hp.1) K; simp only [append_E0, E0_append] at this ⊢; exact this⟩
      | sync =>
        obtain rfl := hA.what
        refine wp_set (vcast (k := 4) (temps_gss _ _ _)) ?_
        refine wp_set (eval_tmp (temps_gss _ _ _)) ?_
        refine wp_if (v := .Vint (ir (4 : Nat))) (b := true) (eval_tmp ((temps_gso _ _ (by decide)).trans (temps_gss _ _ _))) rfl ?_
        apply wp_skip
        have g : PTree.get (idOf 203) (PTree.set (idOf 203) (Common.Values.val.Vint (ir (4 : Nat))) (PTree.set (idOf 225) (.Vint (ir (4 : Nat))) (set_opttemp (some (idOf 224)) (.Vint (ir (4 : Nat))) le))) = some (.Vint (ir (4 : Nat))) := temps_gss _ _ _
        show Wp xi ge _ turnS _ e' _ m1
        revert g
        generalize PTree.set (idOf 203) (Common.Values.val.Vint (ir (4 : Nat))) (PTree.set (idOf 225) (.Vint (ir (4 : Nat))) (set_opttemp (some (idOf 224)) (.Vint (ir (4 : Nat))) le)) = le1
        intro g
        apply wp_seq; apply wp_skip
        refine wp_if (b := false) (eop (1 : Nat) g) rfl ?_
        apply wp_seq; apply wp_skip
        refine wp_if (b := false) (eop (2 : Nat) g) rfl ?_
        apply wp_seq; apply wp_skip
        refine wp_if (b := false) (eop (3 : Nat) g) rfl ?_
        apply wp_seq; apply wp_skip
        refine wp_calls' (F.sync D.W.jb x D.W.dn) (en _ (by decide)) (args1 ej rfl) ⟨rfl, hI.own, hI.dir, hI.dir0⟩ ?_
        rintro t2 v2 m2 hp
        obtain ⟨x', P', ok', K⟩ := sync_took I.goes I.rel hp
        exact ⟨rfl, by have := fin (Only.thru hp.1) K; simp only [append_E0, E0_append] at this ⊢; exact this⟩
  · rintro n t e' le m ⟨rfl, n', hn, h⟩
    refine wp_skip ?_
    exact ⟨n', hn, rfl, by rw [append_E0]; exact h⟩

#print axioms main_ok
end
end Homeros.Reader
