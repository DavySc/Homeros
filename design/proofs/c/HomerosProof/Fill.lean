import HomerosProof.Undo

/-! # `save_in_place`: the text is written over the file -/

namespace Homeros.Reader.Sv

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

variable {xi : ExternalCalls} {ge : genv} {Q : Post} {e : env} {le : temp_env} {m m' m₀ m₁ : mem}

/-- What the callers of the other functions of file.c know of them. -/
structure Fns (O : Fs xi ge) (T : FText xi ge) : Prop where
  copy : ∀ fa i oa fb j o, Calls xi ge (idOf 146) [tint, tint] tint (copySpec' O fa i oa fb j o)
  text : ∀ fd i o xb tx n dos wb, Calls xi ge (idOf 143) [tint, tptr tTx, tulong, tint, tptr tlong] tint (wtextSpec O T fd i o xb tx n dos wb)
  ident : ∀ sb ib x, Calls xi ge (idOf 133) [tptr tSt, tptr tFid] .Tvoid (identSpec sb ib x)

/-- The state from the copy on: `k`, the copy. -/
structure Rd (O : Fs xi ge) (a : Arg) (m₀ m₁ : mem) (V : ident → block) (fd i : Nat) (k : Option (Disk.Place.Bak FPath)) (y : Fid) (le : temp_env) (m : mem) : Prop where
  at_ : At O a m₀ m₁ V fd i le m
  bk : Bk V k y le m
  neg : k = none → ∃ w : Int, w < 0 ∧ -2 ^ 31 ≤ w ∧ PTree.get (idOf 95) le = some (.Vint (ir w))

abbrev stE : expr := .Eaddrof (.Evar (idOf 131) tSt) (tptr tSt)
abbrev wE : expr := .Evar (idOf 141) tlong
abbrev identS (d : expr) : statement := skip1 (.Scall none (.Evar (idOf 133) (tfun [tptr tSt, tptr tFid] .Tvoid)) [stE, d])
abbrev doneS : statement := .Ssequence (identS (tmp 132 (tptr tFid))) (.Ssequence (closeS 136) (.Ssequence (skip1 (.Sifthenelse (tmp 154 tint) rmBak .Sskip)) (retI 0)))
abbrev chainF : statement := .Ssequence (.Ssequence (.Ssequence (.Ssequence
  (skip1 (.Scall (some (idOf 233)) (.Evar (idOf 143) (tfun [tint, tptr tTx, tulong, tint, tptr tlong] tint)) [tmp 136 tint, tmp 92 (tptr tTx), tmp 85 tulong, tmp 94 tint, .Eaddrof wE (tptr tlong)]))
  (.Sifthenelse (.Ebinop .Oeq (tmp 233 tint) (ci 0 tint) tint) (.Ssequence (skip1 (.Scall (some (idOf 235)) (.Evar (idOf 130) (tfun [tint, tlong] tint)) [tmp 136 tint, wE])) (.Sset (idOf 234) (is0 235 tint))) (.Sset (idOf 234) (ci 0 tint))))
  (andS 234 237 236 tint (idOf 129) [tint] [tmp 136 tint]))
  (andS 236 239 238 tint (idOf 115) [tint, tptr tSt] [tmp 136 tint, stE]))
  (.Sifthenelse (tmp 238 tint) doneS .Sskip)

section
variable {O : Fs xi ge} {T : FText xi ge} {a : Arg} {V : ident → block} {fd i : Nat} {k : Option (Disk.Place.Bak FPath)} {y : Fid} (C : Cx O T a e m₀ m₁ V fd)

theorem Rd.set (h : Rd O a m₀ m₁ V fd i k y le m) (x : ident) (v : val) (hx : (idOf 154 :: idOf 95 :: (base a fd).map Prod.fst).contains x = false) : Rd O a m₀ m₁ V fd i k y (PTree.set x v le) m := by
  simp only [List.contains_cons, Bool.or_eq_false_iff, beq_eq_false_iff_ne] at hx
  exact ⟨h.at_.set _ _ hx.2.2, h.bk.set _ _ hx.1, fun e => (h.neg e).imp fun w q => ⟨q.1, q.2.1, (temps_gso _ _ hx.2.1.symm).trans q.2.2⟩⟩

include C
theorem Rd.keep (h : Rd O a m₀ m₁ V fd i k y le m) (s : Only (Qt O V) m m') (er : Er O.err m → Er O.err m') (hf : ∀ g, g ≠ fd → O.open_ m' g = O.open_ m g) (ho : ∃ o, O.open_ m' fd = some (i, o)) : Rd O a m₀ m₁ V fd i k y le m' :=
  ⟨h.at_.keep C s er (fun g hg => hf g fun e => hg (e ▸ C.fresh)) ho, h.bk.keep C s, h.neg⟩

omit C in
theorem Sy'.qt {x : ident} {n} (s : Sy' O (V x) n m m') (hx : x = idOf 131 ∨ x = idOf 141 ∨ x = idOf 153) : Only (Qt O V) m m' := s.only.mono fun b i h => by
  rcases h with (h | h) | h
  · exact .inl h
  · exact .inr (.inl h)
  · rcases hx with rfl | rfl | rfl
    · exact .inr (.inr (.inl h.1))
    · exact .inr (.inr (.inr (.inl h.1)))
    · exact .inr (.inr (.inr (.inr h.1)))

/-- Where the model is once the new file's identity is read. -/
abbrev readyP (i : Nat) (x : Fid) : Option (Disk.Place.Bak FPath) → Disk.Place.Pc FPath Fid
  | none => .done i x
  | some k => .clean i x k

/-- The end of a save that went well. -/
theorem wp_done (N : Fns O T) (h : Rd O a m₀ m₁ V fd i k y le m) {x : Fid} (hS : StAt m (V (idOf 131)) x) :
    Wp xi ge fl.fn.save_in_place doneS { normal := fun _ _ _ _ => False, ret := Res O a m₀ (readyP i x k) } e le m := by
  have hst : ((idOf 131, tSt) : ident × type) ∈ vars := by decide
  apply wp_seq
  refine wp_calls (N.ident (V (idOf 131)) a.ib x) (C.no (by decide)) (argsC (eval_addr' (C.F.lcl.get _ hst)) rfl (args1 (eval_tmp (h.at_.tmp (idOf 132, .Vptr a.ib (ofs 0)) (by simp [base]))) rfl))
    ⟨rfl, hS, (C.P.rid.keep C.F.lcl.ent.only).keep h.at_.I.only, C.F.lcl.old C.vid hst⟩ ?_
  rintro t v m1 ⟨rfl, w1, hI⟩
  have I1 := h.at_.I.wr C.F w1 (.inr fun i hi => .inr (.inl ⟨rfl, hi⟩)) C.P.is_.1 C.P.is_.2
  have hf : O.open_ m1 = O.open_ m := O.keep' w1 fun _ q => C.P.is_.1 q.1.symm
  have hb1 : ∀ b, k = some b → Str m1 (V (idOf 151)) b.b := fun b hb => (h.bk.str b hb).keep w1 fun _ q => C.F.lcl.old C.vid vb q.1
  apply wp_seq
  obtain ⟨o, ho⟩ := h.at_.fd_
  refine wp_close C.A (C.no (by decide)) (h.at_.tmp (idOf 136, .Vint (ir fd)) (by simp [base])) (by rw [hf]; exact ho) fun t2 m2 a2 s2 o2 => ?_
  have I2 := I1.sy C.F s2 fun g hg => o2 g fun e => hg (e ▸ C.fresh)
  have hI2 : IdAt m2 a.ib (some x) := hI.keep s2.only fun _ _ q => q.elim C.P.is_.1 C.P.is_.2
  have hb2 : ∀ b, k = some b → Str m2 (V (idOf 151)) b.b := fun b hb => (hb1 b hb).keep s2.qt C.v141
  have fin : ∀ {m}, In O vars m₀ m₁ V (a.W O) m → IdAt m a.ib (some x) → Wp xi ge fl.fn.save_in_place (retI 0) { normal := fun _ _ _ _ => False, ret := Res O a m₀ (.done i x) } e le m := fun I hI =>
    wp_retI rfl (C.fin I fun m' k _ => .inl ⟨i, x, rfl, rfl, k _ _ hI C.vid, hS.ok⟩)
  have P2 : ∀ p, Path a.Go p (O.acts t2) p := fun p => by rw [a2]; exact .nil
  have Pn : ∀ p, Path a.Go p (O.acts E0) p := fun p => by rw [O.nil]; exact .nil
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_if (b := k.isSome) (eval_tmp h.bk.t144) (Exec.bool_of_bool _ _ _) ?_
  cases k with
  | none => exact wp_skip (wp_after (fin I2 hI2) fun t v m' r => .pre (Pn _) (.pre (P2 _) (.pre (t := E0 ++ E0) (Pn _) r)))
  | some b =>
    refine wp_rmBak C (hb2 b rfl) fun t3 v m3 s3 h3 hv => ?_
    refine wp_after (fin (I2.sy C.F s3 fun g _ => by rw [h3]) (hI2.keep s3.only fun _ _ q => q.elim C.P.is_.1 C.P.is_.2)) fun t v m' r => .pre (Pn _) (.pre (P2 _) (.pre (t := E0 ++ t3) ((Pn _).and ?_) r))
    rcases hv with ⟨-, a1⟩ | ⟨-, a1⟩ <;> rw [a1]
    · exact .one .clean
    · exact .one .noclean

/-- The text is written, cut, synced, and the file looked at; or all that is undone. -/
theorem wp_fill (N : Fns O T) (h : Rd O a m₀ m₁ V fd i k y le m) (h0 : O.open_ m fd = some (i, 0)) :
    Wp xi ge fl.fn.save_in_place (.Ssequence chainF undoS) { normal := fun _ _ _ _ => False, ret := Res O a m₀ (.fill i y k 0) } e le m := by
  have hw : ((idOf 141, tlong) : ident × type) ∈ vars := by decide
  have hst : ((idOf 131, tSt) : ident × type) ∈ vars := by decide
  have eF : ∀ {m le}, At O a m₀ m₁ V fd i le m → Exec.evalExpr ge e le m (tmp 136 tint) = some (.Vint (ir fd)) := fun h => eval_tmp (h.tmp (idOf 136, .Vint (ir fd)) (by simp [base]))
  have hlen : a.new.length < 2 ^ 63 := by
    have := (crlf_le a.dos (a.tx.take a.n)).2; have := C.P.len; have : (a.tx.take a.n).length ≤ a.tx.length := by rw [List.length_take]; omega
    show (crlf a.dos (a.tx.take a.n)).length < _; omega
  apply wp_seq; apply wp_seq; apply wp_seq; apply wp_seq; apply wp_seq
  -- write_text
  have ⟨hT, hfo⟩ := h.at_.I.text C.F T C.P.text fun b i hb => by
    have := C.P.foot b hb; rintro ((q | q) | q | q)
    · exact this.1 q
    · exact this.2.1 q
    · exact this.2.2.1 q.1
    · exact this.2.2.2 q.1
  refine wp_calls (N.text fd i 0 a.xb a.tx a.n a.dos (V (idOf 141))) (C.no (by decide))
    (argsC (eF h.at_) rfl (argsC (eval_tmp (h.at_.tmp (idOf 92, .Vptr a.xb (ofs 0)) (by simp [base]))) rfl (argsC (eval_tmp (h.at_.tmp (idOf 85, .Vlong (lr a.n)) (by simp [base]))) rfl
      (argsC (eval_tmp (h.at_.tmp (idOf 94, Val.of_bool a.dos) (by simp [base]))) (by cases a.dos <;> rfl) (args1 (eval_addr' (C.F.lcl.get _ hw)) rfl)))))
    ⟨rfl, hT, C.P.n, C.P.len, h.at_.I.room C.F hw rfl, h0, h.at_.I.valid C.F C.F.sig, h.at_.I.valid C.F C.F.verr, fun q => (C.P.foot _ ((hfo _).1 q)).1 rfl, fun q => (C.P.foot _ ((hfo _).1 q)).2.1 rfl,
      fun q => C.F.lcl.old (T.old C.P.text ((hfo _).1 q)) hw rfl, (C.F.var hw).1, (C.F.var hw).2⟩ ?_
  rintro t1 v m1 ⟨s, er, hf, hv⟩
  have h1 : Rd O a m₀ m₁ V fd i k y le m1 := h.keep C ((Thru.only' s).mono fun b i q => q.elim (fun q => q.elim .inl fun q => .inr (.inl q)) fun q => .inr (.inr (.inr (.inl q.1)))) er hf
    (hv.elim (fun q => ⟨_, q.2.2.1⟩) fun ⟨_, _, _, _, _, _, _, q⟩ => ⟨_, q⟩)
  -- ftruncate
  refine wp_run (P := fun t le m => ∃ g', PTree.get (idOf 234) le = some (Val.of_bool g') ∧ Rd O a m₀ m₁ V fd i k y le m ∧
    Path a.Go (.fill i y k 0) (O.acts (t1 ++ t)) (if g' then .trimmed i y k else Disk.Place.fell i y k)) ?_ ?_
  · rcases hv with ⟨rfl, hw1, o1, hl⟩ | ⟨rfl, q, l, o', hq, hw1, a1, o1⟩
    · refine wp_if (b := true) (eval_bin (eval_tmp (temps_gss _ _ _)) (w := .Vint (ir 0)) (by simp only [Exec.evalExpr]) rfl) rfl ?_
      apply wp_seq
      have hset : Rd O a m₀ m₁ V fd i k y _ m1 := h1.set (idOf 233) (.Vint (ir 0)) (by simp [base]; decide)
      refine wp_calls (C.A.ftruncate fd i _ a.new.length) (C.no (by decide)) (argsC (eF hset.at_) rfl (args1 ((show Exec.evalExpr ge e _ m1 wE = Mem.load .Mint64 m1 (V (idOf 141)) (zOfInt (0 : Nat)) by simp only [Exec.evalExpr, lval_var (C.F.lcl.get _ hw)]; rfl).trans hl) rfl)) ⟨rfl, hlen, o1⟩ ?_
      rintro t v m2 ⟨s2, hf2, hv2⟩
      have h2 := hset.keep C s2.qt s2.er (fun g _ => by rw [hf2]) (by rw [hf2]; exact ⟨_, o1⟩)
      have P1 := Wrs.fill (path := a.path) (new := a.new) (seen := a.seen) (force := a.force = true) (y := y) (k := k) hw1 (List.prefix_refl _)
      rcases hv2 with ⟨hv2, a2⟩ | ⟨hv2, a2⟩
      · refine wp_is0 (temps_gss _ _ _) (zr_good hv2) ⟨rfl, true, temps_gss _ _ _, (h2.set _ _ (by simp [base]; decide)).set _ _ (by simp [base]; decide), ?_⟩
        simp only [O.app, O.nil, List.append_nil, a2]; exact P1.append (.one (.trim (Nat.le_refl _)))
      · refine wp_is0 (temps_gss _ _ _) (zr_bad hv2) ⟨rfl, false, temps_gss _ _ _, (h2.set _ _ (by simp [base]; decide)).set _ _ (by simp [base]; decide), ?_⟩
        simp only [O.app, O.nil, List.append_nil, a2]; exact P1.append (.one .nofill)
    · refine wp_if (b := false) (eval_bin (eval_tmp (temps_gss _ _ _)) (w := .Vint (ir 0)) (by simp only [Exec.evalExpr]) rfl) rfl ?_
      refine wp_set (v := .Vint (ir 0)) (by simp only [Exec.evalExpr]) ⟨rfl, false, temps_gss _ _ _, (h1.set _ _ (by simp [base]; decide)).set _ _ (by simp [base]; decide), ?_⟩
      rw [append_E0, a1]
      exact (Wrs.fill (path := a.path) (new := a.new) (seen := a.seen) (force := a.force = true) (y := y) (k := k) hw1 hq).append (.one .nofill)
  rintro t2 le m ⟨g, hg, h, P2⟩
  -- fsync
  refine wp_run (P := fun t le m => ∃ g', PTree.get (idOf 236) le = some (Val.of_bool g') ∧ Rd O a m₀ m₁ V fd i k y le m ∧
    Path a.Go (if g then .trimmed i y k else Disk.Place.fell i y k) (O.acts t) (if g' then .firm i y k else Disk.Place.fell i y k)) ?_ ?_
  · refine wp_and hg (fun e => ⟨rfl, false, temps_gss _ _ _, h.set _ _ (by simp [base]; decide), by subst e; rw [O.nil]; exact .nil⟩) fun e => ?_
    subst e
    obtain ⟨o, ho⟩ := h.at_.fd_
    refine ⟨_, _, C.A.fsync fd i o, C.no (by decide), args1 (eF h.at_) rfl, ⟨rfl, ho⟩, ?_⟩
    rintro t v m1 ⟨s, hf, hv⟩
    have h1 := h.keep C s.qt s.er (fun g _ => by rw [hf]) (by rw [hf]; exact ⟨o, ho⟩)
    rcases hv with ⟨hv, a1⟩ | ⟨hv, a1⟩
    · refine ⟨true, zr_good hv, rfl, true, temps_gss _ _ _, (h1.set _ _ (by simp [base]; decide)).set _ _ (by simp [base]; decide), ?_⟩
      rw [a1]; exact .one .firm
    · refine ⟨false, zr_bad hv, rfl, false, temps_gss _ _ _, (h1.set _ _ (by simp [base]; decide)).set _ _ (by simp [base]; decide), ?_⟩
      rw [a1]; exact .one .nofirm
  rintro t3 le m ⟨g, hg, h, P3⟩
  -- fstat
  refine wp_run (P := fun t le m => ∃ g' x, PTree.get (idOf 238) le = some (Val.of_bool g') ∧ Rd O a m₀ m₁ V fd i k y le m ∧ (g' = true → StAt m (V (idOf 131)) x) ∧
    Path a.Go (if g then .firm i y k else Disk.Place.fell i y k) (O.acts t) (if g' then readyP i x k else Disk.Place.fell i y k)) ?_ ?_
  · refine wp_and hg (fun e => ⟨rfl, false, y, temps_gss _ _ _, h.set _ _ (by simp [base]; decide), (by rintro ⟨⟩), by subst e; rw [O.nil]; exact .nil⟩) fun e => ?_
    subst e
    obtain ⟨o, ho⟩ := h.at_.fd_
    refine ⟨_, _, C.A.fstat fd i o (V (idOf 131)), C.no (by decide), argsC (eF h.at_) rfl (args1 (eval_addr' (C.F.lcl.get _ hst)) rfl), ⟨rfl, ho, h.at_.I.room C.F hst (congrArg intOfZ C.L.stsize), (C.F.var hst).1, (C.F.var hst).2⟩, ?_⟩
    rintro t v m1 ⟨s, hf, hv⟩
    have h1 := h.keep C (s.qt (.inl rfl)) s.er (fun g _ => by rw [hf]) (by rw [hf]; exact ⟨o, ho⟩)
    rcases hv with ⟨hv, a1⟩ | ⟨x, hv, a1, hS⟩
    · refine ⟨false, zr_bad hv, rfl, false, y, temps_gss _ _ _, (h1.set _ _ (by simp [base]; decide)).set _ _ (by simp [base]; decide), (by rintro ⟨⟩), ?_⟩
      rw [a1]; exact .one .noident
    · refine ⟨true, zr_good hv, rfl, true, x, temps_gss _ _ _, (h1.set _ _ (by simp [base]; decide)).set _ _ (by simp [base]; decide), fun _ => hS, ?_⟩
      rw [a1]; cases k
      · exact .one .ident0
      · exact .one .ident
  rintro t4 le m ⟨g, x, hg, h, hS, P4⟩
  refine wp_if (eval_tmp hg) (Exec.bool_of_bool _ _ _) ?_
  have P := (P2.and P3).and P4
  cases g with
  | true => exact wp_after (wp_done C N h (hS rfl)) fun t v m' r => .pre P r
  | false => exact wp_skip (wp_after (wp_undo C N.copy h.at_ h.bk h.neg) fun t v m' r => .pre (P.and (t' := E0) (by rw [O.nil]; exact .nil)) r)

end

end Homeros.Reader.Sv
