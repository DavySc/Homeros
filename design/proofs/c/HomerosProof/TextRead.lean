import HomerosProof.Files
import HomerosProof.JLoop

/-! # `file_text_read` of src/file/eol.c: the next bytes of the text, each LF as CR LF if the file is dos -/

namespace Homeros.Reader

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

variable {xi : ExternalCalls} {ge : genv} {f : function} {Q : Post} {e : env} {le : temp_env} {m m' : mem}

/-- What a byte becomes in a dos file. -/
def eol (c : UInt8) : List UInt8 := if c = 10 then [13, 10] else [c]
def crlf (dos : Bool) (s : List UInt8) : List UInt8 := if dos then s.flatMap eol else s

theorem crlf_append (d : Bool) (a b : List UInt8) : crlf d (a ++ b) = crlf d a ++ crlf d b := by cases d <;> simp [crlf]
theorem crlf_length (s : List UInt8) : (crlf true s).length = s.length + s.count 10 := by
  induction s with
  | nil => rfl
  | cons c s ih =>
    simp only [crlf, ite_true, List.flatMap_cons, List.length_append, List.count_cons, List.length_cons] at ih ⊢
    rw [ih]; unfold eol; by_cases h : c = 10 <;> simp [h] <;> omega

/-- The text, assumed: `Is m x t`, the `Text` at `x` holds `t`; `foot m x`, the blocks it is made of. -/
structure FText (xi : ExternalCalls) (ge : genv) where
  Is : mem → block → List UInt8 → Prop
  foot : mem → block → block → Prop
  keep : ∀ {m m' x t}, Is m x t → Mem.unchanged_on (fun b _ => foot m x b) m m' → Is m' x t ∧ ∀ b, foot m' x b ↔ foot m x b
  old : ∀ {m x t b}, Is m x t → foot m x b → Mem.valid_block m b
  read : ∀ x t (p n : Nat) b (o : Nat), Calls xi ge (idOf 74) [tptr (.Tstruct (idOf 69) at0), tulong, tptr tschar, tulong] tulong
    { pre := fun args m => args = [.Vptr x (ofs 0), .Vlong (lr p), .Vptr b (ofs o), .Vlong (lr n)] ∧ Is m x t ∧ p + n ≤ t.length ∧ Room m b o n ∧ ¬ foot m x b ∧ o + n < 2 ^ 64
      post := fun _ m tr v m' => tr = E0 ∧ v = .Vlong (lr n) ∧ Wrote b o n m m' ∧ Held m' b o ((t.drop p).take n) }

/-! ## A byte stored -/

theorem store8 {m : mem} {b : block} {o : Nat} (c : UInt8) (hr : Room m b o 1) :
    ∃ m', Mem.store .Mint8signed m b (zOfInt o) (.Vint (ir (sval c))) = some m' ∧ Wrote b o 1 m m' ∧ Held m' b o [c] := by
  obtain ⟨m', hs, hW, -, -⟩ := store_ok .Mint8signed (.Vint (ir (sval c))) (n := 1) rfl hr (Nat.mod_one _)
  refine ⟨m', hs, hW, (Mem.loadbytes_store_same _ _ _ _ _ _ hs).trans ?_⟩
  have key : ∀ n : Fin 256, encode_int (size_chunk_nat .Mint8signed) (Lib.Integers.Int.unsigned (ir (if n.val < 128 then (n.val : Int) else (n.val : Int) - 256))) = [Lib.Integers.Byte.repr (zOfInt (n.val : Nat))] := by
    decide +kernel
  show some (inj_bytes (encode_int (size_chunk_nat .Mint8signed) (Lib.Integers.Int.unsigned (ir (sval c))))) = _
  have := key ⟨c.toNat, c.toNat_lt⟩
  rw [show sval c = (if c.toNat < 128 then (c.toNat : Int) else (c.toNat : Int) - 256) from rfl, this]; rfl

/-! ## The body -/

abbrev tTx : type := .Tstruct (idOf 69) at0
abbrev PPe : expr := .Ederef (tmp 93 (tptr tulong)) tulong
abbrev atB (x : expr) : expr := .Ederef (.Ebinop .Oadd (tmp 95 (tptr tschar)) x (tptr tschar)) tschar
abbrev wantS' : statement := skip1 (.Sset (idOf 97) (.Ebinop .Osub (tmp 85 tulong) PPe tulong))
abbrev roomS : statement := .Ssequence (skip1 (.Sifthenelse (tmp 94 tint) (skip1 (.Sset (idOf 215) (.Ecast (.Ebinop .Odiv (tmp 96 tulong) (ci 2 tint) tulong) tulong)))
  (skip1 (.Sset (idOf 215) (.Ecast (tmp 96 tulong) tulong))))) (.Sset (idOf 98) (tmp 215 tulong))
abbrev rdTxS : statement := .Ssequence (.Ssequence (skip1 (.Sifthenelse (.Ebinop .Olt (tmp 97 tulong) (tmp 98 tulong) tint) (skip1 (.Sset (idOf 216) (.Ecast (tmp 97 tulong) tulong)))
    (skip1 (.Sset (idOf 216) (.Ecast (tmp 98 tulong) tulong)))))
  (.Scall (some (idOf 217)) (.Evar (idOf 74) (tfun [tptr tTx, tulong, tptr tschar, tulong] tulong)) [tmp 92 (tptr tTx), PPe, tmp 95 (tptr tschar), tmp 216 tulong])) (.Sset (idOf 99) (tmp 217 tulong))
abbrev lf0S : statement := skip1 (.Sset (idOf 100) (.Ecast (ci 0 tint) tulong))
abbrev movS : statement := skip1 (.Sassign PPe (.Ebinop .Oadd PPe (tmp 99 tulong) tulong))
abbrev unixS : statement := skip1 (.Sifthenelse (.Eunop .Onotbool (tmp 94 tint) tint) (skip1 (.Sreturn (some (tmp 99 tulong)))) .Sskip)
abbrev is10 (x : expr) : expr := .Ebinop .Oeq (atB x) (ci 10 tint) tint
abbrev cntL : statement := .Ssequence (skip1 (.Sset (idOf 91) (.Ecast (ci 0 tint) tulong))) (.Sloop
  (.Ssequence (skip1 (.Sifthenelse (.Ebinop .Olt (tmp 91 tulong) (tmp 99 tulong) tint) .Sskip .Sbreak))
    (skip1 (.Sifthenelse (is10 (tmp 91 tulong)) (skip1 (.Sset (idOf 100) (.Ebinop .Oadd (tmp 100 tulong) (ci 1 tint) tulong))) .Sskip)))
  (skip1 (.Sset (idOf 91) (.Ebinop .Oadd (tmp 91 tulong) (ci 1 tint) tulong))))
abbrev dec (a b : Nat) : statement := .Sset (idOf a) (.Ecast (.Ebinop .Osub (tmp b tulong) (ci 1 tint) tulong) tulong)
abbrev shiftS : statement := .Ssequence (.Ssequence (.Ssequence (.Ssequence (skip1 (dec 218 90)) (.Sset (idOf 90) (tmp 218 tulong))) (dec 219 101)) (.Sset (idOf 101) (tmp 219 tulong)))
  (.Sassign (atB (tmp 218 tulong)) (atB (tmp 219 tulong)))
abbrev crS : statement := skip1 (.Sifthenelse (is10 (tmp 101 tulong)) (.Ssequence (.Ssequence (skip1 (dec 220 90)) (.Sset (idOf 90) (tmp 220 tulong))) (.Sassign (atB (tmp 220 tulong)) (ci 13 tint))) .Sskip)
abbrev spreadL : statement := .Ssequence (skip1 (.Sset (idOf 101) (tmp 99 tulong))) (.Ssequence (skip1 (.Sset (idOf 90) (.Ebinop .Oadd (tmp 99 tulong) (tmp 100 tulong) tulong)))
  (.Sloop (.Ssequence (skip1 (.Sifthenelse (.Ebinop .Ogt (tmp 101 tulong) (ci 0 tint) tint) .Sskip .Sbreak)) (.Ssequence shiftS crS)) .Sskip))
kernel_rfl tread_body : fl.body.file_text_read = .Ssequence wantS' (.Ssequence roomS (.Ssequence rdTxS (.Ssequence lf0S (.Ssequence movS (.Ssequence unixS (.Ssequence cntL (.Ssequence spreadL
  (skip1 (.Sreturn (some (.Ebinop .Oadd (tmp 99 tulong) (tmp 100 tulong) tulong)))))))))))

/-- How much is read at once. -/
def step1 (n p cap : Nat) (dos : Bool) : Nat := min (n - p) (if dos then cap / 2 else cap)

/-- `pb`: where `*pos` is. -/
def treadSpec (T : FText xi ge) (xb : block) (tx : List UInt8) (pb : block) (n p : Nat) (dos : Bool) (b : block) (cap : Nat) : FunSpec where
  pre args m := args = [.Vptr xb (ofs 0), .Vptr pb (ofs 0), .Vlong (lr n), Val.of_bool dos, .Vptr b (ofs 0), .Vlong (lr cap)] ∧ T.Is m xb tx ∧ p ≤ n ∧ n ≤ tx.length ∧ tx.length < 2 ^ 62 ∧ cap < 2 ^ 62 ∧
    Mem.load .Mint64 m pb (zOfInt (0 : Nat)) = some (.Vlong (lr p)) ∧ Room m pb 0 8 ∧ Room m b 0 cap ∧ ¬ T.foot m xb b ∧ ¬ T.foot m xb pb ∧ b ≠ pb
  post _ m t v m' := let k := step1 n p cap dos; let s := crlf dos ((tx.drop p).take k)
    t = E0 ∧ Only (fun b' i => Span pb 0 8 b' i ∨ Span b 0 cap b' i) m m' ∧ v = .Vlong (lr s.length) ∧ s.length ≤ cap ∧ Held m' b 0 s ∧
    Mem.load .Mint64 m' pb (zOfInt (0 : Nat)) = some (.Vlong (lr (p + k : Nat)))

theorem is_lf (c : UInt8) : Lib.Integers.Int.eq (ir (sval c)) (ir 10) = decide (c = 10) := by
  have key : ∀ n : Fin 256, Lib.Integers.Int.eq (ir (if n.val < 128 then (n.val : Int) else (n.val : Int) - 256)) (ir 10) = decide (n.val = 10) := by decide +kernel
  refine (key ⟨c.toNat, c.toNat_lt⟩).trans (decide_eq_decide.2 ⟨fun h => UInt8.toNat_inj.1 h, fun h => by rw [h]; rfl⟩)

section
variable {L : List (ident × val)} {b : block} {s : List UInt8}

theorem eval_atB {x : expr} {i : Nat} (gB : PTree.get BP le = some (.Vptr b (ofs 0))) (hx : Exec.evalExpr ge e le m x = some (.Vlong (lr i))) (ht : typeof x = tulong) (hH : Held m b 0 s) (hi : i < s.length) (hs : s.length < 2 ^ 63) :
    Exec.evalExpr ge e le m (atB x) = some (.Vint (ir (sval s[i]))) := by
  have h : Exec.evalExpr ge e le m (.Ebinop .Oadd (tmp 95 (tptr tschar)) x (tptr tschar)) = some (.Vptr b (ofs (0 + i))) := eval_bin (eval_tmp gB) hx (by rw [ht]; exact addc)
  simp only [Exec.evalExpr] at h ⊢
  simp only [h]
  show Mem.load .Mint8signed m b (Ptrofs.unsigned _) = _
  rw [unsigned_ofs (by omega)]; exact hH.char_at hi

theorem wp_store8 {x a : expr} {i : Nat} {w : val} {c : UInt8} (gB : PTree.get BP le = some (.Vptr b (ofs 0))) (hx : Exec.evalExpr ge e le m x = some (.Vlong (lr i))) (ht : typeof x = tulong)
    (hr : Room m b i 1) (hi6 : i < 2 ^ 63) (ha : Exec.evalExpr ge e le m a = some w) (hw : sem_cast w (typeof a) tschar m = some (.Vint (ir (sval c))))
    (hq : ∀ m', Wrote b i 1 m m' → Held m' b i [c] → Q.normal E0 e le m') : Wp xi ge f (.Sassign (atB x) a) Q e le m := by
  have h : Exec.evalExpr ge e le m (.Ebinop .Oadd (tmp 95 (tptr tschar)) x (tptr tschar)) = some (.Vptr b (ofs (0 + i))) := eval_bin (eval_tmp gB) hx (by rw [ht]; exact addc)
  obtain ⟨m', hs, hW, hh⟩ := store8 c hr
  refine wp_assign (loc := b) (ofs := ofs (0 + i)) (bf := .Full) ?_ ha hw ?_ (hq m' hW hh)
  · simp only [Exec.evalExpr] at h; simp only [Exec.evalLvalue, Exec.evalExpr, h]
  · simp only [Exec.assignLoc, typeof, show access_mode tschar = .By_value .Mint8signed from rfl]
    show Mem.store _ _ _ (Ptrofs.unsigned _) _ = _
    rw [unsigned_ofs (by omega), Nat.zero_add]; exact hs

theorem cast_char (c : UInt8) : sem_cast (.Vint (ir (sval c))) tschar tschar m = some (.Vint (ir (sval c))) := by
  have key : ∀ n : Fin 256, bv32 (cast_int_int .I8 .Signed (ir (if n.val < 128 then (n.val : Int) else (n.val : Int) - 256))) = bv32 (ir (if n.val < 128 then (n.val : Int) else (n.val : Int) - 256)) := by decide +kernel
  show some (Common.Values.val.Vint (cast_int_int .I8 .Signed _)) = _
  exact congrArg (fun x => some (Common.Values.val.Vint x)) (bv32_inj.1 (key ⟨c.toNat, c.toNat_lt⟩))

theorem sub1 {i : Nat} (h : 0 < i) : sem_binary_operation ge.genv_cenv .Osub (.Vlong (lr i)) tulong (.Vint (ir 1)) tint m = some (.Vlong (lr (i - 1 : Nat))) := by
  refine (rfl : _ = some (Common.Values.val.Vlong (Lib.Integers.Int64.sub (lr i) (cast_int_long .Signed (ir 1))))).trans ?_
  rw [show cast_int_long .Signed (ir 1) = lr 1 from by decide +kernel, lr_sub, show ((i : Int) - 1) = ((i - 1 : Nat) : Int) by omega]
theorem add1 {i : Nat} : sem_binary_operation ge.genv_cenv .Oadd (.Vlong (lr i)) tulong (.Vint (ir 1)) tint m = some (.Vlong (lr (i + 1 : Nat))) := by
  refine (rfl : _ = some (Common.Values.val.Vlong (Lib.Integers.Int64.add (lr i) (cast_int_long .Signed (ir 1))))).trans ?_
  rw [show cast_int_long .Signed (ir 1) = lr 1 from by decide +kernel, lr_add]; rfl
theorem ugt0 {i : Nat} (h : i < 2 ^ 64) : sem_binary_operation ge.genv_cenv .Ogt (.Vlong (lr i)) tulong (.Vint (ir 0)) tint m = some (Val.of_bool (decide (0 < i))) := by
  refine (rfl : _ = some (Val.of_bool (Lib.Integers.Int64.ltu (cast_int_long .Signed (ir 0)) (lr i)))).trans ?_
  rw [show cast_int_long .Signed (ir 0) = lr (0 : Nat) from by decide +kernel, lr_ltu (by omega) h]

/-- The LFs are counted. -/
theorem wp_cnt (g : Tmp le ((idOf 100, .Vlong (lr (0 : Nat))) :: (idOf 99, .Vlong (lr s.length)) :: L)) (hBL : (BP, .Vptr b (ofs 0)) ∈ L)
    (h1 : (L.map Prod.fst).contains (idOf 100) = false) (h2 : (L.map Prod.fst).contains (idOf 91) = false) (hH : Held m b 0 s) (hs : s.length < 2 ^ 63)
    (hq : ∀ le', Tmp le' ((idOf 100, .Vlong (lr (s.count 10 : Nat))) :: (idOf 99, .Vlong (lr s.length)) :: L) → Q.normal E0 e le' m) : Wp xi ge f cntL Q e le m := by
  let I : Nat → trace → Assn := fun n t e' le' m' => t = E0 ∧ e' = e ∧ m' = m ∧ ∃ i, i ≤ s.length ∧ n = s.length - i ∧ Tmp le' ((idOf 91, .Vlong (lr i)) :: (idOf 100, .Vlong (lr ((s.take i).count 10 : Nat))) :: (idOf 99, .Vlong (lr s.length)) :: L)
  let J : Nat → trace → Assn := fun n t e' le' m' => t = E0 ∧ e' = e ∧ m' = m ∧ ∃ i, i < s.length ∧ n = s.length - i ∧ Tmp le' ((idOf 91, .Vlong (lr i)) :: (idOf 100, .Vlong (lr ((s.take (i + 1)).count 10 : Nat))) :: (idOf 99, .Vlong (lr s.length)) :: L)
  have c3 : ∀ {x y : val}, (([(idOf 100, x), (idOf 99, y)] ++ L).map Prod.fst).contains (idOf 91) = false := fun {x y} => by
    simp only [List.cons_append, List.nil_append, List.map_cons, List.contains_cons, h2, Bool.or_false]; decide
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_set (v := .Vlong (lr (0 : Nat))) rfl ?_
  refine wp_loop (I := I) (J := J) ?_ ?_ (n := s.length - 0) ⟨rfl, rfl, rfl, 0, Nat.zero_le _, rfl, g.put _ _ c3⟩
  · rintro n t e' le1 m1 ⟨rfl, rfl, rfl, i, hi, rfl, g1⟩
    apply wp_seq; apply wp_seq; apply wp_skip
    refine wp_if (v := Val.of_bool (decide (i < s.length))) (b := decide (i < s.length)) (eval_bin (eval_tmp g1.head) (eval_tmp g1.tail.tail.head) ((Exec.lt_ll ..).trans (by rw [lr_ltu (by omega) (by omega)]))) (by simp [typeof]) ?_
    by_cases h : i < s.length
    case neg =>
      rw [decide_eq_false h]; apply wp_break
      obtain rfl : i = s.length := by omega
      have := g1.tail; rw [List.take_length] at this
      exact hq _ this
    rw [decide_eq_true h]; apply wp_skip
    apply wp_seq; apply wp_skip
    have gB' := g1 _ (.tail _ (.tail _ (.tail _ hBL)))
    refine wp_if (v := Val.of_bool (decide (s[i] = 10))) (b := decide (s[i] = 10)) ((eval_bin (eval_atB gB' (eval_tmp g1.head) rfl hH h hs) (w := .Vint (ir 10)) (by simp only [Exec.evalExpr]) rfl).trans (congrArg (fun x => some (Val.of_bool x)) (is_lf s[i]))) (by simp [typeof]) ?_
    have ht : s.take (i + 1) = s.take i ++ [s[i]] := by simp
    by_cases hc : s[i] = 10
    · rw [decide_eq_true hc]
      apply wp_seq; apply wp_skip
      refine wp_set (eval_bin (eval_tmp g1.tail.head) (w := .Vint (ir 1)) (by simp only [Exec.evalExpr]) add1) ⟨rfl, rfl, rfl, i, h, rfl, ?_⟩
      rw [ht, List.count_append, hc]
      have g2 := g1.tail.tail.put (idOf 100) (.Vlong (lr ((s.take i).count 10 + 1 : Nat))) (by simp only [List.map_cons, List.contains_cons, h1, Bool.or_false]; decide)
      intro x hx
      cases hx with
      | head => exact (temps_gso _ _ (show idOf 91 ≠ idOf 100 from by decide)).trans g1.head
      | tail _ hx => exact g2 x hx
    · rw [decide_eq_false hc]
      refine wp_skip ⟨rfl, rfl, rfl, i, h, rfl, ?_⟩
      rw [ht, List.count_append, show [s[i]].count 10 = 0 from by simp [hc]]; exact g1
  · rintro n t e' le1 m1 ⟨rfl, rfl, rfl, i, hi, rfl, g1⟩
    apply wp_seq; apply wp_skip
    exact wp_set (eval_bin (eval_tmp g1.head) (w := .Vint (ir 1)) (by simp only [Exec.evalExpr]) add1) ⟨s.length - (i + 1), by omega, rfl, rfl, rfl, i + 1, hi, rfl, g1.tail.put _ _ c3⟩

/-- Each byte moves to its place, from the end, and each LF gets its CR. -/
theorem wp_spread {cap : Nat} (g : Tmp le ((idOf 100, .Vlong (lr (s.count 10 : Nat))) :: (idOf 99, .Vlong (lr s.length)) :: L)) (hBL : (BP, .Vptr b (ofs 0)) ∈ L)
    (hL : ∀ i ∈ [idOf 90, idOf 101, idOf 218, idOf 219, idOf 220], (L.map Prod.fst).contains i = false) (hH : Held m b 0 s) (hr : Room m b 0 cap) (hc : s.length + s.count 10 ≤ cap) (hcap : cap < 2 ^ 62)
    (hq : ∀ le' m', Tmp le' ((idOf 100, .Vlong (lr (s.count 10 : Nat))) :: (idOf 99, .Vlong (lr s.length)) :: L) → Wrote b 0 cap m m' → Held m' b 0 (crlf true s) → Q.normal E0 e le' m') : Wp xi ge f spreadL Q e le m := by
  let B : List (ident × val) := (idOf 100, .Vlong (lr (s.count 10 : Nat))) :: (idOf 99, .Vlong (lr s.length)) :: L
  have cB : ∀ i ∈ [idOf 90, idOf 101, idOf 218, idOf 219, idOf 220], (B.map Prod.fst).contains i = false := fun i hi => by
    simp only [B, List.map_cons, List.contains_cons, hL i hi, Bool.or_false]
    simp only [List.mem_cons, List.not_mem_nil, or_false] at hi
    rcases hi with rfl | rfl | rfl | rfl | rfl <;> decide
  let I : Nat → trace → Assn := fun n t e' le' m' => t = E0 ∧ e' = e ∧ Wrote b 0 cap m m' ∧ ∃ i, n = i ∧ i ≤ s.length ∧ Tmp le' ((idOf 101, .Vlong (lr i)) :: (idOf 90, .Vlong (lr (i + (s.take i).count 10 : Nat))) :: B) ∧
    Held m' b 0 (s.take i) ∧ Held m' b (i + (s.take i).count 10) (crlf true (s.drop i))
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_set (eval_tmp g.tail.head) ?_
  have g1 := g.put (idOf 101) (.Vlong (lr s.length)) (cB _ (by simp))
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_set (v := .Vlong (lr (s.length + s.count 10 : Nat))) (eval_bin (eval_tmp g1.tail.tail.head) (eval_tmp g1.tail.head) ?_) ?_
  · refine (rfl : _ = some (Common.Values.val.Vlong (Lib.Integers.Int64.add _ _))).trans ?_
    rw [lr_add]; rfl
  have g2 := g.put (idOf 90) (.Vlong (lr (s.length + s.count 10 : Nat))) (cB _ (by simp))
  have sw : ∀ {le' : temp_env} {i j : Nat} {v w : val}, i ≠ j → idOf j ≠ idOf i → PTree.get (idOf i) le' = some v → Tmp le' B → (B.map Prod.fst).contains (idOf j) = false →
      Tmp (PTree.set (idOf j) w le') ((idOf i, v) :: (idOf j, w) :: B) := fun {le' i j v w} _ hn hv hB hj x hx => by
    cases hx with
    | head => rw [temps_gso _ _ hn.symm]; exact hv
    | tail _ hx => exact hB.put _ _ hj x hx
  refine wp_loop (I := I) (J := fun n t e' le' m' => ∃ n' < n, I n' t e' le' m') ?_ ?_ (n := s.length)
    ⟨rfl, rfl, Only.refl _ _, s.length, rfl, Nat.le_refl _, by rw [List.take_length]; exact sw (by decide) (by decide) g1.head g1.tail (cB _ (by simp)), by rwa [List.take_length], by rw [List.drop_length]; exact Held.nil _ _ _⟩
  case refine_2 =>
    rintro n t e' le' m' ⟨n', hn, h⟩
    exact wp_skip ⟨n', hn, by rw [append_E0]; exact h⟩
  rintro i t e' le1 m1 ⟨rfl, rfl, W1, _, rfl, hi, g3, hA, hZ⟩
  have hle : (s.take i).count 10 ≤ s.count 10 := (List.take_sublist _ _).count_le _
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_if (v := Val.of_bool (decide (0 < i))) (b := decide (0 < i)) (eval_bin (eval_tmp g3.head) (w := .Vint (ir 0)) (by simp only [Exec.evalExpr]) (ugt0 (by omega))) (by simp [typeof]) ?_
  by_cases h : 0 < i
  case neg =>
    rw [decide_eq_false h]; apply wp_break
    obtain rfl : i = 0 := by omega
    exact hq _ _ g3.tail.tail W1 (by simpa using hZ)
  rw [decide_eq_true h]; apply wp_skip
  obtain ⟨i, rfl⟩ : ∃ k, i = k + 1 := ⟨i - 1, by omega⟩
  have hs1 : i < s.length := hi
  have ht : s.take (i + 1) = s.take i ++ [s[i]] := by simp
  have hd : s.drop i = s[i] :: s.drop (i + 1) := List.drop_eq_getElem_cons hs1
  generalize hc0 : (s.take (i + 1)).count 10 = q at *
  -- the byte moves
  have gB := g3 _ (.tail _ (.tail _ (.tail _ (.tail _ hBL))))
  have hdec : ∀ {a : Nat} {j : Nat} {le' : temp_env} {mm : mem}, 0 < j → PTree.get (idOf a) le' = some (.Vlong (lr j)) → Exec.evalExpr ge e' le' mm (.Ecast (.Ebinop .Osub (tmp a tulong) (ci 1 tint) tulong) tulong) = some (.Vlong (lr (j - 1 : Nat))) := fun h0 hg =>
    eval_cast (eval_bin (eval_tmp hg) (w := .Vint (ir 1)) (by simp only [Exec.evalExpr]) (sub1 h0)) rfl
  apply wp_seq; apply wp_seq; apply wp_seq; apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_set (hdec (by omega) g3.tail.head) ?_
  rw [show i + 1 + q - 1 = i + q by omega]
  have g4 := (g3.tail.tail.set (idOf 218) (.Vlong (lr (i + q : Nat))) (cB _ (by simp)))
  refine wp_set (eval_tmp (temps_gss _ _ _)) ?_
  refine wp_set (hdec (by omega) (?_ : PTree.get (idOf 101) _ = some (Common.Values.val.Vlong (lr (i + 1 : Nat))))) ?_
  · rw [temps_gso _ _ (by decide), temps_gso _ _ (by decide)]; exact g3.head
  rw [show i + 1 - 1 = i by omega]
  refine wp_set (eval_tmp (temps_gss _ _ _)) ?_
  let le5 := PTree.set (idOf 101) (.Vlong (lr i)) (PTree.set (idOf 219) (.Vlong (lr i)) (PTree.set (idOf 90) (.Vlong (lr (i + q : Nat))) (PTree.set (idOf 218) (.Vlong (lr (i + q : Nat))) le1)))
  show Wp xi ge f _ _ e' le5 m1
  have g5 : Tmp le5 ((idOf 101, .Vlong (lr i)) :: (idOf 90, .Vlong (lr (i + q : Nat))) :: B) := by
    intro x hx
    cases hx with
    | head => exact temps_gss _ _ _
    | tail _ hx => cases hx with
      | head => simp (config := {decide := true}) only [le5, temps_gso, temps_gss]
      | tail _ hx => exact ((((g3.tail.tail.set (idOf 218) _ (cB _ (by simp))).set (idOf 90) _ (cB _ (by simp))).set (idOf 219) _ (cB _ (by simp))).set (idOf 101) _ (cB _ (by simp))) x hx
  have t251 : PTree.get (idOf 218) le5 = some (.Vlong (lr (i + q : Nat))) := by simp (config := {decide := true}) only [le5, temps_gso, temps_gss]
  have t252 : PTree.get (idOf 219) le5 = some (.Vlong (lr i)) := by simp (config := {decide := true}) only [le5, temps_gso, temps_gss]
  clear_value le5
  have gB5 := g5 _ (.tail _ (.tail _ (.tail _ (.tail _ hBL))))
  have rm : ∀ {mm}, Wrote b 0 cap m mm → ∀ {j}, j < cap → Room mm b j 1 := by intro mm w j hj i' hi'; exact (hr.keep w) i' ⟨by have := hi'.1; omega, by have := hi'.2; omega⟩
  have hAl : (s.take (i + 1)).length = i + 1 := by rw [List.length_take]; omega
  have hex : Exec.evalExpr ge e' le5 m1 (atB (tmp 219 tulong)) = some (.Vint (ir (sval s[i]))) := by
    rw [eval_atB gB5 (eval_tmp t252) rfl hA (by omega) (by omega), List.getElem_take]
  refine wp_store8 (c := s[i]) gB5 (eval_tmp t251) rfl (rm W1 (by omega)) (by omega) hex (cast_char _) fun m2 w2 hN => ?_
  have W2 : Wrote b 0 cap m m2 := W1.trans (w2.mono fun _ _ h => ⟨h.1, by have := h.2.1; omega, by have := h.2.2; omega⟩)
  have hZ2 : Held m2 b (i + q) (s[i] :: crlf true (s.drop (i + 1))) :=
    hN.append (by rw [show i + q + [s[i]].length = i + 1 + q by simp; omega]; exact hZ.only w2 fun _ h hs => by have := h.1; have := hs.2.2; omega)
  have hA2 : Held m2 b 0 (s.take i) := by
    rw [ht] at hA
    exact hA.split.1.only w2 fun _ h hs => by have := h.2; have := hs.2.1; rw [List.length_take] at *; omega
  have hAi : Held m2 b 0 (s.take i ++ [s[i]]) := by
    refine hA2.append ?_
    rw [Nat.zero_add, List.length_take, Nat.min_eq_left (by omega)]
    by_cases h0 : q = 0
    · subst h0; exact hN
    · rw [ht] at hA
      have := hA.split.2
      rw [Nat.zero_add, List.length_take, Nat.min_eq_left (by omega)] at this
      exact this.only w2 fun _ h hs => by have := h.2; have := hs.2.1; simp only [List.length_singleton] at *; omega
  rw [← ht] at hAi
  -- and its CR
  apply wp_seq; apply wp_skip
  refine wp_if (v := Val.of_bool (decide (s[i] = 10))) (b := decide (s[i] = 10)) ((eval_bin (eval_atB gB5 (eval_tmp g5.head) rfl hAi (by omega) (by omega)) (w := .Vint (ir 10)) (by simp only [Exec.evalExpr]) rfl).trans (congrArg (fun x => some (Val.of_bool x)) ((congrArg (fun c => Lib.Integers.Int.eq (ir (sval c)) (ir 10)) List.getElem_take).trans (is_lf s[i])))) (by simp [typeof]) ?_
  rw [ht, List.count_append] at hc0
  by_cases hc : s[i] = 10
  · rw [decide_eq_true hc]
    rw [hc] at hc0 hZ2
    have hq1 : (s.take i).count 10 + 1 = q := hc0
    apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
    refine wp_set (hdec (by omega) g5.tail.head) ?_
    refine wp_set (eval_tmp (temps_gss _ _ _)) ?_
    have g6 : Tmp (PTree.set (idOf 90) (.Vlong (lr (i + q - 1 : Nat))) (PTree.set (idOf 220) (.Vlong (lr (i + q - 1 : Nat))) le5)) ((idOf 101, .Vlong (lr i)) :: (idOf 90, .Vlong (lr (i + q - 1 : Nat))) :: B) :=
      sw (by decide) (by decide) (by rw [temps_gso _ _ (by decide)]; exact g5.head) (g5.tail.tail.set (idOf 220) _ (cB _ (by simp))) (cB _ (by simp))
    refine wp_store8 (c := 13) (g6 _ (.tail _ (.tail _ (.tail _ (.tail _ hBL))))) (eval_tmp (by rw [temps_gso _ _ (by decide)]; exact temps_gss _ _ _)) rfl
      (rm W2 (by omega)) (by omega) (w := .Vint (ir 13)) (by simp only [Exec.evalExpr]) (by rfl) fun m3 w3 hC => ?_
    refine ⟨i, by omega, rfl, rfl, W2.trans (w3.mono fun _ _ h => ⟨h.1, by have := h.2.1; omega, by have := h.2.2; omega⟩), i, rfl, by omega, ?_, ?_, ?_⟩
    · rw [show i + (s.take i).count 10 = i + q - 1 by omega]; exact g6
    · exact hA2.only w3 fun _ h hs => by have := h.2; have := hs.2.1; rw [List.length_take] at *; omega
    · rw [hd, hc, show crlf true (10 :: s.drop (i + 1)) = [13] ++ (10 :: crlf true (s.drop (i + 1))) from rfl, show i + (s.take i).count 10 = i + q - 1 by omega]
      exact hC.append (by rw [show i + q - 1 + [(13 : UInt8)].length = i + q by simp; omega]; exact hZ2.only w3 fun _ h hs => by have := h.1; have := hs.2.2; omega)
  · rw [decide_eq_false hc]
    have hq1 : (s.take i).count 10 = q := by simpa [hc] using hc0
    refine wp_skip ⟨i, by omega, rfl, rfl, W2, i, rfl, by omega, by rw [hq1]; exact g5, hA2, ?_⟩
    rw [hd, show crlf true (s[i] :: s.drop (i + 1)) = s[i] :: crlf true (s.drop (i + 1)) from by simp only [crlf, ite_true, List.flatMap_cons, eol, hc, ite_false, List.singleton_append], hq1]; exact hZ2
end

theorem div2 {i : Nat} (h : i < 2 ^ 63) : sem_binary_operation ge.genv_cenv .Odiv (.Vlong (lr i)) tulong (.Vint (ir 2)) tint m = some (.Vlong (lr (i / 2 : Nat))) := by
  show (if (Lib.Integers.Int64.eq (cast_int_long .Signed (ir 2)) Lib.Integers.Int64.zero) = true then none else some (Common.Values.val.Vlong (Lib.Integers.Int64.divu (lr i) (cast_int_long .Signed (ir 2))))) = _
  rw [show Lib.Integers.Int64.eq (cast_int_long .Signed (ir 2)) Lib.Integers.Int64.zero = false from by decide +kernel, show cast_int_long .Signed (ir 2) = lr (2 : Nat) from by decide +kernel]
  have u : ∀ n : Nat, n < 2 ^ 64 → Lib.Integers.Int64.unsigned (lr n) = zOfInt n := fun n hn => intOfZ_injective (by rw [intOfZ_Int64_unsigned, lr_nat n hn, intOfZ_zOfInt])
  show some (Common.Values.val.Vlong (Lib.Integers.Int64.repr (ZArith.BinInt.Z.div (Lib.Integers.Int64.unsigned (lr i)) (Lib.Integers.Int64.unsigned (lr (2 : Nat)))))) = _
  rw [u i (by omega), u 2 (by omega)]
  exact congrArg (fun z => some (Common.Values.val.Vlong (Lib.Integers.Int64.repr z))) (intOfZ_injective (by
    simp only [ZArith.BinInt.Z.div, intOfZ_zOfInt]; show (i : Int) / 2 = _; omega))

/-- `t = c ? a1 : a2` -/
theorem wp_tern {t : ident} {c a1 a2 : expr} {b : Bool} {v1 v2 : val} (hc : Exec.evalExpr ge e le m c = some (Val.of_bool b)) (ht : typeof c = tint) (h1 : Exec.evalExpr ge e le m a1 = some v1) (h2 : Exec.evalExpr ge e le m a2 = some v2)
    (hq : Q.normal E0 e (PTree.set t (if b then v1 else v2) le) m) : Wp xi ge f (skip1 (.Sifthenelse c (skip1 (.Sset t a1)) (skip1 (.Sset t a2)))) Q e le m := by
  apply wp_seq; apply wp_skip
  refine wp_if (v := Val.of_bool b) (b := b) hc (by simp [ht]) ?_
  cases b
  · apply wp_seq; apply wp_skip; exact wp_set h2 hq
  · apply wp_seq; apply wp_skip; exact wp_set h1 hq

theorem wp_retl {r : expr} {i : Lib.Integers.int64} (hf : f.fn_return = tulong) (hr : Exec.evalExpr ge e le m r = some (.Vlong i)) (ht : typeof r = tulong)
    (h : ∃ m', Mem.free_list m (blocks_of_env ge e) = some m' ∧ Q.ret E0 (.Vlong i) m') : Wp xi ge f (skip1 (.Sreturn (some r))) Q e le m := by
  obtain ⟨m', h1, h2⟩ := h
  apply wp_seq; apply wp_skip; apply wp_return_some_eval
  rw [hr, ht, hf]
  simp only [show sem_cast (.Vlong i) tulong tulong m = some (.Vlong i) from rfl, h1]
  exact h2

theorem tread_ok (T : FText xi ge) (xb : block) (tx : List UInt8) (pb : block) (n p : Nat) (dos : Bool) (b : block) (cap : Nat) :
    Satisfies xi ge (.Internal fl.fn.file_text_read) (treadSpec T xb tx pb n p dos b cap) := by
  let le0 := PTree.set (idOf 96) (.Vlong (lr cap)) (PTree.set BP (.Vptr b (ofs 0)) (PTree.set (idOf 94) (Val.of_bool dos) (PTree.set (idOf 85) (.Vlong (lr n)) (PTree.set (idOf 93) (.Vptr pb (ofs 0))
    (PTree.set (idOf 92) (.Vptr xb (ofs 0)) (create_undef_temps fl.fn.file_text_read.fn_temps))))))
  refine satisfies_internal (Entry := fun _ m₀ e le m => e = empty_env ∧ le = le0 ∧ m = m₀) ?_ ?_
  · rintro args m ⟨rfl, -⟩
    exact ⟨empty_env, le0, m, ⟨.nil _, norepet_of_nodup (by decide), fun x y hx hy => (by decide : ∀ x ∈ _, ∀ y ∈ _, x ≠ y) x hx y hy, .nil _ _, rfl⟩, rfl, rfl, rfl⟩
  rintro args m₀ ⟨rfl, hT, hp, hn, h62, hcap, hpos, hpr, hr, hfb, hfp, hbp⟩
  rw [triple_iff_wp]
  rintro e le m ⟨rfl, rfl, rfl⟩
  let L : List (ident × val) := [(idOf 92, .Vptr xb (ofs 0)), (idOf 93, .Vptr pb (ofs 0)), (idOf 85, .Vlong (lr n)), (idOf 94, Val.of_bool dos), (BP, .Vptr b (ofs 0)), (idOf 96, .Vlong (lr cap))]
  have g0 : Tmp le0 L := by
    intro x hx; simp only [L, List.mem_cons, List.not_mem_nil, or_false] at hx
    rcases hx with rfl | rfl | rfl | rfl | rfl | rfl <;> simp (config := {decide := true}) only [le0, temps_gso, temps_gss]
  have hBL : (BP, Common.Values.val.Vptr b (ofs 0)) ∈ L := by simp [L]
  have ePP : ∀ {le : temp_env} {m' : mem} {x : Nat}, PTree.get (idOf 93) le = some (.Vptr pb (ofs 0)) → Mem.load .Mint64 m' pb (zOfInt (0 : Nat)) = some (.Vlong (lr x)) → Exec.evalExpr ge empty_env le m' PPe = some (.Vlong (lr x)) := fun g h => by
    simp only [Exec.evalExpr, g]; exact h
  rw [fl.fn.file_text_read.fn_body_eq, tread_body]
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_set (v := .Vlong (lr (n - p : Nat))) (eval_bin (eval_tmp g0.tail.tail.head) (ePP g0.tail.head hpos) ?_) ?_
  · show some (Common.Values.val.Vlong (Lib.Integers.Int64.sub (lr n) (lr p))) = _
    rw [lr_sub, show ((n : Int) - (p : Nat)) = ((n - p : Nat) : Int) by omega]
  have g1 := g0.put (idOf 97) (.Vlong (lr (n - p : Nat))) rfl
  -- the room
  let room := if dos then cap / 2 else cap
  have hroom : room ≤ cap := by simp only [room]; split <;> omega
  apply wp_seq; apply wp_seq
  refine wp_tern (b := dos) (eval_tmp g1.tail.tail.tail.tail.head) rfl (eval_cast (eval_bin (eval_tmp g1.tail.tail.tail.tail.tail.tail.head) (w := .Vint (ir 2)) (by simp only [Exec.evalExpr]) (div2 (by omega))) rfl)
    (eval_cast (eval_tmp g1.tail.tail.tail.tail.tail.tail.head) rfl) ?_
  rw [show (if dos = true then Common.Values.val.Vlong (lr (cap / 2 : Nat)) else .Vlong (lr cap)) = .Vlong (lr room) from by simp only [room]; split <;> rfl]
  refine wp_set (eval_tmp (temps_gss _ _ _)) ?_
  have g2 := (g1.set (idOf 215) (.Vlong (lr room)) rfl).put (idOf 98) (.Vlong (lr room)) rfl
  -- the read
  obtain ⟨k, hk⟩ : ∃ k, k = min (n - p) room := ⟨_, rfl⟩
  apply wp_seq; apply wp_seq; apply wp_seq
  refine wp_tern (b := decide (n - p < room)) (eval_bin (eval_tmp g2.tail.head) (eval_tmp g2.head) ((Exec.lt_ll ..).trans (by rw [lr_ltu (by omega) (by omega)]))) rfl (eval_cast (eval_tmp g2.tail.head) rfl) (eval_cast (eval_tmp g2.head) rfl) ?_
  rw [show (if decide (n - p < room) = true then Common.Values.val.Vlong (lr (n - p : Nat)) else .Vlong (lr room)) = .Vlong (lr k) from by simp only [decide_eq_true_eq]; split <;> (congr 3; omega)]
  have g3 := g2.put (idOf 216) (.Vlong (lr k)) rfl
  have gL := g3.tail.tail.tail
  refine wp_calls' (T.read xb tx p k b 0) (PTree.gempty _ _) (argsC (eval_tmp gL.head) rfl (argsC (ePP gL.tail.head hpos) rfl (argsC (eval_tmp gL.tail.tail.tail.tail.head) rfl (args1 (eval_tmp g3.head) rfl))))
    ⟨rfl, hT, by omega, fun i hi => hr i ⟨hi.1, by have := hi.2; omega⟩, hfb, by omega⟩ ?_
  rintro t1 v1 m1 ⟨rfl, rfl, w1, h1⟩
  have hs : ((tx.drop p).take k).length = k := by rw [List.length_take, List.length_drop]; omega
  obtain ⟨s, hsd⟩ : ∃ s, s = (tx.drop p).take k := ⟨_, rfl⟩
  rw [← hsd] at h1 hs
  have so : ∀ (v : val) (l : temp_env), set_opttemp (some (idOf 217)) v l = PTree.set (idOf 217) v l := fun _ _ => rfl
  rw [so]
  refine wp_set (v := .Vlong (lr k)) (eval_tmp (temps_gss _ _ _)) ?_
  have g4 := (gL.set (idOf 217) (.Vlong (lr k)) rfl).put (idOf 99) (.Vlong (lr k)) rfl
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_set (v := .Vlong (lr (0 : Nat))) rfl ?_
  have g5 := g4.put (idOf 100) (.Vlong (lr (0 : Nat))) rfl
  -- the place moves on
  apply wp_seq; apply wp_seq; apply wp_skip
  have hpos1 : Mem.load .Mint64 m1 pb (zOfInt (0 : Nat)) = some (.Vlong (lr p)) := w1.load hpos (n := 8) rfl fun i _ hs => hbp hs.1.symm
  have hpr1 : Room m1 pb 0 8 := hpr.keep w1
  obtain ⟨m2, hs2, w2, hl2, -⟩ := store_ok .Mint64 (.Vlong (lr (p + k : Nat))) (n := 8) rfl hpr1 (by rfl)
  refine wp_assign (loc := pb) (ofs := ofs 0) (bf := .Full) (v := .Vlong (lr (p + k : Nat))) (v2 := .Vlong (lr (p + k : Nat))) (m' := m2) ?_ (eval_bin (ePP g5.tail.tail.tail.head hpos1) (eval_tmp g5.tail.head) ?_) rfl ?_ ?_
  · simp only [Exec.evalLvalue, Exec.evalExpr, g5.tail.tail.tail.head]
  · refine (rfl : _ = some (Common.Values.val.Vlong (Lib.Integers.Int64.add _ _))).trans ?_
    rw [lr_add]; rfl
  · simp only [Exec.assignLoc, typeof, show access_mode tulong = .By_value .Mint64 from rfl]; exact hs2
  have h2 : Held m2 b 0 s := h1.only w2 fun i _ hs => hbp hs.1
  have W2 : Only (fun b' i => Span pb 0 8 b' i ∨ Span b 0 cap b' i) m m2 := (w1.mono fun _ _ h => .inr ⟨h.1, h.2.1, by have := h.2.2; omega⟩).trans (w2.mono fun _ _ h => .inl h)
  have hstep : step1 n p cap dos = k := hk.symm
  have post : ∀ {m' v}, v = .Vlong (lr (crlf dos s).length) → (crlf dos s).length ≤ cap → Wrote b 0 cap m2 m' → Held m' b 0 (crlf dos s) →
      (treadSpec T xb tx pb n p dos b cap).post [.Vptr xb (ofs 0), .Vptr pb (ofs 0), .Vlong (lr n), Val.of_bool dos, .Vptr b (ofs 0), .Vlong (lr cap)] m E0 v m' := by
    intro m' v hv hc w h
    simp only [treadSpec, hstep, ← hsd]
    exact ⟨trivial, W2.trans (w.mono fun _ _ h => .inr h), hv, hc, h, w.load hl2 (n := 8) rfl fun i _ hs => hbp hs.1.symm⟩
  -- a unix file
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_if (v := Val.of_bool (!dos)) (b := !dos) ?_ (by simp [typeof]) ?_
  · refine eval_un (eval_tmp g5.tail.tail.tail.tail.tail.head) ?_; cases dos <;> rfl
  cases dos
  case false =>
    refine wp_retl rfl (eval_tmp g5.tail.head) rfl ?_
    exact ⟨m2, free_empty _, post (by rw [show crlf false s = s from rfl, hs]) (by rw [show crlf false s = s from rfl, hs]; omega) (Only.refl _ _) h2⟩
  apply wp_skip
  -- a dos file
  have hcnt : s.count 10 ≤ s.length := List.count_le_length
  have hk2 : k ≤ cap / 2 := by rw [hk]; exact Nat.min_le_right _ _
  apply wp_seq
  refine wp_cnt (s := s) (L := L) (by rw [hs]; exact g5) hBL rfl rfl h2 (by omega) fun le3 g6 => ?_
  apply wp_seq
  have hlen := crlf_length s
  refine wp_spread (L := L) (cap := cap) g6 hBL (fun i hi => by simp only [List.mem_cons, List.not_mem_nil, or_false] at hi; rcases hi with rfl | rfl | rfl | rfl | rfl <;> rfl) h2 ((hr.keep w1).keep w2) (by omega) hcap fun le4 m4 g7 w4 h4 => ?_
  refine wp_retl (i := lr (crlf true s).length) rfl (eval_bin (eval_tmp g7.tail.head) (eval_tmp g7.head) ?_) rfl ⟨m4, free_empty _, post rfl (by omega) w4 h4⟩
  refine (rfl : _ = some (Common.Values.val.Vlong (Lib.Integers.Int64.add _ _))).trans ?_
  rw [lr_add, hlen]; rfl

#print axioms tread_ok

end Homeros.Reader
