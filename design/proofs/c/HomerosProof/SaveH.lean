import HomerosProof.SaveG

/-! # `file_save`: the new file is made, given its owner and rights, and written -/

namespace Homeros.Reader.Sv

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

variable {xi : ExternalCalls} {ge : genv} {Q : Post} {e : env} {le : temp_env} {m m' m₀ m₁ : mem}

abbrev J11 : statement := (skip1 (.Sifthenelse (.Efield (.Evar (idOf 166) tFid) (idOf 2) tint) (.Ssequence (.Ssequence (skip1 (.Scall (some (idOf 231)) (.Evar (idOf 117) (tfun [tint, tuint] tint)) [(tmp 136 tint), (.Ebinop .Oand (.Efield (.Evar (idOf 131) tSt) (idOf 14) tuint) (ci 4095 tint) tuint)])) (.Sifthenelse (tmp 231 tint) (.Sset (idOf 232) (ci 1 tint)) (.Ssequence (.Ssequence (skip1 (.Scall (some (idOf 233)) (.Evar (idOf 126) (tfun [] tuint)) [])) (.Sifthenelse (.Ebinop .One (.Efield (.Evar (idOf 131) tSt) (idOf 15) tuint) (tmp 233 tuint) tint) (.Sset (idOf 234) (ci 1 tint)) (.Ssequence (skip1 (.Scall (some (idOf 235)) (.Evar (idOf 127) (tfun [] tuint)) [])) (.Sset (idOf 234) (.Ecast (.Ebinop .One (.Efield (.Evar (idOf 131) tSt) (idOf 16) tuint) (tmp 235 tuint) tint) tbool))))) (.Sifthenelse (tmp 234 tint) (.Ssequence (.Ssequence (skip1 (.Scall (some (idOf 236)) (.Evar (idOf 125) (tfun [tint, tuint, tuint] tint)) [(tmp 136 tint), (.Efield (.Evar (idOf 131) tSt) (idOf 15) tuint), (.Efield (.Evar (idOf 131) tSt) (idOf 16) tuint)])) (.Sset (idOf 232) (.Ecast (tmp 236 tint) tbool))) (.Sset (idOf 232) (.Ecast (tmp 232 tint) tbool))) (skip1 (.Sset (idOf 232) (.Ecast (ci 0 tint) tbool))))))) (.Sifthenelse (tmp 232 tint) (.Ssequence (skip1 (.Scall none (.Evar (idOf 121) (tfun [tint] tint)) [(tmp 136 tint)])) (.Ssequence (skip1 (.Scall none (.Evar (idOf 75) (tfun [(tptr tschar)] tint)) [(.Evar (idOf 165) (.Tarray tschar (zOfInt 4128) at0))])) (.Ssequence (skip1 (.Scall (some (idOf 230)) (.Evar (idOf 159) (tfun [(tptr tschar), (tptr tTx), tulong, tint, (tptr tFid), tint, (tptr tschar), tulong] tint)) [(.Evar (idOf 147) (.Tarray tschar (zOfInt 4096) at0)), (tmp 92 (tptr tTx)), (tmp 85 tulong), (tmp 94 tint), (tmp 132 (tptr tFid)), (tmp 148 tint), (tmp 149 (tptr tschar)), (tmp 150 tulong)])) (.Sreturn (some (tmp 230 tint)))))) .Sskip)) (.Ssequence (.Ssequence (skip1 (.Scall (some (idOf 237)) (.Evar (idOf 118) (tfun [tuint] tuint)) [(ci 0 tint)])) (.Sset (idOf 168) (tmp 237 tuint))) (.Ssequence (skip1 (.Scall none (.Evar (idOf 118) (tfun [tuint] tuint)) [(tmp 168 tuint)])) (skip1 (.Scall none (.Evar (idOf 117) (tfun [tint, tuint] tint)) [(tmp 136 tint), (.Ebinop .Oand (ci 438 tint) (.Eunop .Onotint (tmp 168 tuint) tuint) tuint)]))))))
abbrev J12 : statement := (.Ssequence (.Ssequence (.Ssequence (skip1 (.Scall (some (idOf 240)) (.Evar (idOf 143) (tfun [tint, (tptr tTx), tulong, tint, (tptr tlong)] tint)) [(tmp 136 tint), (tmp 92 (tptr tTx)), (tmp 85 tulong), (tmp 94 tint), (.Eaddrof (.Evar (idOf 141) tlong) (tptr tlong))])) (.Sifthenelse (tmp 240 tint) (.Sset (idOf 241) (ci 1 tint)) (.Ssequence (skip1 (.Scall (some (idOf 242)) (.Evar (idOf 129) (tfun [tint] tint)) [(tmp 136 tint)])) (.Sset (idOf 241) (.Ecast (tmp 242 tint) tbool))))) (.Sifthenelse (tmp 241 tint) (.Sset (idOf 243) (ci 1 tint)) (.Ssequence (skip1 (.Scall (some (idOf 244)) (.Evar (idOf 115) (tfun [tint, (tptr tSt)] tint)) [(tmp 136 tint), (.Eaddrof (.Evar (idOf 131) tSt) (tptr tSt))])) (.Sset (idOf 243) (.Ecast (tmp 244 tint) tbool))))) (.Sifthenelse (tmp 243 tint) (.Ssequence (.Ssequence (skip1 (.Scall (some (idOf 238)) (.Evar (idOf 103) (tfun [] (tptr tint))) [])) (.Sset (idOf 86) (.Ederef (tmp 238 (tptr tint)) tint))) (.Ssequence (skip1 (.Scall none (.Evar (idOf 121) (tfun [tint] tint)) [(tmp 136 tint)])) (.Ssequence (skip1 (.Scall none (.Evar (idOf 75) (tfun [(tptr tschar)] tint)) [(.Evar (idOf 165) (.Tarray tschar (zOfInt 4128) at0))])) (.Ssequence (.Ssequence (skip1 (.Scall (some (idOf 239)) (.Evar (idOf 103) (tfun [] (tptr tint))) [])) (.Sassign (.Ederef (tmp 239 (tptr tint)) tint) (tmp 86 tint))) (skip1 (.Sreturn (some (ci 3 tint)))))))) .Sskip))
abbrev writeS : statement := .Ssequence J12 (.Ssequence (identS (fidE 167)) (.Ssequence (closeS 136) (.Ssequence (skip1 (.Sset (idOf 145) (ci 0 tint))) (.Ssequence takeS endS))))
example : identS (fidE 167) = (skip1 (.Scall none (.Evar (idOf 133) (tfun [(tptr tSt), (tptr tFid)] .Tvoid)) [(.Eaddrof (.Evar (idOf 131) tSt) (tptr tSt)), (.Eaddrof (.Evar (idOf 167) tFid) (tptr tFid))])) := rfl
example : closeS 136 = (skip1 (.Scall none (.Evar (idOf 121) (tfun [tint] tint)) [(tmp 136 tint)])) := rfl
example : takeS = (skip1 (.Sifthenelse (.Efield (.Evar (idOf 166) tFid) (idOf 2) tint) (.Ssequence (skip1 (.Scall (some (idOf 255)) (.Evar (idOf 107) (tfun [tint, (tptr tschar), tint, (tptr tschar), tuint] tint)) [(.Eunop .Oneg (ci 100 tint) tint), (.Evar (idOf 165) (.Tarray tschar (zOfInt 4128) at0)), (.Eunop .Oneg (ci 100 tint) tint), (.Evar (idOf 147) (.Tarray tschar (zOfInt 4096) at0)), (.Ebinop .Oshl (ci 1 tint) (ci 1 tint) tint)])) (.Sifthenelse (tmp 255 tint) (.Ssequence (.Ssequence (.Ssequence (skip1 (.Scall (some (idOf 247)) (.Evar (idOf 103) (tfun [] (tptr tint))) [])) (.Sifthenelse (.Ebinop .One (.Ederef (tmp 247 (tptr tint)) tint) (ci 22 tint) tint) (.Ssequence (skip1 (.Scall (some (idOf 249)) (.Evar (idOf 103) (tfun [] (tptr tint))) [])) (.Sset (idOf 248) (.Ecast (.Ebinop .One (.Ederef (tmp 249 (tptr tint)) tint) (ci 38 tint) tint) tbool))) (.Sset (idOf 248) (ci 0 tint)))) (.Sifthenelse (tmp 248 tint) (.Ssequence (.Ssequence (skip1 (.Scall (some (idOf 245)) (.Evar (idOf 103) (tfun [] (tptr tint))) [])) (.Sset (idOf 155) (.Ederef (tmp 245 (tptr tint)) tint))) (.Ssequence (skip1 (.Scall none (.Evar (idOf 75) (tfun [(tptr tschar)] tint)) [(.Evar (idOf 165) (.Tarray tschar (zOfInt 4128) at0))])) (.Ssequence (.Ssequence (skip1 (.Scall (some (idOf 246)) (.Evar (idOf 103) (tfun [] (tptr tint))) [])) (.Sassign (.Ederef (tmp 246 (tptr tint)) tint) (tmp 155 tint))) (skip1 (.Sreturn (some (ci 3 tint))))))) .Sskip)) (.Ssequence (skip1 (.Scall (some (idOf 252)) (.Evar (idOf 106) (tfun [(tptr tschar), (tptr tschar)] tint)) [(.Evar (idOf 165) (.Tarray tschar (zOfInt 4128) at0)), (.Evar (idOf 147) (.Tarray tschar (zOfInt 4096) at0))])) (.Sifthenelse (tmp 252 tint) (.Ssequence (.Ssequence (skip1 (.Scall (some (idOf 250)) (.Evar (idOf 103) (tfun [] (tptr tint))) [])) (.Sset (idOf 156) (.Ederef (tmp 250 (tptr tint)) tint))) (.Ssequence (skip1 (.Scall none (.Evar (idOf 75) (tfun [(tptr tschar)] tint)) [(.Evar (idOf 165) (.Tarray tschar (zOfInt 4128) at0))])) (.Ssequence (.Ssequence (skip1 (.Scall (some (idOf 251)) (.Evar (idOf 103) (tfun [] (tptr tint))) [])) (.Sassign (.Ederef (tmp 251 (tptr tint)) tint) (tmp 156 tint))) (skip1 (.Sreturn (some (ci 3 tint))))))) .Sskip))) (.Ssequence (skip1 (.Sassign (.Efield (.Evar (idOf 169) tFid) (idOf 2) tint) (ci 0 tint))) (.Ssequence (skip1 (.Sassign (.Efield (.Evar (idOf 169) tFid) (idOf 3) tulong) (ci 0 tint))) (.Ssequence (skip1 (.Sassign (.Efield (.Evar (idOf 169) tFid) (idOf 4) tulong) (ci 0 tint))) (.Ssequence (skip1 (.Sassign (.Efield (.Evar (idOf 169) tFid) (idOf 5) tulong) (ci 0 tint))) (.Ssequence (skip1 (.Sassign (.Efield (.Evar (idOf 169) tFid) (idOf 6) tlong) (ci 0 tint))) (.Ssequence (.Ssequence (skip1 (.Scall (some (idOf 253)) (.Evar (idOf 116) (tfun [(tptr tschar), (tptr tSt)] tint)) [(.Evar (idOf 165) (.Tarray tschar (zOfInt 4128) at0)), (.Eaddrof (.Evar (idOf 131) tSt) (tptr tSt))])) (.Sifthenelse (.Eunop .Onotbool (tmp 253 tint) tint) (skip1 (.Scall none (.Evar (idOf 133) (tfun [(tptr tSt), (tptr tFid)] .Tvoid)) [(.Eaddrof (.Evar (idOf 131) tSt) (tptr tSt)), (.Eaddrof (.Evar (idOf 169) tFid) (tptr tFid))])) .Sskip)) (.Ssequence (skip1 (.Scall (some (idOf 254)) (.Evar (idOf 83) (tfun [(tptr tFid), (tptr tFid)] tint)) [(.Eaddrof (.Evar (idOf 169) tFid) (tptr tFid)), (.Eaddrof (.Evar (idOf 166) tFid) (tptr tFid))])) (.Sifthenelse (tmp 254 tint) (skip1 (.Scall none (.Evar (idOf 75) (tfun [(tptr tschar)] tint)) [(.Evar (idOf 165) (.Tarray tschar (zOfInt 4128) at0))])) (.Ssequence (skip1 (.Sset (idOf 145) (ci 2 tint))) (skip1 (.Scall none (.Evar (idOf 81) (tfun [(tptr tschar), tulong, (tptr tschar)] .Tvoid)) [(tmp 149 (tptr tschar)), (tmp 150 tulong), (.Evar (idOf 165) (.Tarray tschar (zOfInt 4128) at0))]))))))))))))) (.Ssequence (skip1 (.Sifthenelse (tmp 148 tint) (.Ssequence (skip1 (.Scall (some (idOf 260)) (.Evar (idOf 106) (tfun [(tptr tschar), (tptr tschar)] tint)) [(.Evar (idOf 165) (.Tarray tschar (zOfInt 4128) at0)), (.Evar (idOf 147) (.Tarray tschar (zOfInt 4096) at0))])) (.Sset (idOf 259) (.Ecast (tmp 260 tint) tint))) (.Ssequence (skip1 (.Scall (some (idOf 261)) (.Evar (idOf 140) (tfun [(tptr tschar), (tptr tschar)] tint)) [(.Evar (idOf 165) (.Tarray tschar (zOfInt 4128) at0)), (.Evar (idOf 147) (.Tarray tschar (zOfInt 4096) at0))])) (.Sset (idOf 259) (.Ecast (tmp 261 tint) tint))))) (.Sifthenelse (tmp 259 tint) (.Ssequence (.Ssequence (skip1 (.Scall (some (idOf 256)) (.Evar (idOf 103) (tfun [] (tptr tint))) [])) (.Sset (idOf 170) (.Ederef (tmp 256 (tptr tint)) tint))) (.Ssequence (skip1 (.Scall none (.Evar (idOf 75) (tfun [(tptr tschar)] tint)) [(.Evar (idOf 165) (.Tarray tschar (zOfInt 4128) at0))])) (.Ssequence (.Ssequence (skip1 (.Scall (some (idOf 257)) (.Evar (idOf 103) (tfun [] (tptr tint))) [])) (.Sassign (.Ederef (tmp 257 (tptr tint)) tint) (tmp 170 tint))) (.Ssequence (skip1 (.Sifthenelse (.Ebinop .Oeq (tmp 170 tint) (ci 17 tint) tint) (skip1 (.Sset (idOf 258) (.Ecast (ci 1 tint) tint))) (skip1 (.Sset (idOf 258) (.Ecast (ci 3 tint) tint))))) (.Sreturn (some (tmp 258 tint))))))) .Sskip)))) := rfl

section
variable {O : Fs xi ge} {T : FText xi ge} {a : Arg} {V : ident → block} {rl : FPath} {now : Option Fid} {fd i : Nat} {t : FPath} (C : Cs O T a e m₀ m₁ V)

/-- What is written while the new file is open. -/
def Qw (O : Fs xi ge) (V : ident → block) (b : block) (_ : Z) : Prop := b = O.sig ∨ b = O.err ∨ b = V (idOf 131) ∨ b = V (idOf 141)

/-- The new file `t` is open. -/
structure Op (O : Fs xi ge) (a : Arg) (m₀ m₁ : mem) (V : ident → block) (rl : FPath) (now : Option Fid) (fd i : Nat) (t : FPath) (le : temp_env) (m : mem) : Prop where
  as : As O a m₀ m₁ V rl now le m
  fd_ : PTree.get (idOf 136) le = some (.Vint (ir fd))
  op : ∃ o, O.open_ m fd = some (i, o)
  nam : Str m (V (idOf 165)) t
  new : O.open_ m₀ fd = none

theorem Op.set (h : Op O a m₀ m₁ V rl now fd i t le m) (k : ident) (v : val) (hk : (idOf 136 :: (baseS a).map Prod.fst).contains k = false) : Op O a m₀ m₁ V rl now fd i t (PTree.set k v le) m := by
  simp only [List.contains_cons, Bool.or_eq_false_iff] at hk
  exact ⟨h.as.set k v hk.2, (temps_gso _ _ (by have := hk.1; intro q; rw [q] at this; simp at this)).trans h.fd_, h.op, h.nam, h.new⟩

theorem Op.hd (h : Op O a m₀ m₁ V rl now fd i t le m) : Exec.evalExpr ge e le m (tmp 136 tint) = some (.Vint (ir fd)) := eval_tmp h.fd_

theorem Sy.qw (s : Sy O m m') : Only (Qw O V) m m' := s.only.mono fun _ _ h => h.elim .inl fun h => .inr (.inl h)
theorem Sy'.qw {n} (s : Sy' O (V (idOf 131)) n m m') : Only (Qw O V) m m' := s.only.mono fun _ _ h => h.elim (fun h => h.elim .inl fun h => .inr (.inl h)) fun h => .inr (.inr (.inl h.1))

include C
theorem Cs.q155 : ∀ i, ¬ Qw O V (V (idOf 165)) i := by
  rintro i (q | q | q | q)
  · exact (C.F.var v155).1 q
  · exact (C.F.var v155).2 q
  · exact C.ne v155 v121 (by decide) q
  · exact C.ne v155 v131 (by decide) q

theorem Op.keep (h : Op O a m₀ m₁ V rl now fd i t le m) (w : Only (Qw O V) m m') (er : Er O.err m → Er O.err m') (hf : ∀ g, g ≠ fd → O.open_ m' g = O.open_ m g) (ho : ∃ o, O.open_ m' fd = some (i, o)) : Op O a m₀ m₁ V rl now fd i t le m' :=
  ⟨h.as.keep C (w.mono fun _ _ q => q.imp id (Or.imp id (Or.imp id .inl))) er fun g hg => hf g (by rintro rfl; exact hg h.new), h.fd_, ho, h.nam.keep w C.q155, h.new⟩

/-- `close(fd);` -/
theorem wp_shut (h : Op O a m₀ m₁ V rl now fd i t le m) (hq : ∀ t' m', O.acts t' = [] → Only (SysW O.sig O.err) m m' → As O a m₀ m₁ V rl now le m' → Str m' (V (idOf 165)) t → Q.normal t' e le m') : Wp xi ge fl.fn.file_save (closeS 136) Q e le m := by
  obtain ⟨o, ho⟩ := h.op
  refine wp_close C.A (C.no (by decide)) h.fd_ ho fun t2 m2 a2 s2 o2 => ?_
  exact hq t2 m2 a2 s2.only (h.as.keep C s2.qs s2.er fun g hg => o2 g (by rintro rfl; exact hg h.new)) (h.nam.keep s2.only fun _ q => q.elim (C.F.var v155).1 (C.F.var v155).2)

omit C in
theorem Wrs.fillS {q : List UInt8} {l : List Act} (h : Wrs i 0 q l) (hq : q <+: a.new) : Path (a.GoS rl) (.fill now t i 0) l (.fill now t i q.length) := by
  induction h with
  | nil => exact .nil
  | @snoc s l p h ih =>
    rw [List.length_append]
    refine (ih ((List.prefix_append _ _).trans hq)).append (.one ?_)
    rw [Nat.zero_add]
    exact .fill (by obtain ⟨r, hr⟩ := hq; exact ⟨r, by rw [← hr]; simp⟩)

/-- The new file is written, synced and looked at; then it takes the name. -/
theorem wp_write (h : Op O a m₀ m₁ V rl now fd i t le m) (h0 : O.open_ m fd = some (i, 0)) : Wp xi ge fl.fn.file_save writeS { normal := fun _ _ _ _ => False, ret := ResS O a m₀ rl (.fill now t i 0) } e le m := by
  have ⟨hT, hfo⟩ := h.as.I.text C.F T C.P.text fun b i hb => by
    have := C.P.foot b hb; rintro ((q | q) | q | q)
    · exact this.1 q
    · exact this.2.1 q
    · exact this.2.2.1 q.1
    · exact this.2.2.2 q.1
  apply wp_seq; apply wp_seq; apply wp_seq
  refine wp_run (P := fun t' le m => ∃ g, PTree.get (idOf 241) le = some (Val.of_bool g) ∧ Op O a m₀ m₁ V rl now fd i t le m ∧
    Path (a.GoS rl) (.fill now t i 0) (O.acts t') (if g then .drop (some .err) t else .full now t i)) ?_ ?_
  · apply wp_seq
    refine wp_calls (C.N.text fd i 0 a.xb a.tx a.n a.dos (V (idOf 141))) (C.no (by decide))
      (argsC h.hd rfl (argsC (eval_tmp (h.as.tmp (idOf 92, .Vptr a.xb (ofs 0)) (by simp [baseS]))) rfl (argsC (eval_tmp (h.as.tmp (idOf 85, .Vlong (lr a.n)) (by simp [baseS]))) rfl
        (argsC (eval_tmp (h.as.tmp (idOf 94, Val.of_bool a.dos) (by simp [baseS]))) (by cases a.dos <;> rfl) (args1 (eval_addr' (C.F.lcl.get _ v131)) rfl)))))
      ⟨rfl, hT, C.P.n, C.P.len, h.as.I.room C.F v131 rfl, h0, h.as.I.valid C.F C.F.sig, h.as.I.valid C.F C.F.verr, fun q => (C.P.foot _ ((hfo _).1 q)).1 rfl, fun q => (C.P.foot _ ((hfo _).1 q)).2.1 rfl,
        fun q => C.F.lcl.old (T.old C.P.text ((hfo _).1 q)) v131 rfl, (C.F.var v131).1, (C.F.var v131).2⟩ ?_
    rintro t1 v m1 ⟨s, er, hf, hv⟩
    have h1 : Op O a m₀ m₁ V rl now fd i t le m1 := h.keep C ((Thru.only' s).mono fun b i q => q.elim (fun q => q.elim .inl fun q => .inr (.inl q)) fun q => .inr (.inr (.inr q.1))) er hf
      (hv.elim (fun q => ⟨_, q.2.2.1⟩) fun ⟨_, _, _, _, _, _, _, q⟩ => ⟨_, q⟩)
    have h2 := h1.set (idOf 240) v (by simp [baseS]; decide)
    rcases hv with ⟨rfl, hw1, o1, -⟩ | ⟨rfl, q, l, o', hq, hw1, a1, o1⟩
    · refine wp_if (b := false) (eval_tmp (temps_gss _ _ _)) rfl ?_
      apply wp_seq
      refine wp_calls (C.A.fsync fd i _) (C.no (by decide)) (args1 h2.hd rfl) ⟨rfl, o1⟩ ?_
      rintro t2 v m2 ⟨s2, hf2, hv2⟩
      have h3 := h2.keep C s2.qw s2.er (fun g _ => by rw [hf2]) (by rw [hf2]; exact ⟨_, o1⟩)
      have P1 := Wrs.fillS (a := a) (rl := rl) (now := now) (t := t) hw1 (List.prefix_refl _)
      rcases hv2 with ⟨rfl, a2⟩ | ⟨rfl, a2⟩
      · refine wp_set (v := Val.of_bool false) (eval_cast (eval_tmp (temps_gss _ _ _)) rfl) ⟨rfl, false, temps_gss _ _ _, (h3.set _ _ (by simp [baseS]; decide)).set _ _ (by simp [baseS]; decide), ?_⟩
        simp only [O.app, O.nil, List.append_nil, a2]; exact P1.append (.one (.full (Nat.le_refl _)))
      · refine wp_set (v := Val.of_bool true) (eval_cast (eval_tmp (temps_gss _ _ _)) rfl) ⟨rfl, true, temps_gss _ _ _, (h3.set _ _ (by simp [baseS]; decide)).set _ _ (by simp [baseS]; decide), ?_⟩
        simp only [O.app, O.nil, List.append_nil, a2]; exact P1.append (.one .nofill)
    · refine wp_if (b := true) (eval_tmp (temps_gss _ _ _)) rfl ?_
      refine wp_set (v := .Vint (ir 1)) (by simp only [Exec.evalExpr]) ⟨rfl, true, temps_gss _ _ _, h2.set _ _ (by simp [baseS]; decide), ?_⟩
      rw [append_E0, a1]; exact (Wrs.fillS hw1 hq).append (.one .nofill)
  rintro t1 le m ⟨g, hg, h, P1⟩
  refine wp_run (P := fun t' le m => ∃ g' x, PTree.get (idOf 243) le = some (Val.of_bool g') ∧ Op O a m₀ m₁ V rl now fd i t le m ∧ (g' = false → StAt m (V (idOf 131)) x) ∧
    Path (a.GoS rl) (if g then .drop (some .err) t else .full now t i) (O.acts t') (if g' then .drop (some .err) t else .ready now t i x)) ?_ ?_
  · refine wp_if (eval_tmp hg) (Exec.bool_of_bool _ _ _) ?_
    cases g with
    | true => exact wp_set (v := .Vint (ir 1)) (by simp only [Exec.evalExpr]) ⟨rfl, true, ⟨0, 0, 0, 0⟩, temps_gss _ _ _, h.set _ _ (by simp [baseS]; decide), (by rintro ⟨⟩), by rw [O.nil]; exact .nil⟩
    | false =>
      obtain ⟨o, ho⟩ := h.op
      apply wp_seq
      refine wp_calls (C.A.fstat fd i o (V (idOf 131))) (C.no (by decide)) (argsC h.hd rfl (args1 (eval_addr' (C.F.lcl.get _ v121)) rfl)) ⟨rfl, ho, h.as.I.room C.F v121 (congrArg intOfZ C.L.stsize), (C.F.var v121).1, (C.F.var v121).2⟩ ?_
      rintro t2 v m2 ⟨s2, hf2, hv2⟩
      have h3 := (h.keep C s2.qw s2.er (fun g _ => by rw [hf2]) (by rw [hf2]; exact ⟨_, ho⟩)).set (idOf 244) v (by simp [baseS]; decide)
      rcases hv2 with ⟨rfl, a2⟩ | ⟨x, rfl, a2, hS⟩
      · refine wp_set (v := Val.of_bool true) (eval_cast (eval_tmp (temps_gss _ _ _)) rfl) ⟨rfl, true, ⟨0, 0, 0, 0⟩, temps_gss _ _ _, h3.set _ _ (by simp [baseS]; decide), (by rintro ⟨⟩), ?_⟩
        rw [append_E0, a2]; exact .one .noident
      · refine wp_set (v := Val.of_bool false) (eval_cast (eval_tmp (temps_gss _ _ _)) rfl) ⟨rfl, false, x, temps_gss _ _ _, h3.set _ _ (by simp [baseS]; decide), fun _ => hS, ?_⟩
        rw [append_E0, a2]; exact .one .ident
  rintro t2 le m ⟨g, x, hg, h, hS, P2⟩
  have P := P1.and P2
  refine wp_if (eval_tmp hg) (Exec.bool_of_bool _ _ _) ?_
  cases g with
  | true =>
    apply wp_seq
    refine wp_errG (C.no (by decide)) h.as.I.er fun z => ?_
    have h1 := (h.set (idOf 238) (.Vptr O.err (ofs 0)) (by simp [baseS]; decide)).set (idOf 86) (.Vint z) (by simp [baseS]; decide)
    apply wp_seq
    refine wp_shut C h1 fun t3 m3 a3 _ h3 hs => ?_
    exact wp_after (wp_dropT C (x := 86) (s := 239) h3 hs (temps_gss _ _ _) (by decide)) fun t' v m' r => r.at ((t1 ++ t2) ++ t3) (by flat) (P.and (by rw [a3]; exact .nil))
  | false =>
    apply wp_skip
    apply wp_seq
    refine wp_calls (C.N.ident _ _ x) (C.no (by decide)) (argsC (eval_addr' (C.F.lcl.get _ v121)) rfl (args1 (eval_addr' (C.F.lcl.get _ v157)) rfl))
      ⟨rfl, hS rfl, h.as.I.room C.F v157 (congrArg intOfZ C.L.fsize), C.ne v121 v157 (by decide)⟩ ?_
    rintro t5 v m5 ⟨rfl, w5, hI5⟩
    have hf5 : O.open_ m5 = O.open_ m := O.keep' w5 fun _ q => (C.F.var v157).1 q.1.symm
    have h5 : Op O a m₀ m₁ V rl now fd i t le m5 := ⟨h.as.keep C (w5.mono fun _ _ q => .inr (.inr (.inr (.inr (.inr (.inl q.1)))))) (fun h => h.keep w5 fun _ q => (C.F.var v157).2 q.1.symm) fun g _ => by rw [hf5], h.fd_, by rw [hf5]; exact h.op,
      h.nam.keep w5 fun _ q => C.ne v155 v157 (by decide) q.1, h.new⟩
    apply wp_seq
    refine wp_shut C h5 fun t3 m3 a3 w3 h3 hs => ?_
    apply wp_seq; apply wp_seq; apply wp_skip
    refine wp_set (v := .Vint (ir 0)) (by simp only [Exec.evalExpr]) ?_
    exact wp_after (wp_take C (h3.set (idOf 145) _ (by simp [baseS]; decide)) hs (hI5.keep w3 fun _ _ q => q.elim (C.F.var v157).1 (C.F.var v157).2) (hS rfl).ok (temps_gss _ _ _)) fun t' v m' r => r.at ((t1 ++ t2) ++ t3) (by flat) (P.and (by rw [a3]; exact .nil))

/-- A field of `st`. -/
theorem eval_st {k d : Nat} {v : Lib.Integers.int} (hF : Fld ge tSt (idOf k) d) (hd : d < 2 ^ 64) (h : Mem.load .Mint32 m (V (idOf 131)) (zOfInt (d : Nat)) = some (.Vint v)) : Exec.evalExpr ge e le m (.Efield (.Evar (idOf 131) tSt) (idOf k) tuint) = some (.Vint v) :=
  (eval_fld (o := 0) (c := .Mint32) hF rfl (eval_struct (C.F.lcl.get _ v121)) rfl (by omega)).trans (by rw [Nat.zero_add]; exact h)

omit C in
theorem cast_z (z : Lib.Integers.int) (t1 t2 : type) (h : (t1 = tint ∨ t1 = tuint) ∧ (t2 = tint ∨ t2 = tuint)) : sem_cast (.Vint z) t1 t2 m = some (.Vint z) := by
  rcases h with ⟨rfl | rfl, rfl | rfl⟩ <;> rfl

omit C in
theorem eval_inv {k : Nat} {z : Lib.Integers.int} (h : PTree.get (idOf k) le = some (.Vint z)) : Exec.evalExpr ge e le m (.Eunop .Onotint (tmp k tuint) tuint) = some (.Vint (Lib.Integers.Int.not z)) := by
  simp only [Exec.evalExpr, h]; rfl

/-- The new file gets the old one's rights and owner, or those of a file just made; if it cannot be the old one's, the text goes into the old file. -/
theorem wp_own (h : Op O a m₀ m₁ V rl now fd i t le m) (h0 : O.open_ m fd = some (i, 0)) (hst : now.isSome → StAt2 m (V (idOf 131))) :
    Wp xi ge fl.fn.file_save (.Ssequence J11 writeS) { normal := fun _ _ _ _ => False, ret := ResS O a m₀ rl (.fill now t i 0) } e le m := by
  have nn : O.open_ m fd ≠ none := by rw [h0]; simp
  have kp : ∀ {le m m'}, Op O a m₀ m₁ V rl now fd i t le m → O.open_ m fd = some (i, 0) → Sy O m m' → O.open_ m' = O.open_ m → Op O a m₀ m₁ V rl now fd i t le m' ∧ O.open_ m' fd = some (i, 0) ∧ (StAt2 m (V (idOf 131)) → StAt2 m' (V (idOf 131))) := fun h h0 s o =>
    ⟨h.keep C s.qw s.er (fun g _ => by rw [o]) (by rw [o]; exact ⟨_, h0⟩), by rw [o]; exact h0, fun h => h.keep s.only fun _ _ q => q.elim (C.F.var v121).1 (C.F.var v121).2⟩
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_if (eval_exNow C.L (C.F.lcl.get _ v156) h.as.now_) (Exec.bool_of_bool _ _ _) ?_
  cases now with
  | none =>
    apply wp_seq; apply wp_seq
    refine wp_calls C.S.umask (C.no (by decide)) (args1 (v := .Vint (ir 0)) (by simp only [Exec.evalExpr]) rfl) ⟨_, rfl⟩ ?_
    rintro t1 v m1 ⟨s1, o1, a1, z, rfl⟩
    obtain ⟨h1, h01, -⟩ := kp h h0 s1 o1
    refine wp_set (v := .Vint z) (eval_tmp (temps_gss _ _ _)) ?_
    have h2 := (h1.set (idOf 237) (.Vint z) (by simp [baseS]; decide)).set (idOf 168) (.Vint z) (by simp [baseS]; decide)
    apply wp_seq
    refine wp_calls C.S.umask (C.no (by decide)) (args1 (eval_tmp (temps_gss _ _ _)) rfl) ⟨_, rfl⟩ ?_
    rintro t2 v m2 ⟨s2, o2, a2, z', rfl⟩
    obtain ⟨h3, h03, -⟩ := kp h2 h01 s2 o2
    refine wp_calls (C.S.chmod fd) (C.no (by decide)) (argsC h3.hd rfl (args1 (v := .Vint (Lib.Integers.Int.and (ir 438) (Lib.Integers.Int.not z))) (eval_bin (v := .Vint (ir 438)) (w := .Vint (Lib.Integers.Int.not z)) (by simp only [Exec.evalExpr]) (eval_inv (temps_gss _ _ _)) rfl) rfl)) ⟨⟨_, rfl⟩, by rw [h03]; simp⟩ ?_
    rintro t3 v m3 ⟨s3, o3, hv⟩
    obtain ⟨h4, h04, -⟩ := kp h3 h03 s3 o3
    refine wp_after (wp_write C h4 h04) fun t' v m' r => r.at (t1 ++ (t2 ++ t3)) (by flat) ?_
    simp only [O.app, a1, a2, List.nil_append]
    rcases hv with ⟨-, a3⟩ | ⟨-, a3⟩ <;> rw [a3]
    · exact .nil
    · exact .skip .nil
  | some x =>
    have hS := hst rfl
    apply wp_seq
    refine wp_run (P := fun t' le m => ∃ g, PTree.get (idOf 232) le = some (Val.of_bool g) ∧ Op O a m₀ m₁ V rl (some x) fd i t le m ∧ O.open_ m fd = some (i, 0) ∧ O.acts t' = if g then [.fail] else []) ?_ ?_
    · apply wp_seq
      obtain ⟨md, hmd⟩ := hS.mode
      refine wp_calls (C.S.chmod fd) (C.no (by decide)) (argsC h.hd rfl (args1 (v := .Vint (Lib.Integers.Int.and md (ir 4095))) (eval_bin (eval_st C C.L2.mode (by omega) hmd) (w := .Vint (ir 4095)) (by simp only [Exec.evalExpr]) rfl) rfl)) ⟨⟨_, rfl⟩, nn⟩ ?_
      rintro t1 v m1 ⟨s1, o1, hv⟩
      obtain ⟨h1, h01, k1⟩ := kp h h0 s1 o1
      have hS1 := k1 hS
      have h2 := h1.set (idOf 231) v (by simp [baseS]; decide)
      rcases hv with ⟨rfl, a1⟩ | ⟨rfl, a1⟩
      · refine wp_if (b := false) (eval_tmp (temps_gss _ _ _)) rfl ?_
        apply wp_seq
        refine wp_run (P := fun t' le m => ∃ g, PTree.get (idOf 234) le = some (Val.of_bool g) ∧ Op O a m₀ m₁ V rl (some x) fd i t le m ∧ O.open_ m fd = some (i, 0) ∧ StAt2 m (V (idOf 131)) ∧ O.acts t' = []) ?_ ?_
        · apply wp_seq
          refine wp_calls C.S.euid (C.no (by decide)) (vargs := []) rfl rfl ?_
          rintro t2 v m2 ⟨s2, o2, a2, z, rfl⟩
          obtain ⟨h3, h03, k3⟩ := kp h2 h01 s2 o2
          have hS3 := k3 hS1
          have h4 := h3.set (idOf 233) (.Vint z) (by simp [baseS]; decide)
          obtain ⟨u, hu⟩ := hS3.uid
          refine wp_if (v := Val.of_bool (!Lib.Integers.Int.eq u z)) (eval_bin (eval_st C C.L2.uid (by omega) hu) (eval_tmp (temps_gss _ _ _)) rfl) (Exec.bool_of_bool _ _ _) ?_
          cases (!Lib.Integers.Int.eq u z) with
          | true => exact wp_set (v := .Vint (ir 1)) (by simp only [Exec.evalExpr]) ⟨rfl, true, temps_gss _ _ _, h4.set _ _ (by simp [baseS]; decide), h03, hS3, by rw [append_E0]; exact a2⟩
          | false =>
            apply wp_seq
            refine wp_calls C.S.egid (C.no (by decide)) (vargs := []) rfl rfl ?_
            rintro t3 v m3 ⟨s3, o3, a3, z', rfl⟩
            obtain ⟨h5, h05, k5⟩ := kp h4 h03 s3 o3
            have hS5 := k5 hS3
            obtain ⟨u', hu'⟩ := hS5.gid
            refine wp_set (v := Val.of_bool (!Lib.Integers.Int.eq u' z')) (eval_cast (eval_bin (eval_st C C.L2.gid (by omega) hu') (eval_tmp (temps_gss _ _ _)) rfl) (cast_b _)) ?_
            exact ⟨rfl, _, temps_gss _ _ _, (h5.set _ _ (by simp [baseS]; decide)).set _ _ (by simp [baseS]; decide), h05, hS5, by simp only [O.app, O.nil, List.append_nil, a2, a3]⟩
        rintro t2 le m ⟨g, hg, h, h0, hS, a2⟩
        refine wp_if (eval_tmp hg) (Exec.bool_of_bool _ _ _) ?_
        cases g with
        | true =>
          obtain ⟨u, hu⟩ := hS.uid
          obtain ⟨u', hu'⟩ := hS.gid
          apply wp_seq; apply wp_seq
          refine wp_calls (C.S.chown fd) (C.no (by decide)) (argsC h.hd rfl (argsC (eval_st C C.L2.uid (by omega) hu) rfl (args1 (eval_st C C.L2.gid (by omega) hu') rfl))) ⟨⟨_, _, rfl⟩, by rw [h0]; simp⟩ ?_
          rintro t3 v m3 ⟨s3, o3, hv⟩
          obtain ⟨h5, h05, -⟩ := kp h h0 s3 o3
          have h6 := h5.set (idOf 236) v (by simp [baseS]; decide)
          rcases hv with ⟨rfl, a3⟩ | ⟨rfl, a3⟩
          · refine wp_set (v := Val.of_bool false) (eval_cast (eval_tmp (temps_gss _ _ _)) rfl) ?_
            refine wp_set (v := Val.of_bool false) (eval_cast (eval_tmp (temps_gss _ _ _)) rfl) ?_
            exact ⟨rfl, false, temps_gss _ _ _, (h6.set _ _ (by simp [baseS]; decide)).set _ _ (by simp [baseS]; decide), h05, by simp only [O.app, O.nil, List.append_nil, a1, a2, a3]; rfl⟩
          · refine wp_set (v := Val.of_bool true) (eval_cast (eval_tmp (temps_gss _ _ _)) rfl) ?_
            refine wp_set (v := Val.of_bool true) (eval_cast (eval_tmp (temps_gss _ _ _)) rfl) ?_
            exact ⟨rfl, true, temps_gss _ _ _, (h6.set _ _ (by simp [baseS]; decide)).set _ _ (by simp [baseS]; decide), h05, by simp only [O.app, O.nil, List.append_nil, a1, a2, a3]; rfl⟩
        | false =>
          apply wp_seq; apply wp_skip
          refine wp_set (v := Val.of_bool false) (by simp only [Exec.evalExpr]; rfl) ⟨rfl, false, temps_gss _ _ _, h.set _ _ (by simp [baseS]; decide), h0, by simp only [O.app, O.nil, List.append_nil, a1, a2]; rfl⟩
      · refine wp_if (b := true) (eval_tmp (temps_gss _ _ _)) rfl ?_
        exact wp_set (v := .Vint (ir 1)) (by simp only [Exec.evalExpr]) ⟨rfl, true, temps_gss _ _ _, h2.set _ _ (by simp [baseS]; decide), h01, by rw [append_E0]; exact a1⟩
    rintro t1 le m ⟨g, hg, h, h0, a1⟩
    refine wp_if (eval_tmp hg) (Exec.bool_of_bool _ _ _) ?_
    cases g with
    | false => exact wp_skip (wp_after (wp_write C h h0) fun t' v m' r => r.at t1 (by flat) (by rw [a1]; exact .nil))
    | true =>
      apply wp_seq
      refine wp_shut C h fun t3 m3 a3 _ h3 hs => ?_
      apply wp_seq
      refine wp_rmTmp C h3 hs fun t4 v m4 h4 _ hv => ?_
      refine wp_after (wp_place C (r := 230) h4) fun t' v m' r => r.at (t1 ++ (t3 ++ t4)) (by flat) ?_
      simp only [O.app, a1, a3, List.nil_append]
      refine .step .owner ?_
      rcases hv with ⟨-, a4⟩ | ⟨-, a4⟩ <;> rw [a4]
      · exact .one .dropin
      · exact .one .nodropin
end

end Homeros.Reader.Sv
