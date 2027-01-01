import HomerosProof.Mem
import HomerosProof.JSource

/-! # `take`: the next bytes of the journal (src/file/journal.c)

`take(r, out, n)` moves the next `n` bytes to `out`, or, when fewer are left,
moves nothing and says so for good. -/

namespace Homeros.Reader

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

abbrev ofs (o : Nat) : ptrofs := Ptrofs.repr (zOfInt o)

/-! ## The reader's state -/

/-- `Rd` at `ro` in block `rb`: the bytes `s` are still to be read, from `so`
in block `sb`; `k` is its `ok`. -/
structure Rd (m : mem) (rb : block) (ro : Nat) (sb : block) (so : Nat) (s : List UInt8) (k : Bool) : Prop where
  p : Mem.load Mptr m rb (zOfInt ro) = some (.Vptr sb (ofs so))
  n : Mem.load .Mint64 m rb (zOfInt (ro + 8 : Nat)) = some (.Vlong (lr s.length))
  ok : Mem.load .Mint32 m rb (zOfInt (ro + 16 : Nat)) = some (.Vint (ir (if k then 1 else 0)))
  room : Room m rb ro 24
  src : Held m sb so s
  apart : sb ≠ rb
  align : ro % 8 = 0
  fit : ro + 24 < 2 ^ 64
  fits : so + s.length < 2 ^ 64

/-- What `take` leaves. -/
def after (s : List UInt8) (k : Bool) (n : Nat) : Bool := k && decide (n ≤ s.length)

/-! ## `memcpy`, assumed -/

/-- `memcpy(d, p, n)` between two blocks. -/
def copySpec (db : block) (d : Nat) (sb : block) (so : Nat) (s : List UInt8) : FunSpec where
  pre args m := args = [.Vptr db (ofs d), .Vptr sb (ofs so), .Vlong (lr s.length)] ∧ Held m sb so s ∧ Room m db d s.length ∧
    db ≠ sb ∧ d + s.length < 2 ^ 64 ∧ so + s.length < 2 ^ 64
  post _ m t v m' := t = E0 ∧ v = .Vptr db (ofs d) ∧ Held m' db d s ∧ Wrote db d s.length m m'

/-- The program's `memcpy` copies. -/
def Copies (xi : ExternalCalls) (ge : genv) : Prop := ∃ b fd, Genv.find_symbol ge.genv_genv jr.id.memcpy = some b ∧
  Genv.find_funct ge.genv_genv (.Vptr b Ptrofs.zero) = some fd ∧
  type_of_fundef fd = tfun [tptr .Tvoid, tptr .Tvoid, tulong] (tptr .Tvoid) ∧
  ∀ db d sb so s, Satisfies xi ge fd (copySpec db d sb so s)

/-! ## The body -/

abbrev R := jr.id.r
abbrev O := jr.id.out
abbrev N := jr.id.n
abbrev FP := idOf 25
abbrev FK := idOf 26
abbrev T := idOf 224
abbrev tRd : type := .Tstruct (idOf 24) at0

abbrev fld (i : ident) (t : type) : expr := .Efield (.Ederef (.Etempvar R (tptr tRd)) tRd) i t
abbrev pE := fld FP (tptr tschar)
abbrev nE := fld N tulong
abbrev kE := fld FK tint
abbrev nT : expr := .Etempvar N tulong

abbrev testS : statement := .Ssequence .Sskip (.Sifthenelse (.Eunop .Onotbool kE tint) (.Sset T (ci 1 tint))
  (.Ssequence .Sskip (.Sset T (.Ecast (.Ebinop .Olt nE nT tint) tbool))))
abbrev stopS : statement := .Sifthenelse (.Etempvar T tint)
  (.Ssequence (.Ssequence .Sskip (.Sassign kE (ci 0 tint))) (.Sreturn none)) .Sskip
abbrev copyS : statement := .Ssequence .Sskip (.Scall none
  (.Evar jr.id.memcpy (tfun [tptr .Tvoid, tptr .Tvoid, tulong] (tptr .Tvoid))) [.Etempvar O (tptr .Tvoid), pE, nT])
abbrev pS : statement := .Ssequence .Sskip (.Sassign pE (.Ebinop .Oadd pE nT (tptr tschar)))
abbrev nS : statement := .Ssequence .Sskip (.Sassign nE (.Ebinop .Osub nE nT tulong))

kernel_rfl take_body : jr.body.take = .Ssequence (.Ssequence testS stopS) (.Ssequence copyS (.Ssequence pS nS))

/-! ## The fields -/

/-- `Rd` is laid out as the compiler lays it out: `p` at 0, `n` at 8, `ok` at 16. -/
structure Layout (ge : genv) : Prop where
  p : ∀ b o, Exec.lvalOfField ge tRd FP (.Vptr b o) = some (b, Ptrofs.add o (ofs 0), .Full)
  n : ∀ b o, Exec.lvalOfField ge tRd N (.Vptr b o) = some (b, Ptrofs.add o (ofs 8), .Full)
  ok : ∀ b o, Exec.lvalOfField ge tRd FK (.Vptr b o) = some (b, Ptrofs.add o (ofs 16), .Full)

theorem ofs_add (a b : Nat) : Ptrofs.add (ofs a) (ofs b) = ofs (a + b) := by
  apply bvp_inj.1
  rw [bvp_add, bvp_repr, bvp_repr, bvp_repr, intOfZ_zOfInt, intOfZ_zOfInt, intOfZ_zOfInt, ← BitVec.ofInt_add]; congr 1

variable {xi : ExternalCalls} {ge : genv}

/-- `x` is an `Rd`, at `ro` in `rb`: `*r` in `take`, `r` in its callers. -/
structure IsRd (ge : genv) (e : env) (le : temp_env) (m : mem) (x : expr) (rb : block) (ro : Nat) : Prop where
  type : typeof x = tRd
  at_ : Exec.evalExpr ge e le m x = some (.Vptr rb (ofs ro))

section
variable {e : env} {le : temp_env} {m : mem} {x : expr} {rb : block} {ro : Nat} (hr : IsRd ge e le m x rb ro)
include hr

theorem lval {i : ident} {t : type} {d : Nat} (hi : ∀ b o, Exec.lvalOfField ge tRd i (.Vptr b o) = some (b, Ptrofs.add o (ofs d), .Full)) :
    Exec.evalLvalue ge e le m (.Efield x i t) = some (rb, ofs (ro + d), .Full) := by
  simp only [Exec.evalLvalue, hr.at_, hr.type, hi, ofs_add]

theorem rval {i : ident} {t : type} {d : Nat} {c : memory_chunk} (hi : ∀ b o, Exec.lvalOfField ge tRd i (.Vptr b o) = some (b, Ptrofs.add o (ofs d), .Full))
    (hc : access_mode t = .By_value c) (hf : ro + d < 2 ^ 64) :
    Exec.evalExpr ge e le m (.Efield x i t) = Mem.load c m rb (zOfInt (ro + d : Nat)) := by
  simp only [Exec.evalExpr, hr.at_, hr.type, hi, ofs_add, Exec.derefLoc, hc]
  show Mem.load _ _ _ (Ptrofs.unsigned _) = _
  rw [unsigned_ofs hf]
end

theorem isRd_star {e : env} {le : temp_env} {m : mem} {rb : block} {ro : Nat} (h : PTree.get R le = some (.Vptr rb (ofs ro))) :
    IsRd ge e le m (.Ederef (.Etempvar R (tptr tRd)) tRd) rb ro := ⟨rfl, by simp only [Exec.evalExpr, h]; rfl⟩

/-! ## Operators, one at a time -/

theorem eval_un {e : env} {le : temp_env} {m : mem} {op : unary_operation} {a : expr} {t : type} {v w : val}
    (ha : Exec.evalExpr ge e le m a = some v) (h : sem_unary_operation op v (typeof a) m = some w) :
    Exec.evalExpr ge e le m (.Eunop op a t) = some w := by simp only [Exec.evalExpr, ha, h]
theorem eval_bin {e : env} {le : temp_env} {m : mem} {op : binary_operation} {a b : expr} {t : type} {v w x : val}
    (ha : Exec.evalExpr ge e le m a = some v) (hb : Exec.evalExpr ge e le m b = some w)
    (h : sem_binary_operation ge.genv_cenv op v (typeof a) w (typeof b) m = some x) :
    Exec.evalExpr ge e le m (.Ebinop op a b t) = some x := by simp only [Exec.evalExpr, ha, hb, h]
theorem eval_cast {e : env} {le : temp_env} {m : mem} {a : expr} {t : type} {v w : val}
    (ha : Exec.evalExpr ge e le m a = some v) (h : sem_cast v (typeof a) t m = some w) :
    Exec.evalExpr ge e le m (.Ecast a t) = some w := by simp only [Exec.evalExpr, ha, h]
theorem eval_tmp {e : env} {le : temp_env} {m : mem} {i : ident} {t : type} {v : val}
    (h : PTree.get i le = some v) : Exec.evalExpr ge e le m (.Etempvar i t) = some v := by simp only [Exec.evalExpr, h]

/-- A field of `*r` is set. -/
theorem wp_fld {f : function} {Q : Post} {e : env} {le : temp_env} {m : mem} {x : expr} {rb : block} {ro : Nat} {i : ident} {t : type}
    {d n : Nat} {c : memory_chunk} {a : expr} {v w : val} (gR : IsRd ge e le m x rb ro)
    (hi : ∀ b o, Exec.lvalOfField ge tRd i (.Vptr b o) = some (b, Ptrofs.add o (ofs d), .Full))
    (hc : access_mode t = .By_value c) (hn : intOfZ (size_chunk c) = n) (hd : d + n ≤ 24)
    (hal : (ro + d) % (intOfZ (align_chunk c)).toNat = 0) (hr : Room m rb ro 24) (hf : ro + 24 < 2 ^ 64)
    (ha : Exec.evalExpr ge e le m a = some w) (hw : sem_cast w (typeof a) t m = some v) (hv : Val.load_result c v = v)
    (hq : ∀ m', Wrote rb (ro + d) n m m' → Mem.load c m' rb (zOfInt (ro + d : Nat)) = some v → Q.normal E0 e le m') :
    Wp xi ge f (.Ssequence .Sskip (.Sassign (.Efield x i t) a)) Q e le m := by
  obtain ⟨m', hs, hW, hL, -⟩ := store_ok c v hn (m := m) (b := rb) (o := ro + d)
    (fun j hj => hr j ⟨by have := hj.1; omega, by have := hj.2; omega⟩) hal
  apply wp_seq; apply wp_skip
  refine wp_assign (lval gR hi) ha hw ?_ (hq m' hW (by rw [hL, hv]))
  simp only [Exec.assignLoc, typeof, hc]
  show Mem.store _ _ _ (Ptrofs.unsigned _) _ = _
  have : 0 < intOfZ (size_chunk c) := by cases c <;> decide
  rw [unsigned_ofs (by omega)]; exact hs

/-! ## Running it -/

/-- One `take`: what is left is the rest, or the reader has stopped. -/
def takeSpec (rb : block) (ro : Nat) (sb : block) (so : Nat) (s : List UInt8) (k : Bool) (ob : block) (o n : Nat) : FunSpec where
  pre args m := args = [.Vptr rb (ofs ro), .Vptr ob (ofs o), .Vlong (lr n)] ∧ Rd m rb ro sb so s k ∧ Room m ob o n ∧
    ob ≠ rb ∧ ob ≠ sb ∧ o + n < 2 ^ 64
  post _ m t _ m' := t = E0 ∧ Only (fun b i => Span rb ro 24 b i ∨ Span ob o n b i) m m' ∧
    if after s k n then Rd m' rb ro sb (so + n) (s.drop n) true ∧ Held m' ob o (s.take n)
    else Rd m' rb ro sb so s false ∧ ∀ l, Held m ob o l → Held m' ob o l

theorem take_ok (hl : Layout ge) (hc : Copies xi ge) (rb : block) (ro : Nat) (sb : block) (so : Nat) (s : List UInt8)
    (k : Bool) (ob : block) (o n : Nat) :
    Satisfies xi ge (.Internal jr.fn.take) (takeSpec rb ro sb so s k ob o n) := by
  let le0 := PTree.set N (.Vlong (lr n)) (PTree.set O (.Vptr ob (ofs o))
    (PTree.set R (.Vptr rb (ofs ro)) (create_undef_temps jr.fn.take.fn_temps)))
  refine satisfies_internal (Entry := fun _ m₀ e le m => e = empty_env ∧ le = le0 ∧ m = m₀) ?_ ?_
  · rintro args m ⟨rfl, -⟩
    exact ⟨empty_env, le0, m, ⟨.nil _, norepet_of_nodup (by decide),
      fun x y hx hy => (by decide : ∀ x ∈ _, ∀ y ∈ _, x ≠ y) x hx y hy, .nil _ _, rfl⟩, rfl, rfl, rfl⟩
  · rintro args m₀ ⟨rfl, hr, hw, hor, hos, hn⟩
    rw [triple_iff_wp]
    rintro e le m ⟨rfl, rfl, rfl⟩
    rw [jr.fn.take.fn_body_eq, take_body]
    have gR : PTree.get R le0 = some (.Vptr rb (ofs ro)) := by simp (config := {decide := true}) only [le0, temps_gso, temps_gss]
    have gO : PTree.get O le0 = some (.Vptr ob (ofs o)) := by simp (config := {decide := true}) only [le0, temps_gso, temps_gss]
    have gN : PTree.get N le0 = some (.Vlong (lr n)) := temps_gss _ _ _
    have fit := hr.fit; have fits := hr.fits
    have ek := rval (e := empty_env) (m := m) (t := tint) (isRd_star gR) hl.ok rfl (by omega)
    have en := rval (e := empty_env) (m := m) (t := tulong) (isRd_star gR) hl.n rfl (by omega)
    rw [hr.ok] at ek; rw [hr.n] at en
    have ep := rval (e := empty_env) (m := m) (t := tptr tschar) (isRd_star gR) hl.p rfl (by omega)
    rw [Nat.add_zero, hr.p] at ep
    have gR' : ∀ v, PTree.get R (PTree.set T v le0) = some (.Vptr rb (ofs ro)) := fun v => by
      rw [temps_gso _ _ (by decide)]; exact gR
    have gO' : ∀ v, PTree.get O (PTree.set T v le0) = some (.Vptr ob (ofs o)) := fun v => by
      rw [temps_gso _ _ (by decide)]; exact gO
    have gN' : ∀ v, PTree.get N (PTree.set T v le0) = some (.Vlong (lr n)) := fun v => by
      rw [temps_gso _ _ (by decide)]; exact gN
    apply wp_seq; apply wp_seq
    -- the test
    suffices h : ∀ {Q : Post}, Q.normal E0 empty_env (PTree.set T (Val.of_bool (!after s k n)) le0) m →
        Wp xi ge jr.fn.take testS Q empty_env le0 m by
      refine h ?_
      refine wp_if (v := Val.of_bool (!after s k n)) (b := !after s k n) (eval_tmp (temps_gss _ _ _)) (by simp [typeof]) ?_
      cases ha : after s k n with
      | false =>
        apply wp_seq
        refine wp_fld (isRd_star (gR' _)) hl.ok rfl (n := 4) rfl (by omega) (by have := hr.align; show _ % 4 = 0; omega) hr.room fit
          (w := .Vint (ir 0)) (v := .Vint (ir 0)) (by simp only [Exec.evalExpr]) rfl rfl fun m' hW hL => ?_
        refine wp_return_none (m' := m') rfl ⟨rfl, hW.mono fun b i h => .inl ⟨h.1, by have := h.2.1; have := h.2.2; exact ⟨by omega, by omega⟩⟩, ?_⟩
        rw [ha]
        have nw : ∀ {a l : Nat}, a + l ≤ ro + 16 → ∀ i, Within a l i → ¬ Span rb (ro + 16) 4 rb i := fun h i hi hs => by
          have := hi.2; have := hs.2.1; omega
        refine ⟨?_, fun l h => h.only hW fun _ _ hs => hor hs.1⟩
        exact ⟨hW.load hr.p (n := 8) rfl (nw (by omega)), hW.load hr.n (n := 8) rfl (nw (by omega)), hL, hr.room.keep hW,
          hr.src.only hW fun i _ hs => hr.apart hs.1, hr.apart, hr.align, hr.fit, hr.fits⟩
      | true =>
        have hk : k = true ∧ n ≤ s.length := by simpa [after] using ha
        obtain ⟨rfl, hns⟩ := hk
        have hsp := hr.src
        rw [← List.take_append_drop n s] at hsp
        have hlen : (s.take n).length = n := by simp [hns]
        have hsp := hsp.split
        rw [hlen] at hsp
        apply wp_skip
        apply wp_seq; apply wp_seq; apply wp_skip
        obtain ⟨cb, fd, hsym, hfun, hty, hcopy⟩ := hc
        refine wp_call (vf := .Vptr cb Ptrofs.zero) (vargs := [.Vptr ob (ofs o), .Vptr sb (ofs so), .Vlong (lr (s.take n).length)])
          _ _ (hcopy ob o sb so (s.take n)) rfl ?_ ?_ hfun hty ⟨rfl, hsp.1, by rw [hlen]; exact hw, hos, by omega, by omega⟩ ?_
        · simp only [Exec.evalExpr, Exec.lvalOfVar, show PTree.get jr.id.memcpy empty_env = none from PTree.gempty _ _, hsym]; rfl
        · have ep' := rval (e := empty_env) (m := m) (t := tptr tschar) (isRd_star (gR' (Val.of_bool (!true)))) hl.p rfl (by omega)
          rw [Nat.add_zero, hr.p] at ep'
          rw [hlen]
          simp only [Exec.evalExprlist, ep', eval_tmp (gO' _), eval_tmp (gN' _)]; rfl
        rintro t v m1 ⟨rfl, -, hout, hW1⟩
        rw [hlen] at hW1
        have gR1 : PTree.get R (set_opttemp none v (PTree.set T (Val.of_bool (!true)) le0)) = some (.Vptr rb (ofs ro)) := gR' _
        have gN1 : PTree.get N (set_opttemp none v (PTree.set T (Val.of_bool (!true)) le0)) = some (.Vlong (lr n)) := gN' _
        generalize set_opttemp none v (PTree.set T (Val.of_bool (!true)) le0) = le1 at gR1 gN1 ⊢
        have nob : ∀ {a l : Nat} i, Within a l i → ¬ Span ob o n rb i := fun i _ hs => hor hs.1.symm
        have hp1 := hW1.load hr.p (n := 8) rfl nob
        have hn1 := hW1.load hr.n (n := 8) rfl nob
        have hk1 := hW1.load hr.ok (n := 4) rfl nob
        have ep1 := rval (e := empty_env) (m := m1) (t := tptr tschar) (isRd_star gR1) hl.p rfl (by omega)
        rw [Nat.add_zero, hp1] at ep1
        -- p += n
        apply wp_seq
        refine wp_fld (isRd_star gR1) hl.p rfl (n := 8) rfl (by omega) (by have := hr.align; show _ % 8 = 0; omega) (hr.room.keep hW1) fit
          (w := .Vptr sb (ofs (so + n))) (v := .Vptr sb (ofs (so + n)))
          (eval_bin ep1 (eval_tmp gN1) (by
            simp only [typeof, Exec.add_pul]; exact congrArg (fun x => some (Vptr sb x)) (plus_ofs so n))) rfl rfl fun m2 hW2 hp2 => ?_
        have nw : ∀ {c l a k : Nat}, (a + k ≤ c ∨ c + l ≤ a) → ∀ i, Within a k i → ¬ Span rb c l rb i := fun h i hi hs => by
          have := hi.1; have := hi.2; have := hs.2.1; have := hs.2.2; omega
        have hn2 := hW2.load hn1 (n := 8) rfl (nw (by omega))
        have hk2 := hW2.load hk1 (n := 4) rfl (nw (by omega))
        have en2 := rval (e := empty_env) (m := m2) (t := tulong) (isRd_star gR1) hl.n rfl (by omega)
        rw [hn2] at en2
        -- n -= n
        refine wp_fld (isRd_star gR1) hl.n rfl (n := 8) rfl (by omega) (by have := hr.align; show _ % 8 = 0; omega)
          ((hr.room.keep hW1).keep hW2) fit (w := .Vlong (lr (s.drop n).length)) (v := .Vlong (lr (s.drop n).length))
          (eval_bin en2 (eval_tmp gN1) (by
            simp only [typeof, sub_ll, lr_sub]; rw [List.length_drop, Int.ofNat_sub hns])) rfl rfl fun m3 hW3 hn3 => ?_
        have hp3 := hW3.load hp2 (n := 8) rfl (nw (by omega))
        have hk3 := hW3.load hk2 (n := 4) rfl (nw (by omega))
        have hsb : ∀ {a l c k : Nat} i, Within a l i → ¬ Span rb c k sb i := fun i _ hs => hr.apart hs.1
        have hobr : ∀ {a l c k : Nat} i, Within a l i → ¬ Span rb c k ob i := fun i _ hs => hor hs.1
        refine ⟨m3, rfl, rfl, ?_, ?_⟩
        · refine ((hW1.mono fun _ _ h => .inr h).trans (hW2.mono fun b i h => .inl ⟨h.1, ?_⟩)).trans
            (hW3.mono fun b i h => .inl ⟨h.1, ?_⟩) <;>
          · have := h.2.1; have := h.2.2; exact ⟨by omega, by omega⟩
        rw [ha]
        refine ⟨⟨hp3, hn3, hk3, ((hr.room.keep hW1).keep hW2).keep hW3, ?_, hr.apart, hr.align, hr.fit, ?_⟩, (hout.only hW2 hobr).only hW3 hobr⟩
        · exact ((hsp.2.only hW1 fun i _ hs => hos hs.1.symm).only hW2 hsb).only hW3 hsb
        · simp; omega
    intro Q hQ
    apply wp_seq; apply wp_skip
    refine wp_if (v := Val.of_bool (!k)) (b := !k) (eval_un ek (by cases k <;> rfl)) (by simp [typeof]) ?_
    cases k with
    | false => exact wp_set (v := .Vint (ir 1)) (by simp only [Exec.evalExpr]) hQ
    | true =>
      apply wp_seq; apply wp_skip
      refine wp_set (v := Val.of_bool (decide (s.length < n))) ?_ ?_
      · refine eval_cast (eval_bin en (eval_tmp gN) (by simp only [typeof, Exec.lt_ll]; rfl)) ?_
        rw [lr_ltu (by omega) (by omega)]
        cases decide (s.length < n) <;> rfl
      · rw [show decide (s.length < n) = !after s true n by
          by_cases h : n ≤ s.length <;> simp [after, h, Nat.not_lt.2, Nat.lt_of_not_le]]; exact hQ

#print axioms take_ok
end Homeros.Reader
