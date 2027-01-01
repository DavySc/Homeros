import HomerosProof.Frame

/-! # `save_in_place` of src/file/file.c: each of its runs is a run of the model of Place.lean -/

namespace Homeros.Reader.Sv

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

variable {xi : ExternalCalls} {ge : genv} {Q : Post} {e : env} {le : temp_env} {m m' m₀ m₁ : mem}

/-! ## The contract -/

/-- What the save is given. -/
structure Arg where
  pb : block
  path : FPath
  xb : block
  tx : List UInt8
  n : Nat
  dos : Bool
  ib : block
  seen : Option Fid
  force : Bool
  kb : block
  ksz : Nat

/-- The bytes the file is to hold. -/
abbrev Arg.new (a : Arg) : List UInt8 := crlf a.dos (a.tx.take a.n)
abbrev Arg.Go (a : Arg) : Disk.Place.Pc FPath Fid → Act → Disk.Place.Pc FPath Fid → Prop := Disk.Place.Go a.path a.new a.seen (a.force = true)
/-- What the save writes in memory: `*id` and `kept`. -/
def Arg.W (O : Fs xi ge) (a : Arg) (b : block) (i : Z) : Prop := SysW O.sig O.err b i ∨ Span a.ib 0 40 b i ∨ Span a.kb 0 a.ksz b i
abbrev Arg.vals (a : Arg) (pb : block) : List val := [.Vptr pb (ofs 0), .Vptr a.xb (ofs 0), .Vlong (lr a.n), Val.of_bool a.dos, .Vptr a.ib (ofs 0), Val.of_bool a.force, .Vptr a.kb (ofs 0), .Vlong (lr a.ksz)]

structure Pre (O : Fs xi ge) (T : FText xi ge) (a : Arg) (m : mem) : Prop where
  path : Str m a.pb a.path
  text : T.Is m a.xb a.tx
  n : a.n ≤ a.tx.length
  len : a.tx.length < 2 ^ 61
  seen : IdAt m a.ib a.seen
  ok : ∀ x, a.seen = some x → FidOk x
  rid : Room m a.ib 0 40
  rk : Room m a.kb 0 a.ksz
  k0 : 0 < a.ksz
  k1 : a.ksz < 2 ^ 63
  sig : Mem.valid_block m O.sig
  err : Room m O.err 0 4
  er : Er O.err m
  ne : O.err ≠ O.sig
  is_ : a.ib ≠ O.sig ∧ a.ib ≠ O.err
  ks : a.kb ≠ O.sig ∧ a.kb ≠ O.err ∧ a.kb ≠ a.ib
  ps : a.pb ≠ O.sig ∧ a.pb ≠ O.err ∧ a.pb ≠ a.ib ∧ a.pb ≠ a.kb
  foot : ∀ b, T.foot m a.xb b → b ≠ O.sig ∧ b ≠ O.err ∧ b ≠ a.ib ∧ b ≠ a.kb

/-- What the answer says about where the model stopped. -/
def Fin (a : Arg) (p : Disk.Place.Pc FPath Fid) (v : val) (m : mem) : Prop :=
  (∃ i x, p = .done i x ∧ v = .Vint (ir 0) ∧ IdAt m a.ib (some x) ∧ FidOk x) ∨
  (IdAt m a.ib a.seen ∧ ((p = .stop .changed ∧ v = .Vint (ir 1)) ∨
    (v = .Vint (ir 3) ∧ (p = .stop .err ∨ (∃ i, p = .torn i) ∨ (∃ i, p = .same i) ∨ ∃ i y k, p = .stuck i y k ∧ Str m a.kb (k.b.take (a.ksz - 1))))))

/-- From `p` on: what was done is a run of the model, and the answer fits. -/
def Res (O : Fs xi ge) (a : Arg) (m₀ : mem) (p : Disk.Place.Pc FPath Fid) (t : trace) (v : val) (m' : mem) : Prop :=
  Thru (fun _ => False) (a.W O) m₀ m' ∧ Er O.err m' ∧ (∀ g, O.open_ m₀ g ≠ none → O.open_ m' g = O.open_ m₀ g) ∧ ∃ p', Path a.Go p (O.acts t) p' ∧ Fin a p' v m'

def placeSpec (O : Fs xi ge) (T : FText xi ge) (a : Arg) : FunSpec where
  pre args m := args = a.vals a.pb ∧ Pre O T a m
  post _ m t v m' := Res O a m .start t v m'

/-! ## The body -/

abbrev bakE : expr := .Evar (idOf 141) (.Tarray tschar (zOfInt 4096) at0)
abbrev rmBak : statement := skip1 (.Scall none (.Evar (idOf 71) (tfun [tptr tschar] tint)) [bakE])
abbrev bIf (s : statement) : statement := skip1 (.Sifthenelse (.Ebinop .Oge (tmp 88 tint) (ci 0 tint) tint) s .Sskip)
abbrev tailS : statement := .Ssequence (bIf (closeS 88)) (.Ssequence (closeS 126) (.Ssequence (errP 146 224) (.Ssequence (retI 3)
  (.Ssequence (.Slabel (idOf 148) (.Ssequence (errG 147 225) (.Ssequence (closeS 126) (errP 147 226)))) (retI 3)))))

abbrev vars : List (ident × type) := fl.fn.save_in_place.fn_vars
abbrev base (a : Arg) (fd : Nat) : List (ident × val) :=
  [(idOf 137, .Vptr a.pb (ofs 0)), (idOf 85, .Vptr a.xb (ofs 0)), (idOf 78, .Vlong (lr a.n)), (idOf 87, Val.of_bool a.dos), (idOf 122, .Vptr a.ib (ofs 0)), (idOf 138, Val.of_bool a.force),
    (idOf 139, .Vptr a.kb (ofs 0)), (idOf 140, .Vlong (lr a.ksz)), (idOf 126, .Vint (ir fd))]

/-- What does not change while the body runs. -/
structure Cx (O : Fs xi ge) (T : FText xi ge) (a : Arg) (e : env) (m₀ m₁ : mem) (V : ident → block) (fd : Nat) : Prop where
  F : Fr O vars e m₀ m₁ V (a.W O)
  P : Pre O T a m₀
  A : Ask O
  L : SLayout ge
  fresh : O.open_ m₀ fd = none

/-- Where the body is: the file is open as `fd`, `*id` is as it was. -/
structure At (O : Fs xi ge) (a : Arg) (m₀ m₁ : mem) (V : ident → block) (fd i : Nat) (le : temp_env) (m : mem) : Prop where
  I : In O vars m₀ m₁ V (a.W O) m
  tmp : Tmp le (base a fd)
  fd_ : ∃ o, O.open_ m fd = some (i, o)
  seen : IdAt m a.ib a.seen

section
variable {O : Fs xi ge} {T : FText xi ge} {a : Arg} {V : ident → block} {fd i : Nat} (C : Cx O T a e m₀ m₁ V fd)
include C

theorem Cx.no {k : ident} (h : k ∉ vars.map Prod.fst) : PTree.get k e = none := C.F.lcl.none k h

theorem Cx.vid : Mem.valid_block m₀ a.ib := valid_room C.P.rid (by omega)

omit C in
theorem At.set (h : At O a m₀ m₁ V fd i le m) (k : ident) (v : val) (hk : ((base a fd).map Prod.fst).contains k = false) : At O a m₀ m₁ V fd i (PTree.set k v le) m := ⟨h.I, h.tmp.set k v hk, h.fd_, h.seen⟩

/-- After a call that writes what is the system's. -/
theorem At.sy (h : At O a m₀ m₁ V fd i le m) (s : Sy O m m') (hf : ∀ g, O.open_ m₀ g ≠ none ∨ g = fd → O.open_ m' g = O.open_ m g) : At O a m₀ m₁ V fd i le m' :=
  ⟨h.I.sy C.F s fun g hg => hf g (.inl hg), h.tmp, by rw [hf fd (.inr rfl)]; exact h.fd_, h.seen.keep s.only fun _ _ h => h.elim C.P.is_.1 C.P.is_.2⟩

theorem At.sy' (h : At O a m₀ m₁ V fd i le m) {b n} (s : Sy' O b n m m') (hb : ∃ x ∈ vars, b = V x.1) (hf : ∀ g, O.open_ m₀ g ≠ none ∨ g = fd → O.open_ m' g = O.open_ m g) : At O a m₀ m₁ V fd i le m' :=
  ⟨h.I.sy' C.F s hb fun g hg => hf g (.inl hg), h.tmp, by rw [hf fd (.inr rfl)]; exact h.fd_, h.seen.keep s.only fun _ _ h => h.elim (fun h => h.elim C.P.is_.1 C.P.is_.2) fun h => by
    obtain ⟨x, hx, hb⟩ := hb; exact C.F.lcl.old C.vid hx (hb.symm.trans h.1.symm)⟩

omit C in
theorem vb : ((idOf 141, .Tarray tschar (zOfInt 4096) at0) : ident × type) ∈ vars := .head _

/-- `file_remove(bak);` -/
theorem wp_rmBak {b : FPath} (hs : Str m (V (idOf 141)) b) (hq : ∀ t v m', Sy O m m' → O.open_ m' = O.open_ m → ((good v ∧ O.acts t = [.del b]) ∨ (bad v ∧ O.acts t = [.fail])) → Q.normal t e le m') :
    Wp xi ge fl.fn.save_in_place rmBak Q e le m := by
  refine wp_calls (C.A.remove _ b) (C.no (by decide)) (args1 (eval_array (C.F.lcl.get _ vb)) rfl) ⟨rfl, hs⟩ ?_
  rintro t v m' ⟨s, o, h⟩
  exact hq t v m' s o h

omit C in
/-- An answer after the return. -/
theorem fin0 (F : Fr O vars e m₀ m₁ V (a.W O)) (h : In O vars m₀ m₁ V (a.W O) m) {p : Disk.Place.Pc FPath Fid} {v : val} (hF : ∀ m', (∀ b o, IdAt m b o → Mem.valid_block m₀ b → IdAt m' b o) → (∀ b s, Str m b s → Mem.valid_block m₀ b → Str m' b s) → Fin a p v m') :
    ∃ m', Mem.free_list m (blocks_of_env ge e) = some m' ∧ Res O a m₀ p E0 v m' := by
  obtain ⟨m', f, t, er, o, u⟩ := h.leave F
  refine ⟨m', f, t, er, o, p, by rw [O.nil]; exact .nil, hF m' (fun b o hI hb => ?_) fun b s hS hb => ⟨hS.1.keep u fun _ _ => hb, hS.2⟩⟩
  have k : ∀ {c d v}, Mem.load c m b d = some v → Mem.load c m' b d = some v := fun h => Mem.load_unchanged_on _ _ _ _ _ _ _ u (fun _ _ => hb) h
  cases o with
  | none => exact k hI
  | some x => exact ⟨k hI.1, k hI.2.1, k hI.2.2.1, k hI.2.2.2.1, k hI.2.2.2.2⟩

theorem Cx.fin (h : In O vars m₀ m₁ V (a.W O) m) {p : Disk.Place.Pc FPath Fid} {v : val} (hF : ∀ m', (∀ b o, IdAt m b o → Mem.valid_block m₀ b → IdAt m' b o) → (∀ b s, Str m b s → Mem.valid_block m₀ b → Str m' b s) → Fin a p v m') :
    ∃ m', Mem.free_list m (blocks_of_env ge e) = some m' ∧ Res O a m₀ p E0 v m' := fin0 C.F h hF

/-- The end of a save that failed: `b`, if it is open, and `fd` are closed. -/
theorem wp_tail (h : At O a m₀ m₁ V fd i le m) {z : Lib.Integers.int} (hz : PTree.get (idOf 146) le = some (.Vint z)) {w : Int} (hw : PTree.get (idOf 88) le = some (.Vint (ir w))) (h1 : -2 ^ 31 ≤ w) (h2 : w < 2 ^ 31)
    (hb : 0 ≤ w → ∃ (fb : Nat) (x : Nat × Nat), w = fb ∧ O.open_ m fb = some x ∧ O.open_ m₀ fb = none ∧ fb ≠ fd) {p : Disk.Place.Pc FPath Fid}
    (hp : p = .stop .err ∨ (∃ i, p = .torn i) ∨ (∃ i, p = .same i) ∨ ∃ i y k, p = .stuck i y k ∧ Str m a.kb (k.b.take (a.ksz - 1))) :
    Wp xi ge fl.fn.save_in_place tailS { normal := fun _ _ _ _ => False, ret := Res O a m₀ p } e le m := by
  have hn : PTree.get (idOf 111) e = none := C.no (by decide)
  have hk : ∀ {m m'}, Sy O m m' → Str m a.kb = Str m a.kb ∧ ∀ s, Str m a.kb s → Str m' a.kb s := fun s => ⟨rfl, fun _ hs => hs.keep s.only fun _ h => h.elim C.P.ks.1 C.P.ks.2.1⟩
  -- from here on
  have key : ∀ (T : trace) (m : mem), O.acts T = [] → At O a m₀ m₁ V fd i le m →
      (p = .stop .err ∨ (∃ i, p = .torn i) ∨ (∃ i, p = .same i) ∨ ∃ i y k, p = .stuck i y k ∧ Str m a.kb (k.b.take (a.ksz - 1))) →
      Wp xi ge fl.fn.save_in_place (.Ssequence (closeS 126) (.Ssequence (errP 146 224) (.Ssequence (retI 3) (.Ssequence (.Slabel (idOf 148) (.Ssequence (errG 147 225) (.Ssequence (closeS 126) (errP 147 226)))) (retI 3)))))
        { normal := fun _ _ _ _ => False, ret := fun t => Res O a m₀ p (T ++ t) } e le m := by
    intro T m hT h hp
    obtain ⟨o, ho⟩ := h.fd_
    apply wp_seq
    refine wp_close C.A hn (h.tmp (idOf 126, .Vint (ir fd)) (by simp [base])) ho fun t1 m2 a1 s1 o1 => ?_
    have hI : In O vars m₀ m₁ V (a.W O) m2 := h.I.sy C.F s1 fun g hg => o1 g fun e => hg (e ▸ C.fresh)
    have hS : IdAt m2 a.ib a.seen := h.seen.keep s1.only fun _ _ h => h.elim C.P.is_.1 C.P.is_.2
    apply wp_seq
    refine wp_errP (C.no (by decide)) C.F.ne (hI.rerr C.F) hz (by decide) fun m3 s3 o3 => ?_
    have hI := hI.sy C.F s3 fun g _ => by rw [o3]
    have hS : IdAt m3 a.ib a.seen := hS.keep s3.only fun _ _ h => h.elim C.P.is_.1 C.P.is_.2
    apply wp_seq
    refine wp_retI rfl ?_
    obtain ⟨m', f, t, er, o, u⟩ := hI.leave C.F
    have k : ∀ {c d v}, Mem.load c m3 a.ib d = some v → Mem.load c m' a.ib d = some v := fun h => Mem.load_unchanged_on _ _ _ _ _ _ _ u (fun _ _ => C.vid) h
    have hS : IdAt m' a.ib a.seen := by
      revert hS; cases a.seen with
      | none => exact k
      | some x => exact fun hI => ⟨k hI.1, k hI.2.1, k hI.2.2.1, k hI.2.2.2.1, k hI.2.2.2.2⟩
    refine ⟨m', f, t, er, o, p, ?_, .inr ⟨hS, .inr ⟨rfl, hp.imp id (Or.imp id (Or.imp id fun ⟨i, y, k, h1, h2⟩ => ⟨i, y, k, h1, ?_⟩))⟩⟩⟩
    · simp only [O.app, O.nil, hT, a1, List.append_nil]; exact .nil
    · have h3 := (hk s3).2 _ ((hk s1).2 _ h2)
      exact ⟨h3.1.keep u fun _ _ => valid_room C.P.rk C.P.k0, h3.2⟩
  have ev : ∀ {m : mem}, Exec.evalExpr ge e le m (.Ebinop .Oge (tmp 88 tint) (ci 0 tint) tint) = some (Val.of_bool (decide (0 ≤ w))) := by
    intro m; exact eval_bin (eval_tmp hw) (w := .Vint (ir 0)) (by simp only [Exec.evalExpr]) (ge0 h1 h2)
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_if (b := decide (0 ≤ w)) ev (Exec.bool_of_bool _ _ _) ?_
  by_cases h0 : 0 ≤ w
  · rw [decide_eq_true h0]
    obtain ⟨fb, x, rfl, hx, hx0, hne⟩ := hb h0
    refine wp_close C.A hn hw hx fun t1 m2 a1 s1 o1 => ?_
    refine wp_after (key t1 m2 a1 (h.sy C s1 fun g hg => o1 g ?_) (hp.imp id (Or.imp id (Or.imp id fun ⟨i, y, k, h1, h2⟩ => ⟨i, y, k, h1, (hk s1).2 _ h2⟩)))) fun t v m' h => ?_
    · rintro rfl; exact hg.elim (fun h => h hx0) hne
    · exact h
  · rw [decide_eq_false h0]
    exact wp_skip (wp_after (key E0 m O.nil h hp) fun t v m' h => h)

end

end Homeros.Reader.Sv
