import HomerosProof.QStr
import HomerosProof.PSource
import HomerosProof.Split

/-! # Cutting a script: what src/sql/run.c and the lexer stand on, and how their code is read

The unit asks nothing of the world that is seen from outside, so the traces of its calls say nothing (`A.acts t = []`); `Go` leaves them out. -/

namespace Homeros.Reader.Sp

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source
open Homeros.Reader.Sv (nullP ld8)
open Homeros.Reader.Sq (ev_ci vp cp)
open Homeros.Split (ch)

variable {xi : ExternalCalls} {ge : genv} {A : Sq.Out xi} {tb rb : block} {s : List UInt8} {f : function} {e : env} {le : temp_env} {m m' m'' : mem}

/-! ## Code that is not heard -/

/-- From here `t` ends in `N`, breaks in `B` or returns in `R`, and nothing outside hears of it. -/
def Go (A : Sq.Out xi) (ge : genv) (f : function) (t : statement) (N B : temp_env → mem → Prop) (R : val → mem → Prop) (e : env) (le : temp_env) (m : mem) : Prop :=
  Wp xi ge f t { normal := fun t e' le m => A.acts t = [] ∧ e' = e ∧ N le m, brk := fun t e' le m => A.acts t = [] ∧ e' = e ∧ B le m, ret := fun t v m => A.acts t = [] ∧ R v m } e le m

variable {t1 t2 t : statement} {N N' B B' : temp_env → mem → Prop} {R : val → mem → Prop}

theorem up {Q Q' : Post} (h : Wp xi ge f t Q e le m) (hn : ∀ t e le m, Q.normal t e le m → Q'.normal t e le m) (hb : ∀ t e le m, Q.brk t e le m → Q'.brk t e le m)
    (hc : ∀ t e le m, Q.cont t e le m → Q'.cont t e le m) (hr : ∀ t v m, Q.ret t v m → Q'.ret t v m) : Wp xi ge f t Q' e le m := wp_conseq hn hb hc hr h

theorem quiet2 {a b : trace} (h : A.acts a = []) (h' : A.acts b = []) : A.acts (a ++ b) = [] := by rw [A.app, h, h']; rfl

theorem go_mono (h : Go A ge f t N B R e le m) (hN : ∀ le m, N le m → N' le m) (hB : ∀ le m, B le m → B' le m) : Go A ge f t N' B' R e le m :=
  up h (fun _ _ _ _ h => ⟨h.1, h.2.1, hN _ _ h.2.2⟩) (fun _ _ _ _ h => ⟨h.1, h.2.1, hB _ _ h.2.2⟩) (fun _ _ _ _ h => h) (fun _ _ _ h => h)

theorem go_seq (h : Go A ge f t1 (fun le m => Go A ge f t2 N B R e le m) B R e le m) : Go A ge f (.Ssequence t1 t2) N B R e le m := by
  apply wp_seq
  refine up h ?_ (fun _ _ _ _ h => h) (fun _ _ _ _ h => h) (fun _ _ _ h => h)
  rintro t e' le' m' ⟨hq, rfl, h⟩
  exact up h (fun _ _ _ _ h => ⟨quiet2 hq h.1, h.2⟩) (fun _ _ _ _ h => ⟨quiet2 hq h.1, h.2⟩) (fun _ _ _ _ h => h) (fun _ _ _ h => ⟨quiet2 hq h.1, h.2⟩)

theorem go_skip (h : N le m) : Go A ge f .Sskip N B R e le m := wp_skip ⟨A.nil, rfl, h⟩
theorem go_s (h : Go A ge f t N B R e le m) : Go A ge f (skip1 t) N B R e le m := go_seq (go_skip h)
theorem go_break (h : B le m) : Go A ge f .Sbreak N B R e le m := wp_break ⟨A.nil, rfl, h⟩
theorem go_set {i : ident} {a : expr} {v : val} (hv : Exec.evalExpr ge e le m a = some v) (h : N (PTree.set i v le) m) : Go A ge f (.Sset i a) N B R e le m := wp_set hv ⟨A.nil, rfl, h⟩
theorem go_if {a : expr} {b : Bool} (hv : Exec.evalExpr ge e le m a = some (Val.of_bool b)) (ht : typeof a = tint) (h1 : b = true → Go A ge f t1 N B R e le m) (h2 : b = false → Go A ge f t2 N B R e le m) :
    Go A ge f (.Sifthenelse a t1 t2) N B R e le m := by
  refine wp_if hv (b := b) (by rw [ht]; simp) ?_
  cases b with
  | true => exact h1 rfl
  | false => exact h2 rfl
theorem go_call {o : Option ident} {i : ident} {S : FunSpec} {targs : List type} {tres : type} {al : List expr} {vargs : List val} (hn : Calls xi ge i targs tres S) (he : PTree.get i e = none)
    (ha : Exec.evalExprlist ge e le m al targs = some vargs) (hp : S.pre vargs m) (h : ∀ t v m', S.post vargs m t v m' → A.acts t = [] ∧ N (set_opttemp o v le) m') :
    Go A ge f (.Scall o (.Evar i (tfun targs tres)) al) N B R e le m := wp_calls' hn he ha hp fun t v m' q => ⟨(h t v m' q).1, rfl, (h t v m' q).2⟩
theorem go_ret {a : expr} {v w : val} {m' : mem} (ha : Exec.evalExpr ge e le m a = some v) (hc : sem_cast v (typeof a) f.fn_return m = some w) (hf : Mem.free_list m (blocks_of_env ge e) = some m') (h : R w m') :
    Go A ge f (.Sreturn (some a)) N B R e le m := by
  apply wp_return_some_eval; rw [ha]; simp only [hc, hf]; exact ⟨A.nil, h⟩

/-- A loop: `I n` before the body, `J n` before the step; `n` goes down. -/
theorem go_loop {I J : Nat → temp_env → mem → Prop} (hb : ∀ n le m, I n le m → Go A ge f t1 (J n) N R e le m) (hi : ∀ n le m, J n le m → Go A ge f t2 (fun le m => ∃ n' < n, I n' le m) N R e le m) {n : Nat} (h : I n le m) :
    Go A ge f (.Sloop t1 t2) N B R e le m := by
  refine wp_loop (I := fun n t e' le m => A.acts t = [] ∧ e' = e ∧ I n le m) (J := fun n t e' le m => A.acts t = [] ∧ e' = e ∧ J n le m) ?_ ?_ ⟨A.nil, rfl, h⟩
  · rintro n t e' le m ⟨hq, rfl, h⟩
    exact up (hb n le m h) (fun _ _ _ _ h => ⟨quiet2 hq h.1, h.2⟩) (fun _ _ _ _ h => ⟨quiet2 hq h.1, h.2⟩) (fun _ _ _ _ h => h.elim) (fun _ _ _ h => ⟨quiet2 hq h.1, h.2⟩)
  · rintro n t e' le m ⟨hq, rfl, h⟩
    exact up (hi n le m h) (fun _ _ _ _ ⟨h1, h2, n', hn, h3⟩ => ⟨n', hn, quiet2 hq h1, h2, h3⟩) (fun _ _ _ _ h => ⟨quiet2 hq h.1, h.2⟩) (fun _ _ _ _ h => h.elim) (fun _ _ _ h => ⟨quiet2 hq h.1, h.2⟩)

/-- A function without variables in memory, by what it makes of its arguments. -/
theorem func {fn : function} {args : List val} {P : mem → Prop} {R : mem → val → mem → Prop} (hv : fn.fn_vars = []) (hp : (fn.fn_params.map Prod.fst).Nodup) (hd : ∀ x ∈ fn.fn_params.map Prod.fst, ∀ y ∈ fn.fn_temps.map Prod.fst, x ≠ y)
    {le : temp_env} (hb : bind_parameter_temps fn.fn_params args (create_undef_temps fn.fn_temps) = some le)
    (h : ∀ m, P m → Go A ge fn fn.fn_body (fun _ _ => False) (fun _ _ => False) (R m) empty_env le m) :
    Satisfies xi ge (.Internal fn) { pre := fun a m => a = args ∧ P m, post := fun _ m t v m' => A.acts t = [] ∧ R m v m' } := by
  refine Homeros.Reader.Sq.plain hv hp hd ?_
  rintro _ m ⟨rfl, hm⟩
  exact ⟨le, hb, up (h m hm) (fun _ _ _ _ h => h.2.2.elim) (fun _ _ _ _ h => h.2.2.elim) (fun _ _ _ _ h => h.elim) (fun _ _ _ h => h)⟩

/-! ## The window on the text -/

abbrev tRd : type := .Tstruct (idOf 1) at0
def spge : genv := Cfrontend.Clight.globalenv sp.locals

/-- `TsqlRd`'s fields, as the compiler lays them out. -/
structure LayR (ge : genv) : Prop where
  t : Fld ge tRd (idOf 2) 0
  a : Fld ge tRd (idOf 4) 8
  n : Fld ge tRd (idOf 5) 16
  b : Fld ge tRd (idOf 6) 24
  o : Fld ge tRd (idOf 7) 4120
set_option maxRecDepth 100000 in
theorem rlay : LayR spge := ⟨fun _ _ => rfl, fun _ _ => rfl, fun _ _ => rfl, fun _ _ => rfl, fun _ _ => rfl⟩

/-- The window at `rb` on the text `s`, which `tb` holds: bytes `a` to `a + n` are in it. -/
structure Win (A : Sq.Out xi) (tb rb : block) (s : List UInt8) (m : mem) (a n : Nat) : Prop where
  ht : ld8 m rb (.Vptr tb (ofs 0))
  ha : Mem.load .Mint64 m rb (zOfInt (8 : Nat)) = some (.Vlong (lr a))
  hn : Mem.load .Mint64 m rb (zOfInt (16 : Nat)) = some (.Vlong (lr n))
  held : Held m rb 24 ((s.drop a).take n)
  cap : n ≤ 4096
  le : n = 0 ∨ a + n ≤ s.length
  lt : a < 2 ^ 64
  room : Room m rb 0 4128
  mine : Sq.Mine A tb m rb
  conn : A.conn m tb
  small : s.length < 2 ^ 31

/-- All that reading does. -/
structure Sa (A : Sq.Out xi) (tb rb : block) (s : List UInt8) (m m' : mem) : Prop where
  step : Sq.Step A tb (fun _ => False) (Span rb 8 4112) m m'
  win : ∃ a n, Win A tb rb s m' a n

theorem Sa.refl {a n : Nat} (h : Win A tb rb s m a n) : Sa A tb rb s m m := ⟨.refl h.conn, a, n, h⟩
theorem Sa.trans (h : Sa A tb rb s m m') (h' : Sa A tb rb s m' m'') : Sa A tb rb s m m'' := ⟨h.step.trans h'.step (fun _ _ => id) fun _ _ _ => id, h'.win⟩

/-- text_read: as many of the bytes from `i` on as there are, up to `n`. -/
def readSpec (A : Sq.Out xi) (tb : block) (s : List UInt8) (b : block) (o i n : Nat) : FunSpec where
  pre args m := args = [.Vptr tb (ofs 0), .Vlong (lr i), .Vptr b (ofs o), .Vlong (lr n)] ∧ A.conn m tb ∧ Sq.Mine A tb m b ∧ Room m b o n ∧ i < 2 ^ 64 ∧ o + n < 2 ^ 63
  post _ m t v m' := A.acts t = [] ∧ Sq.Step A tb (fun _ => False) (Span b o n) m m' ∧ v = .Vlong (lr (min n (s.length - i) : Nat)) ∧ Held m' b o ((s.drop i).take n)

def byteSpec (A : Sq.Out xi) (tb rb : block) (s : List UInt8) (i : Nat) : FunSpec where
  pre args m := args = [.Vptr rb (ofs 0), .Vlong (lr i)] ∧ ((∃ a n, Win A tb rb s m a n) ∧ i < 2 ^ 64)
  post _ m t v m' := A.acts t = [] ∧ v = .Vint (ir (ch s i)) ∧ Sa A tb rb s m m'

end Homeros.Reader.Sp
