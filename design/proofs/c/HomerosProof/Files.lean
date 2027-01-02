import HomerosProof.JFail
import HomerosProof.FSource
import HomerosProof.Place

/-! # The system calls that src/file/file.c makes, as `Disk.Act`s, and `file_write_all` -/

namespace Homeros.Reader

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

/-- `FileId` of a file that exists. -/
structure Fid where
  dev : Nat
  ino : Nat
  size : Nat
  time : Nat
deriving DecidableEq

instance : Disk.Sized Fid := ⟨Fid.size⟩

/-- A path is its bytes, without the 0. -/
abbrev FPath := List UInt8
abbrev Act := Disk.Act FPath Fid

variable {xi : ExternalCalls} {ge : genv} {f : function} {Q : Post} {e : env} {le : temp_env} {m m' : mem}

abbrev SysW (sig err b : block) (_ : Z) : Prop := b = sig ∨ b = err

/-- `errno` can be read. -/
def Er (err : block) (m : mem) : Prop := ∃ x, Mem.load .Mint32 m err (zOfInt (0 : Nat)) = some (.Vint x)

theorem Er.keep {err : block} {W} (h : Er err m) (w : Only W m m') (hW : ∀ i, ¬ W err i) : Er err m' := h.elim fun x hx => ⟨x, w.load hx (n := 4) rfl fun i _ => hW i⟩

/-- The system as file.c sees it: `acts t` is what the trace `t` says was done, `open_ m fd` the file (`Disk`'s inode) a descriptor stands for
and how far it is in it.  `sig` holds what only the system knows, `err` is `errno`. -/
structure Fs (xi : ExternalCalls) (ge : genv) where
  acts : trace → List Act
  nil : acts E0 = []
  app : ∀ t t', acts (t ++ t') = acts t ++ acts t'
  sig : block
  err : block
  left : mem → Nat
  open_ : mem → Nat → Option (Nat × Nat)
  keep : ∀ {m m'}, Mem.unchanged_on (fun b _ => b = sig) m m' → left m' = left m ∧ open_ m' = open_ m
  errno : Calls xi ge (idOf 103) [] (tptr tint) { pre := fun args _ => args = [], post := fun _ m tr v m' => tr = E0 ∧ m' = m ∧ v = .Vptr err (ofs 0) }
  /-- write: a front of what it was given, not nothing; EINTR does not go on for ever; a failure may leave a front too -/
  write : ∀ (fd i o : Nat) (b : block) (p : Nat) (s : List UInt8), Calls xi ge (idOf 123) [tint, tptr .Tvoid, tulong] tlong
    { pre := fun args m => args = [.Vint (ir fd), .Vptr b (ofs p), .Vlong (lr s.length)] ∧ Held m b p s ∧ s ≠ [] ∧ s.length < 2 ^ 63 ∧ open_ m fd = some (i, o)
      post := fun _ m t v m' => Only (SysW sig err) m m' ∧ (Er err m → Er err m') ∧ (∀ g, g ≠ fd → open_ m' g = open_ m g) ∧
        ((∃ w : Nat, 0 < w ∧ w ≤ s.length ∧ v = .Vlong (lr w) ∧ acts t = [.wr i o (s.take w)] ∧ open_ m' fd = some (i, o + w) ∧ left m' ≤ left m) ∨
         (v = .Vlong (lr (-1)) ∧ Mem.load .Mint32 m' err (zOfInt (0 : Nat)) = some (.Vint (ir 4)) ∧ acts t = [] ∧ open_ m' fd = some (i, o) ∧ left m' < left m) ∨
         (v = .Vlong (lr (-1)) ∧ (∃ e, Mem.load .Mint32 m' err (zOfInt (0 : Nat)) = some (.Vint e) ∧ Lib.Integers.Int.eq e (ir 4) = false) ∧
           ∃ q o', q <+: s ∧ acts t = [.wr i o q, .fail] ∧ open_ m' fd = some (i, o'))) }

/-- The bytes `s` went to file `i` from `o` on, in pieces. -/
inductive Wrs (i : Nat) (o : Nat) : List UInt8 → List Act → Prop
  | nil : Wrs i o [] []
  | snoc {s l p} : Wrs i o s l → Wrs i o (s ++ p) (l ++ [.wr i (o + s.length) p])

theorem Wrs.append {i o s l s' l'} (h : Wrs i o s l) (h' : Wrs i (o + s.length) s' l') : Wrs i o (s ++ s') (l ++ l') := by
  induction h' with
  | nil => simpa using h
  | snoc _ ih => rw [← List.append_assoc, ← List.append_assoc, Nat.add_assoc, ← List.length_append]; exact ih.snoc

/-! ## `file_write_all` -/

abbrev FD := idOf 136   -- file.c's fd
abbrev FW := idOf 174   -- load.c's
abbrev BP := idOf 95
abbrev NN := idOf 85
abbrev Ii := idOf 91
abbrev Ww := idOf 141
abbrev iU : expr := tmp 91 tulong
abbrev negF : expr := .Ebinop .Olt (tmp 141 tlong) (ci 0 tint) tint
abbrev testF : statement := skip1 (.Sifthenelse (.Ebinop .Olt iU (tmp 85 tulong) tint) .Sskip .Sbreak)
/-- At most 2^30 bytes at a time. -/
abbrev big : expr := .Ebinop .Oshl (ci 1 tuint) (ci 30 tint) tuint
abbrev restF : expr := .Ebinop .Osub (tmp 85 tulong) iU tulong
abbrev sizeF : statement := skip1 (.Sifthenelse (.Ebinop .Olt restF big tint) (skip1 (.Sset (idOf 215) (.Ecast restF tulong))) (skip1 (.Sset (idOf 215) (.Ecast big tulong))))
abbrev callF : statement := .Ssequence (.Ssequence sizeF (.Scall (some (idOf 216)) (.Evar (idOf 123) (tfun [tint, tptr .Tvoid, tulong] tlong))
  [tmp 174 tint, .Ebinop .Oadd (tmp 95 (tptr tschar)) iU (tptr tschar), tmp 215 tulong])) (.Sset Ww (tmp 216 tlong))
abbrev errF : statement := .Ssequence (skip1 (.Sifthenelse negF
    (.Ssequence (skip1 (.Scall (some (idOf 218)) (.Evar (idOf 103) (tfun [] (tptr tint))) []))
      (.Sset (idOf 217) (.Ecast (.Ebinop .One (.Ederef (tmp 218 (tptr tint)) tint) (ci 4 tint) tint) tbool)))
    (.Sset (idOf 217) (ci 0 tint)))) (.Sifthenelse (tmp 217 tint) (skip1 (.Sreturn (some neg1))) .Sskip)
abbrev growF : statement := skip1 (.Sifthenelse (.Ebinop .Ogt (tmp 141 tlong) (ci 0 tint) tint) (skip1 (.Sset Ii (.Ebinop .Oadd iU (.Ecast (tmp 141 tlong) tulong) tulong))) .Sskip)
kernel_rfl write_body : fl.body.file_write_all = .Ssequence (.Ssequence (skip1 (.Sset Ii (.Ecast (ci 0 tint) tulong)))
  (.Sloop (.Ssequence testF (.Ssequence callF (.Ssequence errF growF))) .Sskip)) (skip1 (.Sreturn (some (ci 0 tint))))

/-- All of it and 0, or a front of it and -1. -/
def writeSpec (O : Fs xi ge) (fd i o : Nat) (b : block) (p : Nat) (s : List UInt8) : FunSpec where
  pre args m := args = [.Vint (ir fd), .Vptr b (ofs p), .Vlong (lr s.length)] ∧ Held m b p s ∧ p + s.length < 2 ^ 63 ∧ b ≠ O.sig ∧ b ≠ O.err ∧ O.open_ m fd = some (i, o)
  post _ m t v m' := Only (SysW O.sig O.err) m m' ∧ (Er O.err m → Er O.err m') ∧ (∀ g, g ≠ fd → O.open_ m' g = O.open_ m g) ∧
    ((v = .Vint (ir 0) ∧ Wrs i o s (O.acts t) ∧ O.open_ m' fd = some (i, o + s.length) ∧ O.left m' ≤ O.left m) ∨
     (v = .Vint (ir (-1)) ∧ ∃ q l o', q <+: s ∧ Wrs i o q l ∧ O.acts t = l ++ [.fail] ∧ O.open_ m' fd = some (i, o')))

theorem gt0 {a : Int} (h1 : -2 ^ 63 ≤ a) (h2 : a < 2 ^ 63) : sem_binary_operation ge.genv_cenv .Ogt (.Vlong (lr a)) tlong (.Vint (ir 0)) tint m = some (Val.of_bool (decide (0 < a))) := by
  refine (rfl : _ = some (Val.of_bool (Lib.Integers.Int64.lt (cast_int_long .Signed (ir 0)) (lr a)))).trans ?_
  have h0 : intOfZ (Lib.Integers.Int64.signed (cast_int_long .Signed (ir 0))) = 0 := by decide +kernel
  have hs := signed_lr' h1 h2
  congr 2
  have hl : ∀ x y : Lib.Integers.int64, Lib.Integers.Int64.lt x y = decide ((bv64 x).toInt < (bv64 y).toInt) := fun x y => toBV_lt (by decide) x y
  rw [hl, ← intOfZ_Int64_signed, ← intOfZ_Int64_signed, hs, h0]

/-- `p + i` of a `char *`. -/
theorem addc {b : block} {p i : Nat} : sem_binary_operation ge.genv_cenv .Oadd (.Vptr b (ofs p)) (tptr tschar) (.Vlong (lr i)) tulong m = some (.Vptr b (ofs (p + i))) := by
  rw [Exec.add_pul]; exact congrArg (fun x => some (Common.Values.val.Vptr b x)) (plus_ofs p i)

theorem Held.from {b : block} {p k : Nat} {s : List UInt8} (h : Held m b p s) (hk : k ≤ s.length) : Held m b (p + k) (s.drop k) := by
  rw [← List.take_append_drop k s] at h
  have := h.split.2
  rwa [List.length_take, Nat.min_eq_left hk] at this

theorem write_ok (O : Fs xi ge) (fd i o : Nat) (b : block) (p : Nat) (s : List UInt8) : Satisfies xi ge (.Internal fl.fn.file_write_all) (writeSpec O fd i o b p s) := by
  let le0 := PTree.set NN (.Vlong (lr s.length)) (PTree.set BP (.Vptr b (ofs p)) (PTree.set FW (.Vint (ir fd)) (create_undef_temps fl.fn.file_write_all.fn_temps)))
  refine satisfies_internal (Entry := fun _ m₀ e le m => e = empty_env ∧ le = le0 ∧ m = m₀) ?_ ?_
  · rintro args m ⟨rfl, -⟩
    exact ⟨empty_env, le0, m, ⟨.nil _, norepet_of_nodup (by decide), fun x y hx hy => (by decide : ∀ x ∈ _, ∀ y ∈ _, x ≠ y) x hx y hy, .nil _ _, rfl⟩, rfl, rfl, rfl⟩
  rintro args m₀ ⟨rfl, hH, hf, hbs, hbe, ho⟩
  rw [triple_iff_wp]
  rintro e le m ⟨rfl, rfl, rfl⟩
  let L : List (ident × val) := [(FW, .Vint (ir fd)), (BP, .Vptr b (ofs p)), (NN, .Vlong (lr s.length))]
  have g0 : Tmp le0 L := by
    intro x hx; simp only [L, List.mem_cons, List.not_mem_nil, or_false] at hx
    rcases hx with rfl | rfl | rfl <;> simp (config := {decide := true}) only [le0, temps_gso, temps_gss]
  rw [fl.fn.file_write_all.fn_body_eq, write_body]
  let I : Nat → trace → Assn := fun n t e' le' m' => e' = empty_env ∧ ∃ k, k ≤ s.length ∧ n = (s.length - k) + O.left m' ∧ Tmp le' ((Ii, .Vlong (lr k)) :: L) ∧
    Only (SysW O.sig O.err) m m' ∧ (Er O.err m → Er O.err m') ∧ (∀ g, g ≠ fd → O.open_ m' g = O.open_ m g) ∧ Wrs i o (s.take k) (O.acts t) ∧ O.open_ m' fd = some (i, o + k) ∧ O.left m' ≤ O.left m
  apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_set (v := .Vlong (lr (0 : Nat))) rfl ?_
  refine wp_loop (I := I) (J := fun n t e' le' m' => ∃ n' < n, I n' t e' le' m') ?_ ?_ (n := (s.length - 0) + O.left m)
    ⟨rfl, 0, Nat.zero_le _, rfl, g0.put _ _ rfl, Only.refl _ _, id, fun _ _ => rfl, by rw [O.nil]; exact .nil, ho, Nat.le_refl _⟩
  case refine_2 =>
    rintro n t e' le' m' ⟨n', hn, h⟩
    exact wp_skip ⟨n', hn, by rw [append_E0]; exact h⟩
  rintro n t e' le1 m1 ⟨rfl, k, hk, rfl, g1, o1, er1, oo1, w1, a1, lf1⟩
  have gi := g1.head; have gf := g1.tail.head; have gb := g1.tail.tail.head; have gn := g1.tail.tail.tail.head
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_if (v := Val.of_bool (decide (k < s.length))) (b := decide (k < s.length)) (eval_bin (eval_tmp gi) (eval_tmp gn) (by rw [show typeof iU = tulong from rfl]; exact (Exec.lt_ll ..).trans (by rw [lr_ltu (by omega) (by omega)]))) (by simp [typeof]) ?_
  by_cases h : k < s.length
  case neg =>
    rw [decide_eq_false h]; apply wp_break
    obtain rfl : k = s.length := by omega
    rw [List.take_length] at w1
    refine wp_ret rfl (by simp only [Exec.evalExpr]) rfl ⟨m1, free_empty _, o1, er1, oo1, .inl ⟨rfl, ?_, a1, lf1⟩⟩
    simpa only [O.app, O.nil, List.append_nil, List.nil_append] using w1
  rw [decide_eq_true h]; apply wp_skip
  have hH1 : Held m1 b p s := hH.only o1 fun _ _ h => h.elim hbs hbe
  have hl : ((s.drop k).take (2 ^ 30)).length = min (2 ^ 30) (s.length - k) := by rw [List.length_take, List.length_drop]
  have hr : ∀ {le'}, Tmp le' ((Ii, .Vlong (lr k)) :: L) → Exec.evalExpr ge empty_env le' m1 restF = some (.Vlong (lr (s.length - k : Nat))) := fun g => eval_bin (eval_tmp g.tail.tail.tail.head) (eval_tmp g.head) (by
    show some (Common.Values.val.Vlong (Lib.Integers.Int64.sub (lr s.length) (lr k))) = _
    rw [lr_sub, show ((s.length : Int) - (k : Nat)) = ((s.length - k : Nat) : Int) by omega])
  have hb : ∀ {le'}, Exec.evalExpr ge empty_env le' m1 big = some (.Vint (ir (2 ^ 30 : Nat))) := by intro le'; simp only [Exec.evalExpr]; exact (rfl : _ = some (Common.Values.val.Vint (Lib.Integers.Int.shl (ir 1) (ir 30)))).trans (by decide +kernel)
  have hc : cast_int_long .Unsigned (ir (2 ^ 30 : Nat)) = lr (2 ^ 30 : Nat) := by decide +kernel
  -- the piece's length, in its temporary
  have size : ∀ {Q : Post}, (∀ le', Tmp le' ((idOf 215, .Vlong (lr ((s.drop k).take (2 ^ 30)).length)) :: (Ii, .Vlong (lr k)) :: L) → Q.normal E0 empty_env le' m1) → Wp xi ge fl.fn.file_write_all sizeF Q empty_env le1 m1 := fun hz => by
    apply wp_seq; apply wp_skip
    refine wp_if (v := Val.of_bool (decide (s.length - k < 2 ^ 30))) (b := decide (s.length - k < 2 ^ 30)) (eval_bin (hr g1) hb
      ((rfl : _ = some (Val.of_bool (Lib.Integers.Int64.ltu (lr (s.length - k : Nat)) (cast_int_long .Unsigned (ir (2 ^ 30 : Nat)))))).trans (by rw [hc, lr_ltu (by omega) (by omega)]))) (by simp [typeof]) ?_
    by_cases h30 : s.length - k < 2 ^ 30
    · rw [decide_eq_true h30]; apply wp_seq; apply wp_skip
      exact wp_set (v := .Vlong (lr (s.length - k : Nat))) (eval_cast (hr g1) rfl) (hz _ (by rw [hl, Nat.min_eq_right (by omega)]; exact g1.put _ _ rfl))
    · rw [decide_eq_false h30]; apply wp_seq; apply wp_skip
      exact wp_set (v := .Vlong (lr (2 ^ 30 : Nat))) (eval_cast hb (by rw [← hc]; rfl)) (hz _ (by rw [hl, Nat.min_eq_left (by omega)]; exact g1.put _ _ rfl))
  apply wp_seq; apply wp_seq; apply wp_seq
  apply size
  clear g1 gi gf gb gn size
  intro le1 g1
  show Wp xi ge _ _ _ empty_env le1 m1
  have gz := g1.head; have gi := g1.tail.head; have gf := g1.tail.tail.head; have gb := g1.tail.tail.tail.head
  refine wp_callB (O.write fd i (o + k) b (p + k) ((s.drop k).take (2 ^ 30))) (PTree.gempty _ _)
    (argsC (eval_tmp gf) rfl (argsC (eval_bin (eval_tmp gb) (eval_tmp gi) addc) rfl (args1 (eval_tmp gz) rfl)))
    ⟨rfl, (by have h := Held.from hH1 (k := k) (by omega); rw [← List.take_append_drop (2 ^ 30) (s.drop k)] at h; exact h.split.1), fun e => by rw [e] at hl; simp at hl; omega, by omega, a1⟩ ?_
  rintro t2 v2 m2 ⟨o2, er2, oo2, hcase⟩
  have O2 := o1.trans o2
  have OO2 : ∀ g, g ≠ fd → O.open_ m2 g = O.open_ m g := fun g hg => (oo2 g hg).trans (oo1 g hg)
  refine wp_set (v := v2) (eval_tmp (temps_gss _ _ _)) ?_
  have g2 := (g1.tail.set (idOf 216) v2 rfl).put Ww v2 rfl
  show Wp xi ge _ _ _ empty_env (PTree.set Ww v2 (PTree.set (idOf 216) v2 le1)) m2
  revert g2; generalize PTree.set Ww v2 (PTree.set (idOf 216) v2 le1) = le2; intro g2
  have ev0 : Exec.evalExpr ge empty_env le2 m2 (ci 0 tint) = some (.Vint (ir 0)) := by simp only [Exec.evalExpr]
  have neg : ∀ {a : Int}, v2 = .Vlong (lr a) → -2 ^ 63 ≤ a → a < 2 ^ 63 → Exec.evalExpr ge empty_env le2 m2 negF = some (Val.of_bool (decide (a < 0))) := fun e h1 h2 =>
    eval_bin (eval_tmp (e ▸ g2.head)) ev0 (lt0 h1 h2)
  rcases hcase with ⟨w, hw0, hw, rfl, ht2, a2, hleft⟩ | hbad
  · apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
    refine wp_if (v := Val.of_bool false) (b := false) ((neg rfl (by omega) (by omega)).trans (by rw [decide_eq_false (by omega)])) (by simp [typeof]) ?_
    refine wp_set (v := .Vint (ir 0)) ev0 ?_
    have g3 := g2.put (idOf 217) (.Vint (ir 0)) rfl
    refine wp_if (v := Val.of_bool false) (b := false) (eval_tmp g3.head) (by simp [typeof]) ?_
    apply wp_skip
    apply wp_seq; apply wp_skip
    refine wp_if (v := Val.of_bool true) (b := true) ((eval_bin (eval_tmp g3.tail.head) (w := .Vint (ir 0)) (by simp only [Exec.evalExpr]) (gt0 (by omega) (by omega))).trans (by rw [decide_eq_true (by omega)])) (by simp [typeof]) ?_
    apply wp_seq; apply wp_skip
    refine wp_set (v := .Vlong (lr (k + w : Nat))) (eval_bin (eval_tmp g3.tail.tail.head) (eval_cast (eval_tmp g3.tail.head) rfl) ?_) ?_
    · refine (rfl : _ = some (Common.Values.val.Vlong (Lib.Integers.Int64.add _ _))).trans ?_
      rw [lr_add]; rfl
    refine ⟨(s.length - (k + w)) + O.left m2, by omega, rfl, k + w, by omega, rfl, ?_, O2, er2 ∘ er1, OO2, ?_, by rw [a2, Nat.add_assoc], Nat.le_trans hleft lf1⟩
    · exact (g3.tail.tail.tail).put _ _ rfl
    · have := w1.snoc (p := ((s.drop k).take (2 ^ 30)).take w)
      rw [List.length_take, Nat.min_eq_left hk, List.take_take, Nat.min_eq_left (by omega), ← List.take_add] at this
      simpa only [List.take_take, Nat.min_eq_left (show w ≤ 2 ^ 30 by omega), O.app, O.nil, ht2, List.append_nil, List.nil_append] using this
  · have hv : v2 = .Vlong (lr (-1)) := hbad.elim (·.1) (·.1)
    subst hv
    apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
    refine wp_if (v := Val.of_bool true) (b := true) ((neg rfl (by omega) (by omega)).trans (by rfl)) (by simp [typeof]) ?_
    apply wp_seq
    refine wp_calls O.errno (PTree.gempty _ _) (vargs := []) rfl rfl ?_
    rintro t3 v3 m3 ⟨rfl, rfl, rfl⟩
    have g3 := g2.put (idOf 218) (.Vptr O.err (ofs 0)) rfl
    have er : ∀ {x}, Mem.load .Mint32 m3 O.err (zOfInt (0 : Nat)) = some (.Vint x) →
        Exec.evalExpr ge empty_env (PTree.set (idOf 218) (.Vptr O.err (ofs 0)) le2) m3 (.Ecast (.Ebinop .One (.Ederef (tmp 218 (tptr tint)) tint) (ci 4 tint) tint) tbool) = some (Val.of_bool (!Lib.Integers.Int.eq x (ir 4))) := fun {x} hx => by
      refine eval_cast (v := Val.of_bool (!Lib.Integers.Int.eq x (ir 4))) (eval_bin (v := .Vint x) ?_ (w := .Vint (ir 4)) (by simp only [Exec.evalExpr]) rfl) (of_boolT _)
      simp only [Exec.evalExpr, g3.head]; exact hx
    rcases hbad with ⟨-, he, ht2, a2, hleft⟩ | ⟨-, ⟨x, he, hx⟩, q, o', hq, ht2, a2⟩
    · refine wp_set (v := .Vint (ir 0)) (er he) ?_
      have g4 := g3.put (idOf 217) (.Vint (ir 0)) rfl
      refine wp_if (v := Val.of_bool false) (b := false) (eval_tmp g4.head) (by simp [typeof]) ?_
      apply wp_skip
      apply wp_seq; apply wp_skip
      refine wp_if (v := Val.of_bool false) (b := false) ((eval_bin (eval_tmp g4.tail.tail.head) (w := .Vint (ir 0)) (by simp only [Exec.evalExpr]) (gt0 (by omega) (by omega))).trans (by rfl)) (by simp [typeof]) ?_
      apply wp_skip
      refine ⟨(s.length - k) + O.left m3, by omega, rfl, k, hk, rfl, g4.tail.tail.tail, O2, er2 ∘ er1, OO2, ?_, a2, by omega⟩
      simpa only [O.app, O.nil, ht2, List.append_nil, List.nil_append] using w1
    · refine wp_set (v := .Vint (ir 1)) ((er he).trans (by rw [hx]; rfl)) ?_
      have g4 := g3.put (idOf 217) (.Vint (ir 1)) rfl
      refine wp_if (v := Val.of_bool true) (b := true) (eval_tmp g4.head) (by simp [typeof]) ?_
      refine wp_ret rfl (by simp only [Exec.evalExpr]; rfl) rfl ⟨m3, free_empty _, O2, er2 ∘ er1, OO2, .inr ⟨rfl, s.take k ++ q, O.acts t ++ [.wr i (o + (s.take k).length) q], o', ?_, ?_, ?_, a2⟩⟩
      · conv => rhs; rw [← List.take_append_drop k s]
        exact (List.prefix_append_right_inj _).2 (hq.trans (List.take_prefix _ _))
      · exact w1.snoc
      · simp only [O.app, O.nil, ht2, List.append_nil, List.nil_append, List.length_take, Nat.min_eq_left hk, List.append_assoc]; rfl

#print axioms write_ok

end Homeros.Reader
