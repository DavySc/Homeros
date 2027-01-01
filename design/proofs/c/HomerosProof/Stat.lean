import HomerosProof.TextWrite

/-! # What stat tells: `struct stat`, `FileId`, and `ident` of src/file/file.c -/

namespace Homeros.Reader.Sv

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

variable {xi : ExternalCalls} {ge : genv} {f : function} {Q : Post} {e : env} {le : temp_env} {m m' : mem}

abbrev tFid : type := .Tstruct (idOf 1) at0
abbrev tSt : type := .Tstruct (idOf 10) at0
abbrev tTs : type := .Tstruct (idOf 7) at0

/-- Where the fields lie. -/
structure SLayout (ge : genv) : Prop where
  ex : Fld ge tFid (idOf 2) 0
  dev : Fld ge tFid (idOf 3) 8
  ino : Fld ge tFid (idOf 4) 16
  size : Fld ge tFid (idOf 5) 24
  time : Fld ge tFid (idOf 6) 32
  sdev : Fld ge tSt (idOf 11) 0
  sino : Fld ge tSt (idOf 12) 8
  slink : Fld ge tSt (idOf 13) 16
  ssize : Fld ge tSt (idOf 19) 48
  smtim : Fld ge tSt (idOf 23) 88
  sec : Fld ge tTs (idOf 8) 0
  nsec : Fld ge tTs (idOf 9) 8
  fsize : sizeof ge.genv_cenv tFid = zOfInt 40
  stsize : sizeof ge.genv_cenv tSt = zOfInt 144

abbrev at8 (m : mem) (b : block) (d n : Nat) : Prop := Mem.load .Mint64 m b (zOfInt (d : Nat)) = some (.Vlong (lr n))

/-- The `FileId` at `b` says `o`: `none`, no such file. -/
def IdAt (m : mem) (b : block) : Option Fid → Prop
  | none => Mem.load .Mint32 m b (zOfInt (0 : Nat)) = some (.Vint (ir 0))
  | some x => Mem.load .Mint32 m b (zOfInt (0 : Nat)) = some (.Vint (ir 1)) ∧ at8 m b 8 x.dev ∧ at8 m b 16 x.ino ∧ at8 m b 24 x.size ∧ at8 m b 32 x.time

/-- The numbers of a file: `size` is an `off_t`. -/
structure FidOk (x : Fid) : Prop where
  dev : x.dev < 2 ^ 64
  ino : x.ino < 2 ^ 64
  size : x.size < 2 ^ 63
  time : x.time < 2 ^ 64

/-- The `struct stat` at `b` is about `x`. -/
structure StAt (m : mem) (b : block) (x : Fid) : Prop where
  ok : FidOk x
  dev : at8 m b 0 x.dev
  ino : at8 m b 8 x.ino
  size : at8 m b 48 x.size
  time : ∃ s n : Lib.Integers.int64, Mem.load .Mint64 m b (zOfInt (88 : Nat)) = some (.Vlong s) ∧ Mem.load .Mint64 m b (zOfInt (96 : Nat)) = some (.Vlong n) ∧
    Lib.Integers.Int64.add (Lib.Integers.Int64.mul s (lr 1000000000)) n = lr x.time

theorem IdAt.keep {W} {b : block} {o : Option Fid} (h : IdAt m b o) (w : Only W m m') (hW : ∀ i, Within 0 40 i → ¬ W b i) : IdAt m' b o := by
  have k : ∀ {c : memory_chunk} {d n : Nat} {v}, intOfZ (size_chunk c) = n → d + n ≤ 40 → Mem.load c m b (zOfInt (d : Nat)) = some v → Mem.load c m' b (zOfInt (d : Nat)) = some v := fun hn hd h =>
    w.load h hn fun i hi => hW i ⟨by have := hi.1; omega, by have := hi.2; omega⟩
  cases o with
  | none => exact k (n := 4) rfl (by omega) h
  | some x => exact ⟨k (n := 4) rfl (by omega) h.1, k (n := 8) rfl (by omega) h.2.1, k (n := 8) rfl (by omega) h.2.2.1, k (n := 8) rfl (by omega) h.2.2.2.1, k (n := 8) rfl (by omega) h.2.2.2.2⟩

theorem StAt.keep {W} {b : block} {x : Fid} (h : StAt m b x) (w : Only W m m') (hW : ∀ i, Within 0 144 i → ¬ W b i) : StAt m' b x := by
  have k : ∀ {d v}, d + 8 ≤ 144 → Mem.load .Mint64 m b (zOfInt (d : Nat)) = some v → Mem.load .Mint64 m' b (zOfInt (d : Nat)) = some v := fun hd h =>
    w.load h (n := 8) rfl fun i hi => hW i ⟨by have := hi.1; omega, by have := hi.2; omega⟩
  obtain ⟨s, n, h1, h2, h3⟩ := h.time
  exact ⟨h.ok, k (by omega) h.dev, k (by omega) h.ino, k (by omega) h.size, s, n, k (by omega) h1, k (by omega) h2, h3⟩

abbrev stF : expr := .Ederef (tmp 121 (tptr tSt)) tSt
abbrev fiF : expr := .Ederef (tmp 122 (tptr tFid)) tFid
abbrev mtF : expr := .Efield stF (idOf 23) tTs
kernel_rfl ident_body : fl.body.ident = .Ssequence (skip1 (.Sassign (.Efield fiF (idOf 2) tint) (ci 1 tint))) (.Ssequence (skip1 (.Sassign (.Efield fiF (idOf 3) tulong) (.Efield stF (idOf 11) tulong)))
  (.Ssequence (skip1 (.Sassign (.Efield fiF (idOf 4) tulong) (.Efield stF (idOf 12) tulong))) (.Ssequence (skip1 (.Sassign (.Efield fiF (idOf 5) tulong) (.Ecast (.Efield stF (idOf 19) tlong) tulong)))
    (skip1 (.Sassign (.Efield fiF (idOf 6) tlong) (.Ebinop .Oadd (.Ebinop .Omul (.Ecast (.Efield mtF (idOf 8) tlong) tlong) (cl 1000000000 tlong) tlong) (.Efield mtF (idOf 9) tlong) tlong))))))

def identSpec (sb ib : block) (x : Fid) : FunSpec where
  pre args m := args = [.Vptr sb (ofs 0), .Vptr ib (ofs 0)] ∧ StAt m sb x ∧ Room m ib 0 40 ∧ sb ≠ ib
  post _ m t _ m' := t = E0 ∧ Wrote ib 0 40 m m' ∧ IdAt m' ib (some x)

theorem ident_ok (hl : SLayout ge) (sb ib : block) (x : Fid) : Satisfies xi ge (.Internal fl.fn.ident) (identSpec sb ib x) := by
  let le0 := PTree.set (idOf 122) (.Vptr ib (ofs 0)) (PTree.set (idOf 121) (.Vptr sb (ofs 0)) (create_undef_temps fl.fn.ident.fn_temps))
  refine satisfies_internal (Entry := fun _ m₀ e le m => e = empty_env ∧ le = le0 ∧ m = m₀) ?_ ?_
  · rintro args m ⟨rfl, -⟩
    exact ⟨empty_env, le0, m, ⟨.nil _, norepet_of_nodup (by decide), fun x y hx hy => (by decide : ∀ x ∈ _, ∀ y ∈ _, x ≠ y) x hx y hy, .nil _ _, rfl⟩, rfl, rfl, rfl⟩
  rintro args m₀ ⟨rfl, hS, hr, hne⟩
  rw [triple_iff_wp]
  rintro e le m ⟨rfl, rfl, rfl⟩
  have gs : ∀ {m'}, Exec.evalExpr ge empty_env le0 m' stF = some (.Vptr sb (ofs 0)) := by
    intro m'; have : PTree.get (idOf 121) le0 = some (.Vptr sb (ofs 0)) := by simp (config := {decide := true}) only [le0, temps_gso, temps_gss]
    simp only [Exec.evalExpr, this]; rfl
  have gi : ∀ {m'}, Exec.evalExpr ge empty_env le0 m' fiF = some (.Vptr ib (ofs 0)) := by
    intro m'; have : PTree.get (idOf 122) le0 = some (.Vptr ib (ofs 0)) := temps_gss _ _ _
    simp only [Exec.evalExpr, this]; rfl
  have gm : ∀ {m'}, Exec.evalExpr ge empty_env le0 m' mtF = some (.Vptr sb (ofs (0 + 88))) := by
    intro m'
    have g := gs (m' := m')
    simp only [Exec.evalExpr] at g ⊢
    simp only [g, show typeof stF = tSt from rfl, hl.smtim sb (ofs 0), ofs_add]; rfl
  have fs : ∀ {m' i d t v}, Fld ge tSt i d → access_mode t = .By_value .Mint64 → d < 2 ^ 63 → Mem.load .Mint64 m' sb (zOfInt (d : Nat)) = some v → Exec.evalExpr ge empty_env le0 m' (.Efield stF i t) = some v := fun hF hc hd h => by
    rw [eval_fld hF rfl gs hc (by omega), Nat.zero_add]; exact h
  have kS : ∀ {m'}, Wrote ib 0 40 m m' → StAt m' sb x := fun w => hS.keep w fun _ _ h => hne h.1
  have sub : ∀ {m1 m2 d n}, d + n ≤ 40 → Wrote ib (0 + d) n m1 m2 → Wrote ib 0 40 m1 m2 := fun hd w => w.mono fun _ _ h => ⟨h.1, by have := h.2.1; omega, by have := h.2.2; omega⟩
  have rm : ∀ {m' d n}, Wrote ib 0 40 m m' → d + n ≤ 40 → Room m' ib (0 + d) n := fun w hd i hi => hr.keep w i ⟨by have := hi.1; omega, by have := hi.2; omega⟩
  rw [fl.fn.ident.fn_body_eq, ident_body]
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_sfld (n := 4) hl.ex rfl gi rfl rfl rfl (rm (Only.refl _ _) (by omega)) (by omega) (w := .Vint (ir 1)) (by simp only [Exec.evalExpr]) rfl rfl fun m1 w1 l1 => ?_
  have W1 := sub (by omega) w1
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_sfld (n := 8) hl.dev rfl gi rfl rfl rfl (rm W1 (by omega)) (by omega) (fs hl.sdev rfl (by omega) (kS W1).dev) rfl rfl fun m2 w2 l2 => ?_
  have W2 := W1.trans (sub (by omega) w2)
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_sfld (n := 8) hl.ino rfl gi rfl rfl rfl (rm W2 (by omega)) (by omega) (fs hl.sino rfl (by omega) (kS W2).ino) rfl rfl fun m3 w3 l3 => ?_
  have W3 := W2.trans (sub (by omega) w3)
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_sfld (n := 8) hl.size rfl gi rfl rfl rfl (rm W3 (by omega)) (by omega) (eval_cast (fs hl.ssize rfl (by omega) (kS W3).size) rfl) rfl rfl fun m4 w4 l4 => ?_
  have W4 := W3.trans (sub (by omega) w4)
  apply wp_seq; apply wp_skip
  obtain ⟨s, n, t1, t2, t3⟩ := (kS W4).time
  refine wp_sfld (n := 8) hl.time rfl gi rfl rfl rfl (rm W4 (by omega)) (by omega) (w := .Vlong (lr x.time)) (eval_bin (eval_bin (eval_cast (v := .Vlong s) (w := .Vlong s) ?_ rfl) (w := .Vlong (lr 1000000000)) (by simp only [Exec.evalExpr]) rfl) (w := .Vlong n) ?_ ?_) rfl rfl fun m5 w5 l5 => ?_
  · rw [eval_fld hl.sec rfl gm rfl (by omega)]; exact t1
  · rw [eval_fld hl.nsec rfl gm rfl (by omega)]; exact t2
  · exact congrArg (fun z => some (Common.Values.val.Vlong z)) t3
  have k : ∀ {c : memory_chunk} {d n d' n' : Nat} {v m1 m2}, intOfZ (size_chunk c) = n → d + n ≤ d' → Wrote ib (0 + d') n' m1 m2 → Mem.load c m1 ib (zOfInt (0 + d : Nat)) = some v → Mem.load c m2 ib (zOfInt (0 + d : Nat)) = some v := fun hn hd w h =>
    w.load h hn fun i hi hs => by have := hi.2; have := hs.2.1; omega
  refine ⟨m5, free_empty _, rfl, W4.trans (sub (by omega) w5), ?_⟩
  have e0 : ∀ {c : memory_chunk} {d v}, Mem.load c m5 ib (zOfInt (0 + d : Nat)) = some v → Mem.load c m5 ib (zOfInt (d : Nat)) = some v := fun h => by rw [Nat.zero_add] at h; exact h
  exact ⟨e0 (k (n := 4) rfl (by omega) w5 (k (n := 4) rfl (by omega) w4 (k (n := 4) rfl (by omega) w3 (k (n := 4) rfl (by omega) w2 l1)))),
    e0 (k (n := 8) rfl (by omega) w5 (k (n := 8) rfl (by omega) w4 (k (n := 8) rfl (by omega) w3 l2))), e0 (k (n := 8) rfl (by omega) w5 (k (n := 8) rfl (by omega) w4 l3)), e0 (k (n := 8) rfl (by omega) w5 l4), e0 l5⟩

#print axioms ident_ok

end Homeros.Reader.Sv
