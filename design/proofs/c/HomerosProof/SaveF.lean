import HomerosProof.AskS
import HomerosProof.SaveIn
import HomerosProof.BaseText

/-! # `file_save` of src/file/file.c: the state of its body, going on in place, and its end -/

namespace Homeros.Reader.Sv

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

variable {xi : ExternalCalls} {ge : genv} {Q : Post} {e : env} {le : temp_env} {m m' m₀ m₁ : mem}

abbrev PcS := Disk.Pc FPath Fid
abbrev Arg.GoS (a : Arg) (rl : FPath) : PcS → Act → PcS → Prop := Disk.Go rl a.new a.seen (a.force = true)
/-- The same save, of the file that the name stands for. -/
abbrev Arg.at (a : Arg) (rb : block) (rl : FPath) : Arg := { a with pb := rb, path := rl }

/-- What the answer says about where the model of Swap.lean stopped. -/
def FinS (a : Arg) (p : PcS) (v : val) (m : mem) : Prop :=
  (∃ r t i x s, p = .done r t i x s ∧ IdAt m a.ib (some x) ∧ FidOk x ∧ (r = .kept → Str m a.kb (t.take (a.ksz - 1))) ∧ ((s = false ∧ v = .Vint (ir 4)) ∨ (s = true ∧ ((r = .ok ∧ v = .Vint (ir 0)) ∨ (r = .kept ∧ v = .Vint (ir 2)))))) ∨
  (IdAt m a.ib a.seen ∧ ((p = .stop .changed ∧ v = .Vint (ir 1)) ∨ (p = .stop .err ∧ v = .Vint (ir 3))))

/-- From `p` on: a run of Swap.lean, or one that goes on in Place.lean. -/
def End (a : Arg) (rl : FPath) (p : PcS) (l : List Act) (v : val) (m : mem) : Prop :=
  (∃ q, Path (a.GoS rl) p l q ∧ FinS a q v m) ∨ ∃ l1 l2 q, l = l1 ++ l2 ∧ Path (a.GoS rl) p l1 .place ∧ Path (a.at a.pb rl).Go .start l2 q ∧ Fin a q v m

def ResS (O : Fs xi ge) (a : Arg) (m₀ : mem) (rl : FPath) (p : PcS) (t : trace) (v : val) (m' : mem) : Prop :=
  Thru (fun _ => False) (a.W O) m₀ m' ∧ Er O.err m' ∧ (∀ g, O.open_ m₀ g ≠ none → O.open_ m' g = O.open_ m₀ g) ∧ End a rl p (O.acts t) v m'

theorem ResS.at {O : Fs xi ge} {a : Arg} {rl : FPath} {p q T t' v} (r : ResS O a m₀ rl q t' v m') (tt : trace) (hT : T = tt ++ t') (P : Path (a.GoS rl) p (O.acts tt) q) : ResS O a m₀ rl p T v m' := by
  subst hT
  refine ⟨r.1, r.2.1, r.2.2.1, ?_⟩
  rw [O.app]
  rcases r.2.2.2 with ⟨z, h1, h2⟩ | ⟨l1, l2, z, h1, h2, h3⟩
  · exact .inl ⟨z, P.append h1, h2⟩
  · exact .inr ⟨_ ++ l1, l2, z, by rw [h1, List.append_assoc], P.append h2, h3⟩

abbrev varsS : List (ident × type) := fl.fn.file_save.fn_vars
abbrev baseS (a : Arg) : List (ident × val) :=
  [(idOf 85, .Vptr a.xb (ofs 0)), (idOf 78, .Vlong (lr a.n)), (idOf 87, Val.of_bool a.dos), (idOf 122, .Vptr a.ib (ofs 0)), (idOf 138, Val.of_bool a.force), (idOf 139, .Vptr a.kb (ofs 0)), (idOf 140, .Vlong (lr a.ksz))]

abbrev inplaceTy : List type := [tptr tschar, tptr tTx, tulong, tint, tptr tFid, tint, tptr tschar, tulong]

/-- What does not change while the body runs. -/
structure Cs (O : Fs xi ge) (T : FText xi ge) (a : Arg) (e : env) (m₀ m₁ : mem) (V : ident → block) : Prop where
  F : Fr O varsS e m₀ m₁ V (a.W O)
  P : Pre O T a m₀
  A : Ask O
  S : AskS O
  L : SLayout ge
  L2 : SLayout2 ge
  N : Fns O T
  move : ∀ tb pb t p, Calls xi ge (idOf 130) [tptr tschar, tptr tschar] tint (moveSpec O tb pb t p)
  place : ∀ a', Calls xi ge (idOf 149) inplaceTy tint (placeSpec O T a')

/-- What is written once the name is known and looked at. -/
def Qs (O : Fs xi ge) (V : ident → block) (b : block) (_ : Z) : Prop := b = O.sig ∨ b = O.err ∨ b = V (idOf 121) ∨ b = V (idOf 131) ∨ b = V (idOf 155) ∨ b = V (idOf 157) ∨ b = V (idOf 159)

/-- Where the body is. -/
structure As (O : Fs xi ge) (a : Arg) (m₀ m₁ : mem) (V : ident → block) (rl : FPath) (now : Option Fid) (le : temp_env) (m : mem) : Prop where
  I : In O varsS m₀ m₁ V (a.W O) m
  tmp : Tmp le (baseS a)
  seen : IdAt m a.ib a.seen
  real : Str m (V (idOf 137)) rl
  now_ : IdAt m (V (idOf 156)) now
  ok : ∀ x, now = some x → FidOk x

abbrev realE : expr := .Evar (idOf 137) (.Tarray tschar (zOfInt 4096) at0)
abbrev tmpE : expr := .Evar (idOf 155) (.Tarray tschar (zOfInt 4128) at0)
abbrev rmTmp : statement := skip1 (.Scall none (.Evar (idOf 71) (tfun [tptr tschar] tint)) [tmpE])
abbrev placeS (r : Nat) : statement := .Ssequence (skip1 (.Scall (some (idOf r)) (.Evar (idOf 149) (tfun inplaceTy tint)) [realE, tmp 85 (tptr tTx), tmp 78 tulong, tmp 87 tint, tmp 122 (tptr tFid), tmp 138 tint, tmp 139 (tptr tschar), tmp 140 tulong]))
  (.Sreturn (some (tmp r tint)))
abbrev endS : statement := .Ssequence (skip1 (.Sassign (.Ederef (tmp 122 (tptr tFid)) tFid) (.Evar (idOf 157) tFid)))
  (.Ssequence (.Ssequence (skip1 (.Scall (some (idOf 236)) (.Evar (idOf 75) (tfun [tptr tschar] tint)) [realE]))
    (.Sifthenelse (tmp 236 tint) (skip1 (.Sset (idOf 237) (.Ecast (ci 4 tint) tint))) (skip1 (.Sset (idOf 237) (.Ecast (tmp 135 tint) tint))))) (.Sreturn (some (tmp 237 tint))))

section
variable {O : Fs xi ge} {T : FText xi ge} {a : Arg} {V : ident → block} {rl : FPath} {now : Option Fid} (C : Cs O T a e m₀ m₁ V)

theorem v137 : ((idOf 137, .Tarray tschar (zOfInt 4096) at0) : ident × type) ∈ varsS := by decide
theorem v155 : ((idOf 155, .Tarray tschar (zOfInt 4128) at0) : ident × type) ∈ varsS := by decide
theorem v121 : ((idOf 121, tSt) : ident × type) ∈ varsS := by decide
theorem v131 : ((idOf 131, tlong) : ident × type) ∈ varsS := by decide
theorem v156 : ((idOf 156, tFid) : ident × type) ∈ varsS := by decide
theorem v157 : ((idOf 157, tFid) : ident × type) ∈ varsS := by decide
theorem v159 : ((idOf 159, tFid) : ident × type) ∈ varsS := by decide

theorem As.set (h : As O a m₀ m₁ V rl now le m) (k : ident) (v : val) (hk : ((baseS a).map Prod.fst).contains k = false) : As O a m₀ m₁ V rl now (PTree.set k v le) m := ⟨h.I, h.tmp.set k v hk, h.seen, h.real, h.now_, h.ok⟩

include C
theorem Cs.no {k : ident} (h : k ∉ varsS.map Prod.fst) : PTree.get k e = none := C.F.lcl.none k h
theorem Cs.vid : Mem.valid_block m₀ a.ib := valid_room C.P.rid (by omega)
theorem Cs.vkb : Mem.valid_block m₀ a.kb := valid_room C.P.rk C.P.k0
theorem Cs.ne {x y : ident × type} (hx : x ∈ varsS) (hy : y ∈ varsS) (h : x.1 ≠ y.1) : V x.1 ≠ V y.1 := fun q => h (C.F.lcl.inj _ hx _ hy q)

theorem Cs.qv {x : ident × type} (hx : x ∈ varsS) (h : x.1 ∉ [idOf 121, idOf 131, idOf 155, idOf 157, idOf 159]) : ∀ i, ¬ Qs O V (V x.1) i := by
  simp only [List.mem_cons, List.not_mem_nil, or_false, not_or] at h
  rintro i (q | q | q | q | q | q | q)
  · exact (C.F.var hx).1 q
  · exact (C.F.var hx).2 q
  · exact C.ne hx v121 h.1 q
  · exact C.ne hx v131 h.2.1 q
  · exact C.ne hx v155 h.2.2.1 q
  · exact C.ne hx v157 h.2.2.2.1 q
  · exact C.ne hx v159 h.2.2.2.2 q
theorem Cs.qo {b : block} (hb : Mem.valid_block m₀ b) (h1 : b ≠ O.sig) (h2 : b ≠ O.err) : ∀ i, ¬ Qs O V b i := by
  rintro i (q | q | q | q | q | q | q)
  · exact h1 q
  · exact h2 q
  · exact C.F.lcl.old hb v121 q.symm
  · exact C.F.lcl.old hb v131 q.symm
  · exact C.F.lcl.old hb v155 q.symm
  · exact C.F.lcl.old hb v157 q.symm
  · exact C.F.lcl.old hb v159 q.symm

theorem As.keep (h : As O a m₀ m₁ V rl now le m) (w : Only (Qs O V) m m') (er : Er O.err m → Er O.err m') (hf : ∀ g, O.open_ m₀ g ≠ none → O.open_ m' g = O.open_ m g) : As O a m₀ m₁ V rl now le m' := by
  refine ⟨⟨h.I.only.trans (w.mono fun b i q => ?_), er h.I.er, fun g hg => (hf g hg).trans (h.I.fds g hg)⟩, h.tmp, h.seen.keep w fun i _ => C.qo C.vid C.P.is_.1 C.P.is_.2 i,
    h.real.keep w (C.qv v137 (by decide)), h.now_.keep w fun i _ => C.qv v156 (by decide) i, h.ok⟩
  rcases q with q | q | q | q | q | q | q
  · exact .inr (.inl (.inl q))
  · exact .inr (.inl (.inr q))
  · exact .inl ⟨_, v121, q⟩
  · exact .inl ⟨_, v131, q⟩
  · exact .inl ⟨_, v155, q⟩
  · exact .inl ⟨_, v157, q⟩
  · exact .inl ⟨_, v159, q⟩

omit C in
theorem Sy.qs (s : Sy O m m') : Only (Qs O V) m m' := s.only.mono fun _ _ h => h.elim .inl fun h => .inr (.inl h)
omit C in
theorem Sy'.qs {x : ident} {n} (s : Sy' O (V x) n m m') (hx : x = idOf 121 ∨ x = idOf 131 ∨ x = idOf 155 ∨ x = idOf 157 ∨ x = idOf 159) : Only (Qs O V) m m' := s.only.mono fun b i h => by
  rcases h with (h | h) | h
  · exact .inl h
  · exact .inr (.inl h)
  · rcases hx with rfl | rfl | rfl | rfl | rfl
    · exact .inr (.inr (.inl h.1))
    · exact .inr (.inr (.inr (.inl h.1)))
    · exact .inr (.inr (.inr (.inr (.inl h.1))))
    · exact .inr (.inr (.inr (.inr (.inr (.inl h.1)))))
    · exact .inr (.inr (.inr (.inr (.inr (.inr h.1)))))

/-- Returning with `v`. -/
theorem Cs.fin (I : In O varsS m₀ m₁ V (a.W O) m) {p : PcS} {v : val}
    (hF : ∀ m', (∀ b o, IdAt m b o → Mem.valid_block m₀ b → IdAt m' b o) → (∀ b s, Str m b s → Mem.valid_block m₀ b → Str m' b s) → FinS a p v m') :
    ∃ m', Mem.free_list m (blocks_of_env ge e) = some m' ∧ ResS O a m₀ rl p E0 v m' := by
  obtain ⟨m', f, t, er, o, u⟩ := I.leave C.F
  refine ⟨m', f, t, er, o, .inl ⟨p, by rw [O.nil]; exact .nil, hF m' (fun b o hI hb => ?_) fun b s hS hb => ⟨hS.1.keep u fun _ _ => hb, hS.2⟩⟩⟩
  have k : ∀ {c d v}, Mem.load c m b d = some v → Mem.load c m' b d = some v := fun h => Mem.load_unchanged_on _ _ _ _ _ _ _ u (fun _ _ => hb) h
  cases o with
  | none => exact k hI
  | some x => exact ⟨k hI.1, k hI.2.1, k hI.2.2.1, k hI.2.2.2.1, k hI.2.2.2.2⟩

/-- `return save_in_place(real, ...);` -/
theorem wp_place {r : Nat} (h : As O a m₀ m₁ V rl now le m) : Wp xi ge fl.fn.file_save (placeS r) { normal := fun _ _ _ _ => False, ret := ResS O a m₀ rl .place } e le m := by
  have ⟨hT, hfo⟩ := h.I.text C.F T C.P.text fun b i hb => by
    have := C.P.foot b hb; rintro ((q | q) | q | q)
    · exact this.1 q
    · exact this.2.1 q
    · exact this.2.2.1 q.1
    · exact this.2.2.2 q.1
  have P' : Pre O T (a.at (V (idOf 137)) rl) m := by
    refine ⟨h.real, hT, C.P.n, C.P.len, h.seen, C.P.ok, (C.P.rid.keep C.F.lcl.ent.only).keep h.I.only, (C.P.rk.keep C.F.lcl.ent.only).keep h.I.only, C.P.k0, C.P.k1, h.I.valid C.F C.F.sig, h.I.rerr C.F, h.I.er, C.P.ne, C.P.is_, C.P.ks,
      ⟨(C.F.var v137).1, (C.F.var v137).2, C.F.lcl.old C.vid v137, C.F.lcl.old C.vkb v137⟩, fun b hb => C.P.foot b ((hfo b).1 hb)⟩
  apply wp_seq
  refine wp_calls (C.place (a.at (V (idOf 137)) rl)) (C.no (by decide)) (argsC (eval_array (C.F.lcl.get _ v137)) rfl (argsC (eval_tmp (h.tmp (idOf 85, .Vptr a.xb (ofs 0)) (by simp [baseS]))) rfl
    (argsC (eval_tmp (h.tmp (idOf 78, .Vlong (lr a.n)) (by simp [baseS]))) rfl (argsC (eval_tmp (h.tmp (idOf 87, Val.of_bool a.dos) (by simp [baseS]))) (by cases a.dos <;> rfl)
    (argsC (eval_tmp (h.tmp (idOf 122, .Vptr a.ib (ofs 0)) (by simp [baseS]))) rfl (argsC (eval_tmp (h.tmp (idOf 138, Val.of_bool a.force) (by simp [baseS]))) (by cases a.force <;> rfl)
    (argsC (eval_tmp (h.tmp (idOf 139, .Vptr a.kb (ofs 0)) (by simp [baseS]))) rfl (args1 (eval_tmp (h.tmp (idOf 140, .Vlong (lr a.ksz)) (by simp [baseS]))) rfl)))))))) ⟨rfl, P'⟩ ?_
  rintro t v m1 ⟨th, er, hf, p, hp, hF⟩
  have I1 : In O varsS m₀ m₁ V (a.W O) m1 := ⟨h.I.only.trans ((Thru.only' th).mono fun _ _ q => .inr q), er, fun g hg => (hf g (by rw [h.I.fds g hg]; exact hg)).trans (h.I.fds g hg)⟩
  obtain ⟨m3, f, t3, er3, o3, u⟩ := I1.leave C.F
  have hv : ∃ z, v = .Vint z := by
    rcases hF with ⟨_, _, _, h, _⟩ | ⟨_, ⟨_, h⟩ | ⟨h, _⟩⟩ <;> exact ⟨_, h⟩
  obtain ⟨z, rfl⟩ := hv
  refine wp_return_some (eval_tmp (temps_gss _ _ _)) rfl f ⟨t3, er3, o3, .inr ⟨[], O.acts (t ++ E0), p, rfl, .nil, by rw [append_E0]; exact hp, ?_⟩⟩
  have kI : ∀ {b o}, IdAt m1 b o → Mem.valid_block m₀ b → IdAt m3 b o := fun {b o} hI hb => by
    have k : ∀ {c d v}, Mem.load c m1 b d = some v → Mem.load c m3 b d = some v := fun h => Mem.load_unchanged_on _ _ _ _ _ _ _ u (fun _ _ => hb) h
    cases o with
    | none => exact k hI
    | some x => exact ⟨k hI.1, k hI.2.1, k hI.2.2.1, k hI.2.2.2.1, k hI.2.2.2.2⟩
  rcases hF with ⟨i, x, h1, h2, h3, h4⟩ | ⟨h1, h2⟩
  · exact .inl ⟨i, x, h1, h2, kI h3 C.vid, h4⟩
  · exact .inr ⟨kI h1 C.vid, h2.imp id fun q => ⟨q.1, q.2.imp id (Or.imp id (Or.imp id fun ⟨i, y, k, h, hs⟩ => ⟨i, y, k, h, hs.1.keep u fun _ _ => C.vkb, hs.2⟩))⟩⟩
end

end Homeros.Reader.Sv
