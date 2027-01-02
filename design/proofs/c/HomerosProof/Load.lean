import HomerosProof.Watch
import HomerosProof.RSource

/-! # A file read whole: `file_read` and `file_load` of src/file/load.c

load.c is a unit of its own (`ge`); `O` is the system as file.c (`gf`) sees it. -/

namespace Homeros.Reader.Sv

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

variable {xi : ExternalCalls} {gf ge : genv} {f : function} {Q : Post} {e : env} {le : temp_env} {m m' m'' m₀ m₁ : mem}

/-- What one read answers: `r`, nothing at the end of the file; or -1. -/
def Got (O : Fs xi gf) (fd i o : Nat) (b : block) (p n : Nat) (t : trace) (v : val) (m' : mem) : Prop :=
  (∃ r : List UInt8, r.length ≤ n ∧ o + r.length < 2 ^ 63 ∧ v = .Vlong (lr r.length) ∧ O.acts t = [.rd i o r] ∧ Held m' b p r ∧ O.open_ m' fd = some (i, o + r.length)) ∨
  (v = .Vlong (lr (-1)) ∧ O.acts t = [.fail] ∧ ∃ o', O.open_ m' fd = some (i, o'))

/-- What it leaves as it was. -/
structure Rest (O : Fs xi gf) (fd : Nat) (b : block) (p n : Nat) (m m' : mem) : Prop where
  only : Only (fun b' i => SysW O.sig O.err b' i ∨ Span b p n b' i) m m'
  er : Er O.err m → Er O.err m'
  fds : ∀ g, g ≠ fd → O.open_ m' g = O.open_ m g

theorem Rest.trans {O : Fs xi gf} {fd p n : Nat} {b : block} (h : Rest O fd b p n m m') (h' : Rest O fd b p n m' m'') : Rest O fd b p n m m'' :=
  ⟨h.only.trans h'.only, h'.er ∘ h.er, fun g hg => (h'.fds g hg).trans (h.fds g hg)⟩

/-- The calls of load.c. -/
structure AskR (O : Fs xi gf) (ge : genv) : Prop where
  errno : Calls xi ge (idOf 44) [] (tptr tint) { pre := fun args _ => args = [], post := fun _ m tr v m' => tr = E0 ∧ m' = m ∧ v = .Vptr O.err (ofs 0) }
  /-- read, from where the descriptor is.  EINTR does not go on for ever. -/
  read : ∀ (fd i o : Nat) (b : block) (p n : Nat), Calls xi ge (idOf 52) [tint, tptr .Tvoid, tulong] tlong
    { pre := fun args m => args = [.Vint (ir fd), .Vptr b (ofs p), .Vlong (lr n)] ∧ Room m b p n ∧ 0 < n ∧ n ≤ 2 ^ 30 ∧ b ≠ O.sig ∧ b ≠ O.err ∧ O.open_ m fd = some (i, o)
      post := fun _ m t v m' => Rest O fd b p n m m' ∧ (Got O fd i o b p n t v m' ∧ (v = .Vlong (lr (-1)) → ∃ z, ErrAt O.err m' z ∧ Lib.Integers.Int.eq z (ir 4) = false) ∨
        (v = .Vlong (lr (-1)) ∧ ErrAt O.err m' (ir 4) ∧ O.acts t = [] ∧ O.open_ m' fd = some (i, o) ∧ O.left m' < O.left m)) }

/-- `file_read` -/
def rdSpec (O : Fs xi gf) (fd i o : Nat) (b : block) (p n : Nat) : FunSpec where
  pre args m := args = [.Vint (ir fd), .Vptr b (ofs p), .Vlong (lr n)] ∧ Room m b p n ∧ 0 < n ∧ n < 2 ^ 63 ∧ b ≠ O.sig ∧ b ≠ O.err ∧ O.open_ m fd = some (i, o)
  post _ m t v m' := Rest O fd b p n m m' ∧ Got O fd i o b p n t v m'

abbrev bigE : expr := .Ebinop .Oshl (ci 1 tuint) (ci 30 tint) tuint
abbrev eno44 (n : Nat) : statement := skip1 (.Scall (some (idOf n)) (.Evar (idOf 44) (tfun [] (tptr tint))) [])
kernel_rfl read_body : rl.body.file_read = .Ssequence (.Sloop (.Ssequence (.Ssequence
      (skip1 (.Sifthenelse (.Ebinop .Olt (tmp 67 tulong) bigE tint) (skip1 (.Sset (idOf 122) (.Ecast (tmp 67 tulong) tulong))) (skip1 (.Sset (idOf 122) (.Ecast bigE tulong)))))
      (.Scall (some (idOf 123)) (.Evar (idOf 52) (tfun [tint, tptr .Tvoid, tulong] tlong)) [tmp 65 tint, tmp 66 (tptr tschar), tmp 122 tulong]))
    (.Sset (idOf 68) (tmp 123 tlong)))
  (.Ssequence (skip1 (.Sifthenelse (.Ebinop .Olt (tmp 68 tlong) (ci 0 tint) tint)
      (.Ssequence (eno44 121) (.Sset (idOf 120) (.Ecast (.Ebinop .Oeq (enoE 121) (ci 4 tint) tint) tbool))) (.Sset (idOf 120) (ci 0 tint))))
    (.Sifthenelse (tmp 120 tint) .Sskip .Sbreak))) (skip1 (.Sreturn (some (.Ecast (tmp 68 tlong) tulong))))

theorem read_ok (O : Fs xi gf) (A : AskR O ge) (fd i o : Nat) (b : block) (p n : Nat) : Satisfies xi ge (.Internal rl.fn.file_read) (rdSpec O fd i o b p n) := by
  let le0 := PTree.set (idOf 67) (.Vlong (lr n)) (PTree.set (idOf 66) (.Vptr b (ofs p)) (PTree.set (idOf 65) (.Vint (ir fd)) (create_undef_temps rl.fn.file_read.fn_temps)))
  refine satisfies_internal (Entry := fun _ m₀ e le m => e = empty_env ∧ m = m₀ ∧ le = le0) ?_ ?_
  · rintro args m ⟨rfl, -⟩
    exact ⟨empty_env, le0, m, ⟨norepet_of_nodup (by decide), norepet_of_nodup (by decide), fun x y hx hy => (by decide : ∀ x ∈ _, ∀ y ∈ _, x ≠ y) x hx y hy, show alloc_variables ge empty_env m [] empty_env m from .nil _ _, rfl⟩, rfl, rfl, rfl⟩
  rintro args m₀ ⟨rfl, hR, h0, h63, hs, he, hop⟩
  rw [triple_iff_wp]
  rintro e le m₁ ⟨rfl, rfl, rfl⟩
  let B : List (ident × val) := [(idOf 65, .Vint (ir fd)), (idOf 66, .Vptr b (ofs p)), (idOf 67, .Vlong (lr n))]
  have g0 : Tmp le0 B := by
    intro x hx; simp only [B, List.mem_cons, List.not_mem_nil, or_false] at hx
    rcases hx with rfl | rfl | rfl <;> simp (config := {decide := true}) only [le0, temps_gso, temps_gss]
  have hn : ∀ k, PTree.get k empty_env = none := fun k => PTree.gempty _ _
  have ev0 : ∀ {le m}, Exec.evalExpr ge empty_env le m (ci 0 tint) = some (.Vint (ir 0)) := by intro le m; simp only [Exec.evalExpr]
  rw [rl.fn.file_read.fn_body_eq, read_body]
  apply wp_seq
  let I : Nat → trace → Assn := fun k t e' le' m => e' = empty_env ∧ k = O.left m ∧ O.acts t = [] ∧ Tmp le' B ∧ Rest O fd b p n m₁ m ∧ O.open_ m fd = some (i, o)
  let J : Nat → trace → Assn := fun k t e' le' m => e' = empty_env ∧ Rest O fd b p n m₁ m ∧ ∃ v, Tmp le' ((idOf 68, v) :: B) ∧ (Got O fd i o b p n t v m ∧ (v = .Vlong (lr (-1)) → ∃ z, ErrAt O.err m z ∧ Lib.Integers.Int.eq z (ir 4) = false) ∨
        (v = .Vlong (lr (-1)) ∧ ErrAt O.err m (ir 4) ∧ O.acts t = [] ∧ O.open_ m fd = some (i, o) ∧ O.left m < k))
  refine wp_loop (I := I) (J := J) ?_ ?_ (n := O.left m₁) ⟨rfl, rfl, O.nil, g0, ⟨Only.refl _ _, id, fun _ _ => rfl⟩, hop⟩
  · rintro k t e' le1 m ⟨rfl, rfl, ht, g1, hr, ho⟩
    obtain ⟨c, hc, hc0, hcn⟩ : ∃ c, c = min n (2 ^ 30) ∧ 0 < c ∧ c ≤ n := ⟨_, rfl, by omega, by omega⟩
    -- the size, 2^30 at most
    apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
    have big : Exec.evalExpr ge empty_env le1 m bigE = some (.Vint (ir (2 ^ 30 : Nat))) := by simp only [Exec.evalExpr]; rfl
    have cb : ∀ {m : mem}, sem_cast (.Vint (ir (2 ^ 30 : Nat))) tuint tulong m = some (.Vlong (lr (2 ^ 30 : Nat))) := fun {m} => (rfl : _ = some (Common.Values.val.Vlong (cast_int_long .Unsigned (ir (2 ^ 30 : Nat))))).trans (by rw [show cast_int_long .Unsigned (ir (2 ^ 30 : Nat)) = lr (2 ^ 30 : Nat) from by decide +kernel])
    refine wp_if (v := Val.of_bool (decide (n < 2 ^ 30))) (eval_bin (eval_tmp g1.tail.tail.head) big ((rfl : _ = some (Val.of_bool (Lib.Integers.Int64.ltu (lr n) (cast_int_long .Unsigned (ir (2 ^ 30 : Nat)))))).trans (by rw [show cast_int_long .Unsigned (ir (2 ^ 30 : Nat)) = lr (2 ^ 30 : Nat) from by decide +kernel, lr_ltu (by omega) (by omega)]))) (Exec.bool_of_bool _ _ _) ?_
    have next : ∀ {Q : Post}, (∀ t' v m', Rest O fd b p n m m' → (Got O fd i o b p n t' v m' ∧ (v = .Vlong (lr (-1)) → ∃ z, ErrAt O.err m' z ∧ Lib.Integers.Int.eq z (ir 4) = false) ∨
        (v = .Vlong (lr (-1)) ∧ ErrAt O.err m' (ir 4) ∧ O.acts t' = [] ∧ O.open_ m' fd = some (i, o) ∧ O.left m' < O.left m)) → Q.normal t' empty_env (PTree.set (idOf 123) v (PTree.set (idOf 122) (.Vlong (lr c)) le1)) m') →
        Wp xi ge rl.fn.file_read (.Scall (some (idOf 123)) (.Evar (idOf 52) (tfun [tint, tptr .Tvoid, tulong] tlong)) [tmp 65 tint, tmp 66 (tptr tschar), tmp 122 tulong]) Q empty_env (PTree.set (idOf 122) (.Vlong (lr c)) le1) m := by
      intro Q hq
      have g2 := g1.put (idOf 122) (.Vlong (lr c)) rfl
      refine wp_calls' (A.read fd i o b p c) (hn _) (argsC (eval_tmp g2.tail.head) rfl (argsC (eval_tmp g2.tail.tail.head) rfl (args1 (eval_tmp g2.head) rfl))) ⟨rfl, fun x hx => (hR.keep hr.only) x ⟨hx.1, by have := hx.2; omega⟩, hc0, by omega, hs, he, ho⟩ ?_
      rintro t' v m' ⟨hr', h⟩
      refine hq t' v m' ⟨hr'.only.mono fun _ _ q => q.imp id fun q => ⟨q.1, q.2.1, by have := q.2.2; omega⟩, hr'.er, hr'.fds⟩ (h.imp (fun h => ⟨h.1.imp (fun ⟨r, h1, h2⟩ => ⟨r, by omega, h2⟩) id, h.2⟩) id)
    have done : ∀ t' v m', Rest O fd b p n m m' → (Got O fd i o b p n t' v m' ∧ (v = .Vlong (lr (-1)) → ∃ z, ErrAt O.err m' z ∧ Lib.Integers.Int.eq z (ir 4) = false) ∨
        (v = .Vlong (lr (-1)) ∧ ErrAt O.err m' (ir 4) ∧ O.acts t' = [] ∧ O.open_ m' fd = some (i, o) ∧ O.left m' < O.left m)) → ∀ t'' : trace, O.acts t'' = O.acts t' → J (O.left m) t'' empty_env (PTree.set (idOf 68) v (PTree.set (idOf 123) v (PTree.set (idOf 122) (.Vlong (lr c)) le1))) m' := by
      intro t' v m' hr' h t'' ht''
      refine ⟨rfl, hr.trans hr', v, ((g1.set (idOf 122) _ rfl).set (idOf 123) v rfl).put (idOf 68) v rfl, ?_⟩
      unfold Got at h ⊢; rw [ht'']; exact h
    by_cases h : n < 2 ^ 30
    · rw [decide_eq_true h]; obtain rfl : c = n := by omega
      apply wp_seq; apply wp_skip
      refine wp_set (eval_cast (eval_tmp g1.tail.tail.head) rfl) (next fun t' v m' hr' h => wp_set (eval_tmp (temps_gss _ _ _)) (done t' v m' hr' h _ (by simp only [O.app, O.nil, ht, List.append_nil, List.nil_append])))
    · rw [decide_eq_false h]; obtain rfl : c = 2 ^ 30 := by omega
      apply wp_seq; apply wp_skip
      refine wp_set (eval_cast big cb) (next fun t' v m' hr' h => wp_set (eval_tmp (temps_gss _ _ _)) (done t' v m' hr' h _ (by simp only [O.app, O.nil, ht, List.append_nil, List.nil_append])))
  · rintro k t e' le1 m ⟨rfl, hr, v, g, h⟩
    apply wp_seq; apply wp_seq; apply wp_skip
    have leave : ∀ {le'} {t' : trace} {R : Post}, Got O fd i o b p n t v m → PTree.get (idOf 68) le' = some v → O.acts t' = O.acts t → (∀ t'' v m', (rdSpec O fd i o b p n).post [] m₁ (t' ++ t'') v m' → R.ret t'' v m') →
        Wp xi ge rl.fn.file_read (skip1 (.Sreturn (some (.Ecast (tmp 68 tlong) tulong)))) R empty_env le' m := by
      intro le' t' R h g ht hq
      apply wp_seq; apply wp_skip
      obtain ⟨w, rfl⟩ : ∃ w, v = .Vlong w := h.elim (fun ⟨r, _, _, h, _⟩ => ⟨_, h⟩) fun h => ⟨_, h.1⟩
      refine wp_return_some (eval_cast (eval_tmp g) rfl) rfl rfl (hq _ _ _ ⟨hr, ?_⟩)
      unfold Got at h ⊢; simp only [O.app, O.nil, ht, List.append_nil]; exact h
    have neg : ∀ {a : Int}, v = .Vlong (lr a) → -2 ^ 63 ≤ a → a < 2 ^ 63 → Exec.evalExpr ge empty_env le1 m (.Ebinop .Olt (tmp 68 tlong) (ci 0 tint) tint) = some (Val.of_bool (decide (a < 0))) := fun e h1 h2 =>
      eval_bin (eval_tmp (e ▸ g.head)) ev0 (lt0 h1 h2)
    have bad : v = .Vlong (lr (-1)) → ∀ {z} {R : Post}, ErrAt O.err m z → (∀ le', Tmp le' ((idOf 120, Val.of_bool (Lib.Integers.Int.eq z (ir 4))) :: (idOf 68, v) :: B) → R.normal E0 empty_env le' m) →
        Wp xi ge rl.fn.file_read (.Sifthenelse (.Ebinop .Olt (tmp 68 tlong) (ci 0 tint) tint) (.Ssequence (eno44 121) (.Sset (idOf 120) (.Ecast (.Ebinop .Oeq (enoE 121) (ci 4 tint) tint) tbool))) (.Sset (idOf 120) (ci 0 tint))) R empty_env le1 m := by
      intro hv z R hz hq
      refine wp_if (b := true) ((neg hv (by omega) (by omega)).trans (by rfl)) (by simp [typeof]) ?_
      apply wp_seq
      refine wp_calls A.errno (hn _) (vargs := []) rfl rfl ?_
      rintro t4 v4 m4 ⟨rfl, rfl, rfl⟩
      exact wp_set (eval_cast (eval_enoIs 4 (temps_gss _ _ _) hz) (of_boolT _)) (hq _ ((g.set (idOf 121) _ rfl).put (idOf 120) _ rfl))
    rcases h with ⟨h, hz⟩ | ⟨hv, hz, ha, ho, hl⟩
    · have off : ∀ {le'} {R : Post}, Tmp le' ((idOf 120, .Vint (ir 0)) :: (idOf 68, v) :: B) → R.brk E0 empty_env le' m → Wp xi ge rl.fn.file_read (.Sifthenelse (tmp 120 tint) .Sskip .Sbreak) R empty_env le' m := fun g hq =>
        wp_if (v := Val.of_bool false) (b := false) (eval_tmp g.head) (by simp [typeof]) (wp_break hq)
      rcases id h with ⟨r, h1, h2, hv, -⟩ | ⟨hv, -⟩
      · refine wp_if (v := Val.of_bool false) (b := false) ((neg hv (by omega) (by omega)).trans (by rw [decide_eq_false (by omega)])) (by simp [typeof]) ?_
        have g3 := g.put (idOf 120) (.Vint (ir 0)) rfl
        refine wp_set ev0 (off g3 (leave h g3.tail.head (by simp only [O.app, O.nil, List.append_nil]) fun _ _ _ h => h))
      · obtain ⟨z, hz, hz4⟩ := hz hv
        refine bad hv hz fun le' g3 => ?_
        rw [hz4] at g3
        exact off g3 (leave h g3.tail.head (by simp only [O.app, O.nil, List.append_nil]) fun _ _ _ h => h)
    · refine bad hv hz fun le' g3 => ?_
      rw [show Lib.Integers.Int.eq (ir 4) (ir 4) = true from by decide +kernel] at g3
      refine wp_if (v := Val.of_bool true) (b := true) (eval_tmp g3.head) (by simp [typeof]) (wp_skip ⟨_, hl, rfl, rfl, ?_, g3.tail.tail, hr, ho⟩)
      simp only [O.app, O.nil, ha, List.append_nil]


/-! ## `file_load` -/

theorem Thru.far {F F' : block → Prop} {W W' : block → Z → Prop} (h : Thru F W m m') (h' : Thru F' W' m' m'') (hF : ∀ b, Mem.valid_block m b → ¬ F b → ¬ F' b) (hW : ∀ b i, Mem.valid_block m b → W' b i → W b i) : Thru F W m m'' :=
  ⟨Mem.unchanged_on_trans _ _ _ _ h.rest (Mem.unchanged_on_implies _ _ _ _ h'.rest fun b i hp _ => ⟨h.valid hp.1, hF b hp.1 hp.2.1, fun q => hp.2.2 (hW b i hp.1 q)⟩),
   fun b i k p hv hf hp => h'.perm b i k p (h.valid hv) (hF b hv hf) (h.perm b i k p hv hf hp)⟩

/-- The blocks malloc gave: `Is m b n`, one of `n` bytes at `b`. -/
structure Heap (O : Fs xi gf) where
  Is : mem → block → Nat → Prop
  room : ∀ {m b n}, Is m b n → Room m b 0 n
  sys : ∀ {m b n}, Is m b n → b ≠ O.sig ∧ b ≠ O.err
  keep : ∀ {m m' b n F W}, Is m b n → Thru F W m m' → ¬ F b → (∀ i, W b i → Within 0 n i) → Is m' b n

abbrev nullP : val := .Vlong (lr (0 : Nat))
/-- What malloc, realloc and free leave as it was. -/
structure Mal (O : Fs xi gf) (F : block → Prop) (t : trace) (m m' : mem) : Prop where
  thru : Thru F (SysW O.sig O.err) m m'
  er : Er O.err m → Er O.err m'
  fds : O.open_ m' = O.open_ m
  acts : O.acts t = []

structure AskL (O : Fs xi gf) (H : Heap O) (ge : genv) : Prop extends AskR O ge where
  /-- no block has 2^63 bytes -/
  malloc : ∀ (n : Nat), Calls xi ge (idOf 45) [tulong] (tptr .Tvoid)
    { pre := fun args _ => args = [.Vlong (lr n)] ∧ 0 < n ∧ n < 2 ^ 64
      post := fun _ m t v m' => Mal O (fun _ => False) t m m' ∧ (v = nullP ∨ ∃ b, v = .Vptr b (ofs 0) ∧ n < 2 ^ 63 ∧ ¬ Mem.valid_block m b ∧ H.Is m' b n) }
  realloc : ∀ (b : block) (c n : Nat) (s : List UInt8), Calls xi ge (idOf 46) [tptr .Tvoid, tulong] (tptr .Tvoid)
    { pre := fun args m => args = [.Vptr b (ofs 0), .Vlong (lr n)] ∧ H.Is m b c ∧ Held m b 0 s ∧ s.length ≤ c ∧ c ≤ n ∧ 0 < n ∧ n < 2 ^ 64
      post := fun _ m t v m' => (v = nullP ∧ Mal O (fun _ => False) t m m' ∧ H.Is m' b c) ∨
        (Mal O (· = b) t m m' ∧ ∃ b', v = .Vptr b' (ofs 0) ∧ n < 2 ^ 63 ∧ (b' = b ∨ ¬ Mem.valid_block m b') ∧ H.Is m' b' n ∧ Held m' b' 0 s) }
  free : ∀ (b : block) (c : Nat), Calls xi ge (idOf 47) [tptr .Tvoid] .Tvoid
    { pre := fun args m => args = [.Vptr b (ofs 0)] ∧ H.Is m b c
      post := fun _ m t _ m' => Mal O (· = b) t m m' }
  memset : ∀ (b : block) (n : Nat), n < 2 ^ 63 → Calls xi ge (idOf 48) [tptr .Tvoid, tint, tulong] (tptr .Tvoid)
    { pre := fun args m => args = [.Vptr b (ofs 0), .Vint (ir 0), .Vlong (lr n)] ∧ Room m b 0 n
      post := fun _ m t _ m' => t = E0 ∧ Wrote b 0 n m m' ∧ Held m' b 0 (List.replicate n 0) }
  close : ∀ (fd : Nat), Calls xi ge (idOf 51) [tint] tint
    { pre := fun args m => args = [.Vint (ir fd)] ∧ ∃ x, O.open_ m fd = some x
      post := fun _ m t _ m' => Sy O m m' ∧ O.acts t = [] ∧ O.open_ m' fd = none ∧ ∀ g, g ≠ fd → O.open_ m' g = O.open_ m g }

/-- The bytes `s` were read from file `i`, from its start on. -/
inductive Rds (i : Nat) : List UInt8 → List Act → Prop
  | nil : Rds i [] []
  | snoc {s l r} : Rds i s l → r ≠ [] → Rds i (s ++ r) (l ++ [.rd i s.length r])

/-- A call that only looks. -/
def Looks : Act → Prop
  | .look .. | .fstat .. | .openf .. | .rd .. | .fail => True
  | _ => False

/-- Where `file_load` may write. -/
abbrev LoadW (O : Fs xi gf) (xb dp np : block) (b : block) (i : Z) : Prop := SysW O.sig O.err b i ∨ Span xb 0 40 b i ∨ Span dp 0 8 b i ∨ Span np 0 8 b i

abbrev ld8 (m : mem) (b : block) (v : val) : Prop := Mem.load .Mint64 m b (zOfInt (0 : Nat)) = some v

/-- `file_load`: there is no file; all its bytes, up to an end that a read saw, and the identity it had before the first of them; or -1. -/
def loadSpec (O : Fs xi gf) (H : Heap O) (pb : block) (p : FPath) (dp np xb : block) : FunSpec where
  pre args m := args = [.Vptr pb (ofs 0), .Vptr dp (ofs 0), .Vptr np (ofs 0), .Vptr xb (ofs 0)] ∧ Str m pb p ∧ (pb ≠ O.sig ∧ pb ≠ O.err) ∧ (Room m xb 0 40 ∧ Room m dp 0 8 ∧ Room m np 0 8) ∧
    (xb ≠ pb ∧ dp ≠ pb ∧ np ≠ pb ∧ dp ≠ xb ∧ np ≠ xb ∧ np ≠ dp) ∧ (xb ≠ O.sig ∧ xb ≠ O.err) ∧ (dp ≠ O.sig ∧ dp ≠ O.err) ∧ (np ≠ O.sig ∧ np ≠ O.err) ∧ Around O m
  post _ m t v m' := Calm O (LoadW O xb dp np) m m' ∧ (∀ a ∈ O.acts t, Looks a) ∧
    ((good v ∧ O.acts t = [.look p (some none)] ∧ IdAt m' xb none ∧ ld8 m' dp nullP ∧ ld8 m' np (.Vlong (lr (0 : Nat)))) ∨
     (good v ∧ ∃ i x s l b c, O.acts t = [.openf p (some i), .fstat i (some x)] ++ l ++ [.rd i s.length []] ∧ Rds i s l ∧ IdAt m' xb (some x) ∧ FidOk x ∧
        ld8 m' dp (.Vptr b (ofs 0)) ∧ ld8 m' np (.Vlong (lr s.length)) ∧ H.Is m' b c ∧ s.length < c ∧ Held m' b 0 s ∧ ¬ Mem.valid_block m b) ∨
     (bad v ∧ IdAt m' xb none ∧ ld8 m' dp nullP ∧ ld8 m' np (.Vlong (lr (0 : Nat)))))

abbrev cpT : type := tptr tschar
abbrev bP : expr := tmp 66 cpT
abbrev outS : statement := .Ssequence (skip1 (.Sassign (.Ederef (tmp 74 (tptr cpT)) cpT) bP)) (.Ssequence (skip1 (.Sassign (.Ederef (tmp 67 (tptr tulong)) tulong) (tmp 77 tulong))) (skip1 (.Sreturn (some (ci 0 tint)))))
abbrev failS : statement := skip1 (.Sifthenelse (.Eunop .Onotbool bP tint) (.Ssequence
    (skip1 (.Scall none (.Evar (idOf 48) (tfun [tptr .Tvoid, tint, tulong] (tptr .Tvoid))) [tmp 75 (tptr tFid), ci 0 tint, .Esizeof tFid tulong]))
    (skip1 (.Sreturn (some neg1)))) .Sskip)
abbrev freeB : statement := skip1 (.Scall none (.Evar (idOf 47) (tfun [tptr .Tvoid] .Tvoid)) [bP])
abbrev dropS : statement := .Ssequence (skip1 (.Sifthenelse bP (skip1 (.Sset (idOf 131) (.Ecast (tmp 78 tulong) tbool))) (.Sset (idOf 131) (ci 0 tint))))
  (.Sifthenelse (tmp 131 tint) (.Ssequence freeB (skip1 (.Sset (idOf 66) (.Ecast (ci 0 tint) (tptr .Tvoid))))) .Sskip)
abbrev close60 : statement := skip1 (.Scall none (.Evar (idOf 51) (tfun [tint] tint)) [tmp 65 tint])
abbrev testL : statement := .Ssequence (.Ssequence
    (skip1 (.Sifthenelse bP (.Ssequence (.Ssequence (.Ssequence
          (skip1 (.Scall (some (idOf 125)) (.Evar (idOf 69) (tfun [tint, cpT, tulong] tulong)) [tmp 65 tint, .Ebinop .Oadd bP (tmp 77 tulong) cpT, .Ebinop .Osub (tmp 76 tulong) (tmp 77 tulong) tulong]))
          (.Sset (idOf 126) (.Ecast (tmp 125 tulong) tulong))) (.Sset (idOf 78) (tmp 126 tulong)))
        (.Sset (idOf 124) (.Ecast (tmp 126 tulong) tbool))) (.Sset (idOf 124) (ci 0 tint))))
    (.Sifthenelse (tmp 124 tint) (skip1 (.Sset (idOf 127) (.Ecast (.Ebinop .One (tmp 78 tulong) (.Ecast neg1 tulong) tint) tbool))) (.Sset (idOf 127) (ci 0 tint))))
  (.Sifthenelse (tmp 127 tint) .Sskip .Sbreak)
abbrev moreS : statement := .Ssequence
  (.Ssequence (.Ssequence (.Ssequence (skip1 (.Sset (idOf 128) (.Ecast (.Ebinop .Omul (tmp 76 tulong) (ci 2 tint) tulong) tulong))) (.Sset (idOf 76) (tmp 128 tulong)))
      (.Scall (some (idOf 129)) (.Evar (idOf 46) (tfun [tptr .Tvoid, tulong] (tptr .Tvoid))) [bP, tmp 128 tulong]))
    (.Sset (idOf 79) (tmp 129 (tptr .Tvoid))))
  (.Ssequence (skip1 (.Sifthenelse (.Eunop .Onotbool (tmp 79 cpT) tint) freeB .Sskip)) (skip1 (.Sset (idOf 66) (tmp 79 cpT))))
abbrev growL : statement := .Ssequence (.Ssequence (skip1 (.Sset (idOf 130) (.Ecast (.Ebinop .Oadd (tmp 77 tulong) (tmp 78 tulong) tulong) tulong))) (.Sset (idOf 77) (tmp 130 tulong)))
  (.Sifthenelse (.Ebinop .Oeq (tmp 130 tulong) (tmp 76 tulong) tint) moreS .Sskip)
abbrev loopL : statement := .Sloop (.Ssequence testL growL) .Sskip
abbrev mallocL : statement := .Ssequence (skip1 (.Scall (some (idOf 123)) (.Evar (idOf 45) (tfun [tulong] (tptr .Tvoid))) [tmp 76 tulong])) (.Sset (idOf 66) (tmp 123 (tptr .Tvoid)))
abbrev noneL : statement := skip1 (.Sifthenelse (.Ebinop .Olt (tmp 65 tint) (ci 0 tint) tint) (.Ssequence (.Ssequence (eno44 121)
    (.Sifthenelse (.Ebinop .Oeq (enoE 121) (ci 2 tint) tint) (skip1 (.Sset (idOf 122) (.Ecast (ci 0 tint) tint))) (skip1 (.Sset (idOf 122) (.Ecast neg1 tint)))))
  (.Sreturn (some (tmp 122 tint)))) .Sskip)
abbrev openL : statement := .Ssequence (skip1 (.Scall (some (idOf 120)) (.Evar (idOf 64) (tfun [cpT, tptr tFid] tint)) [tmp 73 cpT, tmp 75 (tptr tFid)])) (.Sset (idOf 65) (tmp 120 tint))
kernel_rfl load_body : rl.body.file_load = .Ssequence (skip1 (.Sassign (.Ederef (tmp 74 (tptr cpT)) cpT) (.Ecast (ci 0 tint) (tptr .Tvoid)))) (.Ssequence (skip1 (.Sassign (.Ederef (tmp 67 (tptr tulong)) tulong) (ci 0 tint)))
  (.Ssequence openL (.Ssequence noneL
  (.Ssequence (skip1 (.Sset (idOf 76) (.Ebinop .Oadd (.Ecast (.Efield (.Ederef (tmp 75 (tptr tFid)) tFid) (idOf 5) tulong) tulong) (ci 1 tint) tulong)))
  (.Ssequence (skip1 (.Sset (idOf 77) (.Ecast (ci 0 tint) tulong)))
  (.Ssequence mallocL (.Ssequence loopL (.Ssequence dropS (.Ssequence close60 (.Ssequence failS outS))))))))))


theorem Tmp.sub {le : temp_env} {l l' : List (ident × val)} (h : Tmp le l) (hs : ∀ x ∈ l', x ∈ l) : Tmp le l' := fun x hx => h x (hs x hx)

theorem Thru.ld {F : block → Prop} {W : block → Z → Prop} {b : block} {c : memory_chunk} {o : Nat} {v : val} (h : Thru F W m m') (hv : Mem.valid_block m b) (hF : ¬ F b) (hW : ∀ i, ¬ W b i) (hl : Mem.load c m b (zOfInt (o : Nat)) = some v) : Mem.load c m' b (zOfInt (o : Nat)) = some v :=
  Mem.load_unchanged_on _ _ _ _ _ _ _ h.rest (fun i _ => ⟨hv, hF, hW i⟩) hl

/-- The places and what is known of them. -/
structure LC (O : Fs xi gf) (xb dp np : block) (m₀ : mem) : Prop where
  xs : xb ≠ O.sig ∧ xb ≠ O.err
  ds : dp ≠ O.sig ∧ dp ≠ O.err
  ns : np ≠ O.sig ∧ np ≠ O.err
  vx : Mem.valid_block m₀ xb
  vd : Mem.valid_block m₀ dp
  vn : Mem.valid_block m₀ np
  dx : dp ≠ xb
  nx : np ≠ xb
  nd : np ≠ dp
  ar : Around O m₀

/-- Between two statements, once the file is open. -/
structure Ld (O : Fs xi gf) (xb dp np : block) (m₀ : mem) (z : Option Fid) (m : mem) : Prop where
  th : Thru (fun _ => False) (LoadW O xb dp np) m₀ m
  er : Er O.err m
  fds : ∀ g, O.open_ m₀ g ≠ none → O.open_ m g = O.open_ m₀ g
  id : IdAt m xb z
  d : ld8 m dp nullP
  n : ld8 m np (.Vlong (lr (0 : Nat)))

section
variable {O : Fs xi gf} {H : Heap O} {xb dp np : block} {z : Option Fid} {fd i : Nat}

/-- What leaves alone all that the caller had, but the system's. -/
theorem Ld.step (C : LC O xb dp np m₀) (h : Ld O xb dp np m₀ z m) {F : block → Prop} {W : block → Z → Prop} (t : Thru F W m m') (hF : ∀ b, F b → ¬ Mem.valid_block m₀ b) (hW : ∀ b i, W b i → SysW O.sig O.err b i ∨ ¬ Mem.valid_block m₀ b)
    (he : Er O.err m → Er O.err m') (ho : ∀ g, O.open_ m₀ g ≠ none → O.open_ m' g = O.open_ m g) : Ld O xb dp np m₀ z m' := by
  have k : ∀ {b c o v}, Mem.valid_block m₀ b → b ≠ O.sig ∧ b ≠ O.err → Mem.load c m b (zOfInt (o : Nat)) = some v → Mem.load c m' b (zOfInt (o : Nat)) = some v := fun hv hs hl =>
    Thru.ld t (h.th.valid hv) (fun q => hF _ q hv) (fun i q => (hW _ i q).elim (fun q => q.elim hs.1 hs.2) (· hv)) hl
  refine ⟨Thru.far h.th t (fun b hv _ q => hF b q hv) fun b i hv q => (hW b i q).elim .inl fun q => absurd hv q, he h.er, fun g hg => (ho g hg).trans (h.fds g hg), ?_, k C.vd C.ds h.d, k C.vn C.ns h.n⟩
  have hi := h.id
  cases z with
  | none => exact k C.vx C.xs hi
  | some x => exact ⟨k C.vx C.xs hi.1, k C.vx C.xs hi.2.1, k C.vx C.xs hi.2.2.1, k C.vx C.xs hi.2.2.2.1, k C.vx C.xs hi.2.2.2.2⟩

theorem Ld.mal (C : LC O xb dp np m₀) (h : Ld O xb dp np m₀ z m) {F : block → Prop} {t : trace} (t' : Mal O F t m m') (hF : ∀ b, F b → ¬ Mem.valid_block m₀ b) : Ld O xb dp np m₀ z m' :=
  h.step C t'.thru hF (fun _ _ => .inl) t'.er fun g _ => by rw [t'.fds]

theorem weak_room {b : block} {c : Nat} (h : Room m b 0 c) (hc : 0 < c) : Mem.weak_valid_pointer m b (Ptrofs.unsigned (ofs 0)) = true := by
  have := h (Ptrofs.unsigned (ofs 0)) (by constructor <;> show _ <;> first | exact Int.le_refl _ | (show (0 : Int) < _; omega))
  exact Mem.valid_pointer_implies _ _ _ ((Mem.valid_pointer_nonempty_perm _ _ _).2 (Mem.perm_implies _ _ _ _ _ _ this (by constructor)))

/-- `b`, with the bytes read so far, or no memory. -/
def Buf (O : Fs xi gf) (H : Heap O) (m₀ : mem) (fd i : Nat) (s : List UInt8) (c : Nat) (v : val) (m : mem) : Prop :=
  (∃ o, O.open_ m fd = some (i, o)) ∧ (v = nullP ∨
  ∃ b, v = .Vptr b (ofs 0) ∧ s.length < c ∧ c < 2 ^ 63 ∧ H.Is m b c ∧ Held m b 0 s ∧ ¬ Mem.valid_block m₀ b)

theorem wp_ifB {s1 s2 : statement} {s : List UInt8} {c : Nat} {v : val} {t : type} {x : Nat} (g : PTree.get (idOf x) le = some v) (h : Buf O H m₀ fd i s c v m) (h1 : v ≠ nullP → Wp xi ge f s1 Q e le m) (h2 : v = nullP → Wp xi ge f s2 Q e le m) :
    Wp xi ge f (.Sifthenelse (tmp x (tptr t)) s1 s2) Q e le m := by
  rcases h.2 with rfl | ⟨b, rfl, hc, -, hI, -⟩
  · exact wp_if (b := false) (eval_tmp g) rfl (h2 rfl)
  · refine wp_if (b := true) (eval_tmp g) ?_ (h1 nofun)
    show (if Mem.weak_valid_pointer m b (Ptrofs.unsigned (ofs 0)) = true then _ else _) = _
    rw [ite_eq_left (weak_room (H.room hI) (by omega))]

theorem wp_ifN {s1 s2 : statement} {s : List UInt8} {c : Nat} {v : val} {t : type} {x : Nat} (g : PTree.get (idOf x) le = some v) (h : Buf O H m₀ fd i s c v m) (h1 : v ≠ nullP → Wp xi ge f s2 Q e le m) (h2 : v = nullP → Wp xi ge f s1 Q e le m) :
    Wp xi ge f (.Sifthenelse (.Eunop .Onotbool (tmp x (tptr t)) tint) s1 s2) Q e le m := by
  rcases h.2 with rfl | ⟨b, rfl, hc, -, hI, -⟩
  · exact wp_if (v := Val.of_bool true) (b := true) (eval_un (eval_tmp g) rfl) (Exec.bool_of_bool _ _ _) (h2 rfl)
  · refine wp_if (v := Val.of_bool false) (b := false) (eval_un (eval_tmp g) ?_) (Exec.bool_of_bool _ _ _) (h1 nofun)
    show (Option.map _ (if Mem.weak_valid_pointer m b (Ptrofs.unsigned (ofs 0)) = true then _ else _)) = _
    rw [ite_eq_left (weak_room (H.room hI) (by omega))]; rfl

/-! ### The loop -/

theorem castB (x : Lib.Integers.int64) : sem_cast (.Vlong x) tulong tbool m = some (Val.of_bool (!Lib.Integers.Int64.eq x (lr (0 : Nat)))) := by
  show some (Common.Values.val.Vint (if Lib.Integers.Int64.eq x Lib.Integers.Int64.zero then _ else _)) = _
  rw [show lr (0 : Nat) = Lib.Integers.Int64.zero from rfl]
  cases Lib.Integers.Int64.eq x Lib.Integers.Int64.zero <;> rfl

theorem ne1 (a : Nat) (ha : a < 2 ^ 63) : sem_binary_operation ge.genv_cenv .One (.Vlong (lr a)) tulong (.Vlong (lr (-1))) tulong m = some (Val.of_bool true) := by
  refine (rfl : _ = some (Val.of_bool (!Lib.Integers.Int64.eq (lr a) (lr (-1))))).trans ?_
  rw [show lr (-1) = lr (2 ^ 64 - 1 : Nat) from by decide +kernel, lr_eq (by omega) (by omega), decide_eq_false (by omega)]; rfl

/-- What no variable of the loop holds. -/
abbrev LB (fd : Nat) (dp np xb : block) : List (ident × val) := [(idOf 65, .Vint (ir fd)), (idOf 74, .Vptr dp (ofs 0)), (idOf 67, .Vptr np (ofs 0)), (idOf 75, .Vptr xb (ofs 0))]

/-- Before the loop's test: `s` was read. -/
structure Lt (O : Fs xi gf) (H : Heap O) (xb dp np : block) (m₀ : mem) (z : Option Fid) (fd i : Nat) (s : List UInt8) (l : List Act) (c : Nat) (v : val) (le : temp_env) (m : mem) : Prop where
  ld : Ld O xb dp np m₀ z m
  rds : Rds i s l
  lt : s.length < 2 ^ 63
  g : Tmp le ((idOf 66, v) :: (idOf 77, .Vlong (lr s.length)) :: (idOf 76, .Vlong (lr c)) :: LB fd dp np xb)
  buf : Buf O H m₀ fd i s c v m

/-- After the loop. -/
def Lend (O : Fs xi gf) (H : Heap O) (xb dp np : block) (m₀ : mem) (z : Option Fid) (fd i : Nat) (t : trace) (e : env) (le : temp_env) (m : mem) : Prop :=
  e = empty_env ∧ ∃ s l c v, Lt O H xb dp np m₀ z fd i s l c v le m ∧ (∀ a ∈ O.acts t, Looks a) ∧
    (v ≠ nullP → ∃ w, PTree.get (idOf 78) le = some (.Vlong w) ∧ ((w = lr (0 : Nat) ∧ O.acts t = l ++ [.rd i s.length []]) ∨ w = lr (-1)))

theorem Rds.looks {i : Nat} {s : List UInt8} {l : List Act} (h : Rds i s l) : ∀ a ∈ l, Looks a := by
  induction h with
  | nil => nofun
  | snoc _ _ ih => intro a ha; rcases List.mem_append.1 ha with h | h; exact ih a h; cases List.mem_singleton.1 h; trivial

def rdFn (O : Fs xi gf) (ge : genv) : Prop := ∀ fd i o b p n, Calls xi ge (idOf 69) [tint, cpT, tulong] tulong (rdSpec O fd i o b p n)

theorem wp_testL (C : LC O xb dp np m₀) (hr : rdFn O ge) {s : List UInt8} {l : List Act} {c : Nat} {v : val} {t : trace} {fn : function} {Q : Post} (h : Lt O H xb dp np m₀ z fd i s l c v le m) (ht : O.acts t = l) (ho : v ≠ nullP → O.open_ m fd = some (i, s.length)) (hfd : O.open_ m₀ fd = none)
    (hb : ∀ t' le' m', Lend O H xb dp np m₀ z fd i (t ++ t') empty_env le' m' → Q.brk t' empty_env le' m')
    (hq : ∀ t' b r le' m', r ≠ [] → s.length + r.length < 2 ^ 63 → s.length + r.length ≤ c → c < 2 ^ 63 → Ld O xb dp np m₀ z m' → O.acts t' = [.rd i s.length r] → Tmp le' ((idOf 78, .Vlong (lr r.length)) :: (idOf 66, .Vptr b (ofs 0)) :: (idOf 77, .Vlong (lr s.length)) :: (idOf 76, .Vlong (lr c)) :: LB fd dp np xb) →
      H.Is m' b c → Held m' b 0 (s ++ r) → ¬ Mem.valid_block m₀ b → O.open_ m' fd = some (i, s.length + r.length) → Q.normal t' empty_env le' m') :
    Wp xi ge fn testL Q empty_env le m := by
  have hn : ∀ k, PTree.get k (empty_env : env) = none := fun k => PTree.gempty _ _
  have ev0 : ∀ {le m}, Exec.evalExpr ge empty_env le m (ci 0 tint) = some (.Vint (ir 0)) := by intro le m; simp only [Exec.evalExpr]
  -- `109` false: out
  have off : ∀ {le'} {m' : mem} {R : Post}, R.brk E0 empty_env (PTree.set (idOf 127) (.Vint (ir 0)) le') m' → Wp xi ge fn (.Sifthenelse (tmp 127 tint) .Sskip .Sbreak) R empty_env (PTree.set (idOf 127) (.Vint (ir 0)) le') m' := fun hq =>
    wp_if (v := Val.of_bool false) (b := false) (eval_tmp (temps_gss _ _ _)) (by simp [typeof]) (wp_break hq)
  apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_ifB h.g.head h.buf (fun hv => ?_) fun hv => ?_
  case refine_2 =>
    refine wp_set ev0 (wp_if (v := Val.of_bool false) (b := false) (eval_tmp (temps_gss _ _ _)) (by simp [typeof]) (wp_set ev0 (off (hb _ _ _ ⟨rfl, s, l, c, v, ⟨h.ld, h.rds, h.lt, (h.g.set _ _ rfl).set _ _ rfl, h.buf⟩, ?_, fun q => absurd hv q⟩))))
    intro a ha; simp only [O.app, O.nil, ht, List.append_nil] at ha; exact h.rds.looks a ha
  obtain rfl | ⟨b, rfl, hc, hc63, hI, hH, hv0⟩ := h.buf.2
  · exact absurd rfl hv
  have g := h.g; have ho := ho hv
  apply wp_seq; apply wp_seq; apply wp_seq
  have hbs := H.sys hI
  refine wp_calls (hr fd i s.length b (0 + s.length) (c - s.length)) (hn _) (argsC (eval_tmp g.tail.tail.tail.head) rfl (argsC (eval_bin (eval_tmp g.head) (eval_tmp g.tail.head) addc) rfl (args1 (w := .Vlong (lr (c - s.length : Nat))) (eval_bin (eval_tmp g.tail.tail.head) (eval_tmp g.tail.head) rfl) ?_)))
    ⟨rfl, fun x hx => H.room hI x ⟨by have := hx.1; omega, by have := hx.2; omega⟩, by omega, by omega, hbs.1, hbs.2, ho⟩ ?_
  · show some (Common.Values.val.Vlong (Lib.Integers.Int64.sub (lr c) (lr s.length))) = _
    rw [lr_sub, show ((c : Int) - (s.length : Nat)) = ((c - s.length : Nat) : Int) by omega]
  rintro t1 v1 m1 ⟨hR, hG⟩
  have L1 : Ld O xb dp np m₀ z m1 := h.ld.step C (Only.thru hR.only) (fun _ q => q.elim) (fun b' i' q => q.imp id fun q => by rw [q.1]; exact hv0) hR.er fun g hg => hR.fds g fun q => hg (q ▸ hfd)
  have I1 : H.Is m1 b c := H.keep hI (Only.thru hR.only) id fun x q => q.elim (fun q => (q.elim hbs.1 hbs.2).elim) fun q => ⟨by have := q.2.1; omega, by have := q.2.2; omega⟩
  have H1 : Held m1 b 0 s := hH.only hR.only fun x hx q => q.elim (fun q => q.elim hbs.1 hbs.2) fun q => by have := q.2.1; have := hx.2; omega
  obtain ⟨w, hw⟩ : ∃ w, v1 = .Vlong w := hG.elim (fun ⟨r, _, _, h, _⟩ => ⟨_, h⟩) fun h => ⟨_, h.1⟩
  subst hw
  refine wp_set (v := .Vlong w) (eval_cast (eval_tmp (temps_gss _ _ _)) rfl) (wp_set (eval_tmp (temps_gss _ _ _)) (wp_set (v := Val.of_bool (!Lib.Integers.Int64.eq w (lr (0 : Nat)))) (eval_cast (eval_tmp ((temps_gso _ _ (by decide)).trans (temps_gss _ _ _))) (castB w)) ?_))
  have g2 := (((g.set (idOf 125) (.Vlong w) rfl).set (idOf 126) (.Vlong w) rfl).put (idOf 78) (.Vlong w) rfl).put (idOf 124) (Val.of_bool (!Lib.Integers.Int64.eq w (lr (0 : Nat)))) rfl
  show Wp xi ge fn _ _ empty_env (PTree.set (idOf 124) _ (PTree.set (idOf 78) (.Vlong w) (PTree.set (idOf 126) (.Vlong w) (PTree.set (idOf 125) (.Vlong w) le)))) m1
  revert g2; generalize PTree.set (idOf 124) (Val.of_bool (!Lib.Integers.Int64.eq w (lr (0 : Nat)))) (PTree.set (idOf 78) (.Vlong w) (PTree.set (idOf 126) (.Vlong w) (PTree.set (idOf 125) (.Vlong w) le))) = le2; intro g2
  have cT : ∀ {m : mem}, Exec.evalExpr ge empty_env le2 m (.Ecast neg1 tulong) = some (.Vlong (lr (-1))) := by intro m; simp only [Exec.evalExpr]; rfl
  rcases hG with ⟨r, hr1, hr2, hw, a1, h1, o1⟩ | ⟨hw, a1, o', o1⟩
  · obtain rfl : w = lr r.length := by injection hw
    have e0 : Lib.Integers.Int64.eq (lr r.length) (lr (0 : Nat)) = decide (r.length = 0) := lr_eq (by omega) (by omega)
    rw [e0] at g2
    by_cases hr0 : r.length = 0
    · rw [decide_eq_true hr0] at g2
      obtain rfl : r = [] := List.length_eq_zero_iff.1 hr0
      refine wp_if (v := Val.of_bool false) (b := false) (eval_tmp g2.head) (by simp [typeof]) (wp_set ev0 (off (hb _ _ _ ⟨rfl, s, l, c, _, ⟨L1, h.rds, h.lt, g2.tail.tail.set _ _ rfl, ⟨⟨_, o1⟩, .inr ⟨b, rfl, hc, hc63, I1, H1, hv0⟩⟩⟩, ?_, fun _ => ⟨_, (temps_gso _ _ (by decide)).trans g2.tail.head, .inl ⟨rfl, ?_⟩⟩⟩)))
      · intro a ha; simp only [O.app, O.nil, ht, a1, List.append_nil, List.nil_append] at ha
        rcases List.mem_append.1 ha with h' | h'; exact h.rds.looks a h'; cases List.mem_singleton.1 h'; trivial
      · simp only [O.app, O.nil, ht, a1, List.append_nil, List.nil_append]
    · rw [decide_eq_false hr0] at g2
      refine wp_if (v := Val.of_bool true) (b := true) (eval_tmp g2.head) (by simp [typeof]) ?_
      apply wp_seq; apply wp_skip
      refine wp_set (v := Val.of_bool true) (eval_cast (eval_bin (eval_tmp g2.tail.head) cT (ne1 _ (by omega))) (of_boolT _)) ?_
      refine wp_if (v := Val.of_bool true) (b := true) (eval_tmp (temps_gss _ _ _)) (by simp [typeof]) (wp_skip (hq _ b r _ _ (fun q => hr0 (by rw [q]; rfl)) (by omega) (by omega) hc63 L1 ?_ (g2.tail.set _ _ rfl) I1 ?_ hv0 o1))
      · simp only [O.app, O.nil, a1, List.append_nil, List.nil_append]
      · rw [Nat.zero_add] at h1; exact Held.append H1 (by rw [Nat.zero_add]; exact h1)
  · obtain rfl : w = lr (-1) := by injection hw
    rw [show Lib.Integers.Int64.eq (lr (-1)) (lr (0 : Nat)) = false from by decide +kernel] at g2
    refine wp_if (v := Val.of_bool true) (b := true) (eval_tmp g2.head) (by simp [typeof]) ?_
    apply wp_seq; apply wp_skip
    refine wp_set (v := Val.of_bool false) (eval_cast (eval_bin (v := .Vlong (lr (-1))) (eval_tmp g2.tail.head) cT (w := .Vlong (lr (-1))) ((rfl : _ = some (Val.of_bool (!Lib.Integers.Int64.eq (lr (-1)) (lr (-1))))).trans (by rw [show Lib.Integers.Int64.eq (lr (-1)) (lr (-1)) = true from by decide +kernel]; rfl))) (of_boolT _)) ?_
    refine off (hb _ _ _ ⟨rfl, s, l, c, _, ⟨L1, h.rds, h.lt, g2.tail.tail.set _ _ rfl, ⟨⟨_, o1⟩, .inr ⟨b, rfl, hc, hc63, I1, H1, hv0⟩⟩⟩, ?_, fun _ => ⟨_, (temps_gso _ _ (by decide)).trans g2.tail.head, .inr rfl⟩⟩)
    · intro a ha; simp only [O.app, O.nil, ht, a1, List.append_nil, List.nil_append] at ha
      rcases List.mem_append.1 ha with h' | h'; exact h.rds.looks a h'; cases List.mem_singleton.1 h'; trivial

theorem dbl {c : Nat} (h : c < 2 ^ 63) : sem_binary_operation ge.genv_cenv .Omul (.Vlong (lr c)) tulong (.Vint (ir 2)) tint m = some (.Vlong (lr (c * 2 : Nat))) := by
  refine (rfl : _ = some (Common.Values.val.Vlong (Lib.Integers.Int64.mul (lr c) (lr (2 : Nat))))).trans ?_
  congr 2; apply bv64_inj.1; apply BitVec.eq_of_toNat_eq
  rw [bv64_mul, BitVec.toNat_mul, lr_nat _ (by omega), lr_nat _ (by omega), lr_nat _ (by omega)]; omega

/-- The same variables, in another order. -/
macro "reord" : tactic => `(tactic| (intro x hx; simp only [List.mem_cons] at hx ⊢; grind))

theorem wp_growL (C : LC O xb dp np m₀) (A : AskL O H ge) {s r : List UInt8} {l' : List Act} {c : Nat} {b : block} {fn : function} {Q : Post} (hc : s.length + r.length ≤ c) (hc63 : c < 2 ^ 63) (hr0 : r ≠ []) (hl : Rds i (s ++ r) l')
    (L1 : Ld O xb dp np m₀ z m) (g : Tmp le ((idOf 78, .Vlong (lr r.length)) :: (idOf 66, .Vptr b (ofs 0)) :: (idOf 77, .Vlong (lr s.length)) :: (idOf 76, .Vlong (lr c)) :: LB fd dp np xb))
    (I1 : H.Is m b c) (H1 : Held m b 0 (s ++ r)) (hv0 : ¬ Mem.valid_block m₀ b) (ho : O.open_ m fd = some (i, s.length + r.length))
    (hq : ∀ t' c' v le' m', O.acts t' = [] → Lt O H xb dp np m₀ z fd i (s ++ r) l' c' v le' m' → O.open_ m' fd = some (i, (s ++ r).length) → Q.normal t' empty_env le' m') : Wp xi ge fn growL Q empty_env le m := by
  have hn : ∀ k, PTree.get k (empty_env : env) = none := fun k => PTree.gempty _ _
  have hlen : (s ++ r).length = s.length + r.length := List.length_append
  have ho' : O.open_ m fd = some (i, (s ++ r).length) := by rw [hlen]; exact ho
  apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_set (v := .Vlong (lr (s ++ r).length)) (eval_cast (v := .Vlong (lr (s ++ r).length)) (eval_bin (eval_tmp g.tail.tail.head) (eval_tmp g.head) ?_) rfl) (wp_set (eval_tmp (temps_gss _ _ _)) ?_)
  · refine (rfl : _ = some (Common.Values.val.Vlong (Lib.Integers.Int64.add _ _))).trans ?_
    rw [lr_add, hlen]; rfl
  have g1 : Tmp le ((idOf 66, .Vptr b (ofs 0)) :: (idOf 76, .Vlong (lr c)) :: LB fd dp np xb) := Tmp.sub g (by reord)
  have g2 := (g1.put (idOf 130) (.Vlong (lr (s ++ r).length)) rfl).put (idOf 77) (.Vlong (lr (s ++ r).length)) rfl
  revert g2; generalize PTree.set (idOf 77) (Common.Values.val.Vlong (lr (s ++ r).length)) (PTree.set (idOf 130) (.Vlong (lr (s ++ r).length)) le) = le2; intro g2
  refine wp_if (v := Val.of_bool (decide ((s ++ r).length = c))) (eval_bin (eval_tmp g2.tail.head) (eval_tmp g2.tail.tail.tail.head) ((rfl : _ = some (Val.of_bool (Lib.Integers.Int64.eq (lr (s ++ r).length) (lr c)))).trans (by rw [lr_eq (by omega) (by omega)]))) (Exec.bool_of_bool _ _ _) ?_
  by_cases h : (s ++ r).length = c
  case neg =>
    rw [decide_eq_false h]
    exact wp_skip (hq _ c _ _ _ O.nil ⟨L1, hl, by omega, Tmp.sub g2 (by reord), ⟨_, ho'⟩, .inr ⟨b, rfl, by omega, hc63, I1, H1, hv0⟩⟩ ho')
  rw [decide_eq_true h]
  have hr1 : 0 < r.length := List.length_pos_iff.2 hr0
  -- twice the room
  apply wp_seq; apply wp_seq; apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_set (v := .Vlong (lr (c * 2 : Nat))) (eval_cast (eval_bin (eval_tmp g2.tail.tail.tail.head) (w := .Vint (ir 2)) (by simp only [Exec.evalExpr]) (dbl hc63)) rfl) (wp_set (eval_tmp (temps_gss _ _ _)) ?_)
  have g3 : Tmp le2 ((idOf 66, .Vptr b (ofs 0)) :: (idOf 77, .Vlong (lr (s ++ r).length)) :: LB fd dp np xb) := Tmp.sub g2 (by reord)
  have g4 := (g3.put (idOf 128) (.Vlong (lr (c * 2 : Nat))) rfl).put (idOf 76) (.Vlong (lr (c * 2 : Nat))) rfl
  revert g4; generalize PTree.set (idOf 76) (Common.Values.val.Vlong (lr (c * 2 : Nat))) (PTree.set (idOf 128) (.Vlong (lr (c * 2 : Nat))) le2) = le3; intro g4
  refine wp_calls' (A.realloc b c (c * 2) (s ++ r)) (hn _) (argsC (eval_tmp g4.tail.tail.head) rfl (args1 (eval_tmp g4.tail.head) rfl)) ⟨rfl, I1, H1, by omega, by omega, by omega, by omega⟩ ?_
  rintro t1 v m1 h1
  refine wp_set (eval_tmp (temps_gss _ _ _)) ?_
  have g5 := (g4.set (idOf 129) v rfl).put (idOf 79) v rfl
  show Wp xi ge fn _ _ empty_env (PTree.set (idOf 79) v (PTree.set (idOf 129) v le3)) m1
  revert g5; generalize PTree.set (idOf 79) v (PTree.set (idOf 129) v le3) = le4; intro g5
  have g6 : Tmp le4 ((idOf 79, v) :: (idOf 77, .Vlong (lr (s ++ r).length)) :: (idOf 76, .Vlong (lr (c * 2 : Nat))) :: LB fd dp np xb) := Tmp.sub g5 (by reord)
  apply wp_seq; apply wp_seq; apply wp_skip
  have g7 : Tmp (PTree.set (idOf 66) v le4) ((idOf 66, v) :: (idOf 77, .Vlong (lr (s ++ r).length)) :: (idOf 76, .Vlong (lr (c * 2 : Nat))) :: LB fd dp np xb) := g6.tail.put (idOf 66) v rfl
  rcases h1 with ⟨rfl, M1, I2⟩ | ⟨M1, b', rfl, hc2, hb, I2, H2⟩
  · have B : Buf O H m₀ fd i (s ++ r) (c * 2) nullP m1 := ⟨⟨_, by rw [M1.fds]; exact ho'⟩, .inl rfl⟩
    refine wp_ifN g6.head B (fun q => absurd rfl q) fun _ => ?_
    refine wp_calls (A.free b c) (hn _) (args1 (eval_tmp g5.tail.tail.tail.head) rfl) ⟨rfl, I2⟩ ?_
    rintro t2 v2 m2 M2
    apply wp_seq; apply wp_skip
    refine wp_set (eval_tmp g6.head) (hq _ _ _ _ _ (by simp only [O.app, O.nil, M1.acts, M2.acts, List.append_nil]) ⟨(L1.mal C M1 fun _ q => q.elim).mal C M2 fun _ q => q ▸ hv0, hl, by omega, g7, ⟨_, by rw [M2.fds, M1.fds]; exact ho'⟩, .inl rfl⟩ (by rw [M2.fds, M1.fds]; exact ho'))
  · have hv1 : ¬ Mem.valid_block m₀ b' := hb.elim (fun q => q ▸ hv0) fun q h => q (L1.th.valid h)
    have B : Buf O H m₀ fd i (s ++ r) (c * 2) (.Vptr b' (ofs 0)) m1 := ⟨⟨_, by rw [M1.fds]; exact ho'⟩, .inr ⟨b', rfl, by omega, hc2, I2, H2, hv1⟩⟩
    refine wp_ifN g6.head B (fun _ => ?_) nofun
    apply wp_skip; apply wp_seq; apply wp_skip
    exact wp_set (eval_tmp g6.head) (hq _ _ _ _ _ (by simp only [O.app, O.nil, M1.acts, List.append_nil]) ⟨L1.mal C M1 fun _ q => q ▸ hv0, hl, by omega, g7, B⟩ (by rw [M1.fds]; exact ho'))

theorem wp_loopL (C : LC O xb dp np m₀) (A : AskL O H ge) (hr : rdFn O ge) {c : Nat} {v : val} {fn : function} {Q : Post} (h : Lt O H xb dp np m₀ z fd i [] [] c v le m) (ho : v ≠ nullP → O.open_ m fd = some (i, 0)) (hfd : O.open_ m₀ fd = none)
    (hq : ∀ t le' m', Lend O H xb dp np m₀ z fd i t empty_env le' m' → Q.normal t empty_env le' m') : Wp xi ge fn loopL Q empty_env le m := by
  let I : Nat → trace → Assn := fun k t e' le' m => e' = empty_env ∧ ∃ s l c v, k = 2 ^ 63 - s.length ∧ O.acts t = l ∧ (v ≠ nullP → O.open_ m fd = some (i, s.length)) ∧ Lt O H xb dp np m₀ z fd i s l c v le' m
  refine wp_loop (I := I) (J := fun n t e' le' m' => ∃ n' < n, I n' t e' le' m') ?_ ?_ (n := 2 ^ 63 - 0) ⟨rfl, [], [], c, v, rfl, O.nil, ho, h⟩
  case refine_2 =>
    rintro k t e' le' m' ⟨n', hn, h⟩
    exact wp_skip ⟨n', hn, by rw [append_E0]; exact h⟩
  rintro k t e' le1 m1 ⟨rfl, s, l, c, v, rfl, ht, ho, h⟩
  apply wp_seq
  refine wp_testL C hr h ht ho hfd (fun t' le' m' h => hq _ _ _ h) fun t' b r le' m' hr0 h1 h2 h3 L1 a1 g I1 H1 hv0 o1 => ?_
  have hlen : (s ++ r).length = s.length + r.length := List.length_append
  have := List.length_pos_iff.2 hr0
  refine wp_growL C A h2 h3 hr0 (h.rds.snoc hr0) L1 g I1 H1 hv0 o1 fun t'' c' v' le'' m'' a2 h' o2 => ⟨2 ^ 63 - (s ++ r).length, by omega, rfl, s ++ r, _, c', v', rfl, ?_, fun _ => o2, h'⟩
  simp only [O.app, ht, a1, a2, List.append_nil]

/-- `*x = a;`, of 8 bytes. -/
theorem wp_put8 {ty : type} {a : expr} {k : Nat} {b : block} {v w : val} (g : PTree.get (idOf k) le = some (.Vptr b (ofs 0))) (hc : access_mode ty = .By_value .Mint64) (hr : Room m b 0 8) (ha : Exec.evalExpr ge e le m a = some w)
    (hw : sem_cast w (typeof a) ty m = some v) (hv : Val.load_result .Mint64 v = v) (hq : ∀ m', Wrote b 0 8 m m' → ld8 m' b v → Q.normal E0 e le m') : Wp xi ge f (.Sassign (.Ederef (tmp k (tptr ty)) ty) a) Q e le m := by
  obtain ⟨m', hs, hW, hl, -⟩ := store_ok (o := 0) .Mint64 v (n := 8) rfl hr rfl
  refine wp_assign (loc := b) (ofs := ofs 0) (bf := .Full) ?_ ha hw ?_ (hq m' hW (by rw [hv] at hl; exact hl))
  · simp only [Exec.evalLvalue, Exec.evalExpr, g]
  · simp only [Exec.assignLoc, typeof, hc]; exact hs

/-! ### After the loop -/

/-- What `file_load` answers, with what the caller sees. -/
abbrev LRes (O : Fs xi gf) (H : Heap O) (pb : block) (p : FPath) (dp np xb : block) (m₀ : mem) (t : trace) (v : val) (m : mem) : Prop := (loadSpec O H pb p dp np xb).post [] m₀ t v m

theorem wp_tailL (C : LC O xb dp np m₀) (A : AskL O H ge) (hs : sizeof ge.genv_cenv tFid = zOfInt 40) {pb : block} {p : FPath} {x : Fid} {t t0 : trace} {fn : function} {Q : Post} (hf : fn.fn_return = tint) (hx : FidOk x) (hRx : Room m₀ xb 0 40) (hRd : Room m₀ dp 0 8) (hRn : Room m₀ np 0 8) (hfd : O.open_ m₀ fd = none)
    (h : Lend O H xb dp np m₀ (some x) fd i t e le m) (h0 : O.acts t0 = [.openf p (some i), .fstat i (some x)]) (hq : ∀ t' v m', LRes O H pb p dp np xb m₀ (t0 ++ (t ++ t')) v m' → Q.ret t' v m') :
    Wp xi ge fn (.Ssequence dropS (.Ssequence close60 (.Ssequence failS outS))) Q e le m := by
  obtain ⟨rfl, s, l, c, v, h, hlk, hv⟩ := h
  have hn : ∀ k, PTree.get k (empty_env : env) = none := fun k => PTree.gempty _ _
  have ev0 : ∀ {le m}, Exec.evalExpr ge empty_env le m (ci 0 tint) = some (.Vint (ir 0)) := by intro le m; simp only [Exec.evalExpr]
  have g : Tmp le ((idOf 66, v) :: (idOf 77, .Vlong (lr s.length)) :: LB fd dp np xb) := Tmp.sub h.g (by reord)
  -- the file is closed, and what there is is given
  have rest : ∀ {t1 : trace} {le' : temp_env} {m1 : mem} {v1 : val} {R : Post}, O.acts t1 = [] → Ld O xb dp np m₀ (some x) m1 → Buf O H m₀ fd i s c v1 m1 → (v1 ≠ nullP → O.acts t = l ++ [.rd i s.length []]) → Tmp le' ((idOf 66, v1) :: (idOf 77, .Vlong (lr s.length)) :: LB fd dp np xb) →
      (∀ t' v m', LRes O H pb p dp np xb m₀ (t0 ++ (t ++ (t1 ++ t'))) v m' → R.ret t' v m') → Wp xi ge fn (.Ssequence close60 (.Ssequence failS outS)) R empty_env le' m1 := by
    intro t1 le' m1 v1 R ht1 L1 B1 hr1 g1 hR
    apply wp_seq
    refine wp_calls (A.close fd) (hn _) (args1 (eval_tmp g1.tail.tail.head) rfl) ⟨rfl, B1.1.elim fun _ q => ⟨_, q⟩⟩ ?_
    rintro t2 v2 m2 ⟨S2, a2, -, o2⟩
    have L2 := L1.step C (Only.thru S2.only) (fun _ q => q.elim) (fun _ _ => .inl) S2.er fun g hg => o2 g fun q => hg (q ▸ hfd)
    have looks : ∀ {t3 : trace}, O.acts t3 = [] → ∀ a ∈ O.acts (t0 ++ (t ++ (t1 ++ (t2 ++ t3)))), Looks a := by
      intro t3 h3 a ha; simp only [O.app, h0, ht1, a2, h3, List.append_nil, List.mem_append, List.mem_cons, List.not_mem_nil, or_false] at ha
      rcases ha with (rfl | rfl) | h'; trivial; trivial; exact hlk a h'
    apply wp_seq; apply wp_seq; apply wp_skip
    rcases B1.2 with rfl | ⟨b, rfl, hc, hc63, hI, hH, hv0⟩
    · refine wp_if (v := Val.of_bool true) (b := true) (eval_un (eval_tmp g1.head) rfl) (Exec.bool_of_bool _ _ _) ?_
      apply wp_seq
      refine wp_calls (A.memset xb 40 (by omega)) (hn _) (argsC (eval_tmp g1.tail.tail.tail.tail.tail.head) rfl (argsC ev0 rfl (args1 (v := .Vlong (lr (40 : Nat))) (by simp only [Exec.evalExpr, hs]; rfl) rfl))) ⟨rfl, fun j hj => L2.th.perm _ _ _ _ C.vx id (hRx j hj)⟩ ?_
      rintro t3 v3 m3 ⟨rfl, w3, h3⟩
      refine wp_ret (i := ir (-1)) hf (by simp only [Exec.evalExpr]; rfl) rfl ⟨m3, free_empty _, hR _ _ _ ?_⟩
      refine ⟨⟨L2.th.only w3 fun _ _ q => .inr (.inl q), L2.er.keep w3 fun _ q => C.xs.2 q.1.symm, fun g hg => by rw [O.keep' w3 fun _ q => C.xs.1 q.1.symm]; exact L2.fds g hg⟩, ?_, .inr (.inr ⟨rfl, zero_id h3, w3.load L2.d (n := 8) rfl fun _ _ q => C.dx q.1, w3.load L2.n (n := 8) rfl fun _ _ q => C.nx q.1⟩)⟩
      exact looks (t3 := E0 ++ (E0 ++ E0)) (by simp only [O.app, O.nil, List.append_nil])
    · have hbs := H.sys hI
      have I2 : H.Is m2 b c := H.keep hI (Only.thru S2.only) id fun _ q => (q.elim hbs.1 hbs.2).elim
      have H2 : Held m2 b 0 s := hH.only S2.only fun _ _ q => q.elim hbs.1 hbs.2
      refine wp_if (v := Val.of_bool false) (b := false) (eval_un (eval_tmp g1.head) ?_) (Exec.bool_of_bool _ _ _) ?_
      · show (Option.map _ (if Mem.weak_valid_pointer m2 b (Ptrofs.unsigned (ofs 0)) = true then _ else _)) = _
        rw [ite_eq_left (weak_room (H.room I2) (by omega))]; rfl
      apply wp_skip; apply wp_seq; apply wp_seq; apply wp_skip
      refine wp_put8 g1.tail.tail.tail.head rfl (fun j hj => L2.th.perm _ _ _ _ C.vd id (hRd j hj)) (eval_tmp g1.head) rfl rfl fun m3 w3 l3 => ?_
      apply wp_seq; apply wp_seq; apply wp_skip
      refine wp_put8 g1.tail.tail.tail.tail.head rfl (fun j hj => w3.perm _ _ _ _ (L2.th.perm _ _ _ _ C.vn id (hRn j hj))) (eval_tmp g1.tail.head) rfl rfl fun m4 w4 l4 => ?_
      refine wp_ret (i := ir 0) hf ev0 rfl ⟨m4, free_empty _, hR _ _ _ ?_⟩
      have w34 : Only (fun b' j => b' = dp ∨ b' = np) m2 m4 := (w3.mono fun _ _ q => .inl q.1).trans (w4.mono fun _ _ q => .inr q.1)
      have hbd : ¬ (b = dp ∨ b = np) := fun q => q.elim (fun q => hv0 (q ▸ C.vd)) fun q => hv0 (q ▸ C.vn)
      refine ⟨⟨(L2.th.only w3 fun _ _ q => .inr (.inr (.inl q))).only w4 fun _ _ q => .inr (.inr (.inr q)), (L2.er.keep w3 fun _ q => C.ds.2 q.1.symm).keep w4 fun _ q => C.ns.2 q.1.symm,
          fun g hg => by rw [O.keep' w4 fun _ q => C.ns.1 q.1.symm, O.keep' w3 fun _ q => C.ds.1 q.1.symm]; exact L2.fds g hg⟩, ?_,
        .inr (.inl ⟨rfl, i, x, s, l, b, c, ?_, h.rds, L2.id.keep w34 fun _ _ q => q.elim (fun q => C.dx q.symm) fun q => C.nx q.symm, hx, w4.load l3 (n := 8) rfl fun _ _ q => C.nd q.1.symm, l4,
          H.keep I2 (Only.thru w34) id fun _ q => absurd q hbd, hc, H2.only w34 fun _ _ => hbd, hv0⟩)⟩
      · exact looks (t3 := E0 ++ (E0 ++ (E0 ++ (E0 ++ (E0 ++ E0))))) (by simp only [O.app, O.nil, List.append_nil])
      · simp only [O.app, O.nil, h0, hr1 nofun, ht1, a2, List.append_nil, List.append_assoc]
  apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
  have stop : ∀ {le' : temp_env} {R : Post}, R.normal E0 empty_env (PTree.set (idOf 131) (.Vint (ir 0)) le') m → Wp xi ge fn (.Sifthenelse (tmp 131 tint) (.Ssequence freeB (skip1 (.Sset (idOf 66) (.Ecast (ci 0 tint) (tptr .Tvoid))))) .Sskip) R empty_env (PTree.set (idOf 131) (.Vint (ir 0)) le') m := fun hq =>
    wp_if (v := Val.of_bool false) (b := false) (eval_tmp (temps_gss _ _ _)) (by simp [typeof]) (wp_skip hq)
  refine wp_ifB g.head h.buf (fun hb => ?_) fun hb => ?_
  case refine_2 =>
    exact wp_set ev0 (stop (rest (t1 := E0 ++ (E0 ++ E0)) (by simp only [O.app, O.nil, List.append_nil]) h.ld h.buf (fun q => absurd hb q) (g.set _ _ rfl) hq))
  obtain ⟨w, hw, hk⟩ := hv hb
  apply wp_seq; apply wp_skip
  rcases hk with ⟨rfl, ha⟩ | rfl
  · refine wp_set (v := .Vint (ir 0)) (eval_cast (eval_tmp hw) ((castB _).trans (by rw [show Lib.Integers.Int64.eq (lr (0 : Nat)) (lr (0 : Nat)) = true from by decide +kernel]; rfl))) (stop (rest (t1 := E0 ++ (E0 ++ (E0 ++ E0))) (by simp only [O.app, O.nil, List.append_nil]) h.ld h.buf (fun _ => ha) (g.set _ _ rfl) hq))
  · obtain rfl | ⟨b, rfl, hc, hc63, hI, hH, hv0⟩ := h.buf.2
    · exact absurd rfl hb
    refine wp_set (v := Val.of_bool true) (eval_cast (eval_tmp hw) ((castB _).trans (by rw [show Lib.Integers.Int64.eq (lr (-1)) (lr (0 : Nat)) = false from by decide +kernel]; rfl))) ?_
    refine wp_if (v := Val.of_bool true) (b := true) (eval_tmp (temps_gss _ _ _)) (by simp [typeof]) ?_
    apply wp_seq
    refine wp_calls (A.free b c) (hn _) (args1 (eval_tmp (g.set (idOf 131) _ rfl).head) rfl) ⟨rfl, hI⟩ ?_
    rintro t2 v2 m2 M2
    apply wp_seq; apply wp_skip
    refine wp_set (v := nullP) (by simp only [Exec.evalExpr]; rfl) ?_
    refine rest (v1 := nullP) (t1 := E0 ++ (E0 ++ E0) ++ (t2 ++ (E0 ++ E0))) ?_ (h.ld.mal C M2 fun _ q => q ▸ hv0) ⟨h.buf.1.elim fun o q => ⟨o, by rw [M2.fds]; exact q⟩, .inl rfl⟩ (fun q => absurd rfl q) ((g.set (idOf 131) _ rfl).tail.put (idOf 66) nullP rfl) fun t' v m' h => hq _ v m' (by rw [tr_assoc] at h; exact h)
    simp only [O.app, O.nil, M2.acts, List.append_nil]
end

/-- `file_load` -/
theorem load_ok (O : Fs xi gf) (H : Heap O) (A : AskL O H ge) (hr : rdFn O ge) (hs : sizeof ge.genv_cenv tFid = zOfInt 40) (hz : Fld ge tFid (idOf 5) 24)
    (ho : ∀ pb p xb, Calls xi ge (idOf 64) [cpT, tptr tFid] tint (openSpec O pb p xb)) (pb : block) (p : FPath) (dp np xb : block) : Satisfies xi ge (.Internal rl.fn.file_load) (loadSpec O H pb p dp np xb) := by
  let le0 := PTree.set (idOf 75) (.Vptr xb (ofs 0)) (PTree.set (idOf 67) (.Vptr np (ofs 0)) (PTree.set (idOf 74) (.Vptr dp (ofs 0)) (PTree.set (idOf 73) (.Vptr pb (ofs 0)) (create_undef_temps rl.fn.file_load.fn_temps))))
  refine satisfies_internal (Entry := fun _ m₀ e le m => e = empty_env ∧ m = m₀ ∧ le = le0) ?_ ?_
  · rintro args m ⟨rfl, -⟩
    exact ⟨empty_env, le0, m, ⟨norepet_of_nodup (by decide), norepet_of_nodup (by decide), fun x y hx hy => (by decide : ∀ x ∈ _, ∀ y ∈ _, x ≠ y) x hx y hy, show alloc_variables ge empty_env m [] empty_env m from .nil _ _, rfl⟩, rfl, rfl, rfl⟩
  rintro args m₀ ⟨rfl, hP, hps, ⟨hRx, hRd, hRn⟩, ⟨xp, dq, nq, dx, nx, nd⟩, xs, ds, ns, hA⟩
  rw [triple_iff_wp]
  rintro e le m₁ ⟨rfl, rfl, rfl⟩
  have C : LC O xb dp np m₁ := ⟨xs, ds, ns, valid_room hRx (by omega), valid_room hRd (by omega), valid_room hRn (by omega), dx, nx, nd, hA⟩
  let B : List (ident × val) := [(idOf 73, .Vptr pb (ofs 0)), (idOf 74, .Vptr dp (ofs 0)), (idOf 67, .Vptr np (ofs 0)), (idOf 75, .Vptr xb (ofs 0))]
  have g0 : Tmp le0 B := by
    intro x hx; simp only [B, List.mem_cons, List.not_mem_nil, or_false] at hx
    rcases hx with rfl | rfl | rfl | rfl <;> simp (config := {decide := true}) only [le0, temps_gso, temps_gss]
  have hn : ∀ k, PTree.get k (empty_env : env) = none := fun k => PTree.gempty _ _
  have ev0 : ∀ {le m}, Exec.evalExpr ge empty_env le m (ci 0 tint) = some (.Vint (ir 0)) := by intro le m; simp only [Exec.evalExpr]
  have c0 : ∀ {m : mem}, sem_cast (.Vint (ir 0)) tint tulong m = some (.Vlong (lr (0 : Nat))) := fun {m} => (rfl : _ = some (Common.Values.val.Vlong (cast_int_long .Signed (ir 0)))).trans (by rw [show cast_int_long .Signed (ir 0) = lr (0 : Nat) from by decide +kernel])
  rw [rl.fn.file_load.fn_body_eq, load_body]
  -- *data = NULL; *n = 0;
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_put8 g0.tail.head rfl hRd (v := nullP) (w := nullP) (by simp only [Exec.evalExpr]; rfl) rfl rfl fun m2 w2 l2 => ?_
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_put8 g0.tail.tail.head rfl (hRn.keep w2) ev0 c0 rfl fun m3 w3 l3 => ?_
  have w23 : Only (fun b' j => b' = dp ∨ b' = np) m₁ m3 := (w2.mono fun _ _ q => .inl q.1).trans (w3.mono fun _ _ q => .inr q.1)
  have o3 : O.open_ m3 = O.open_ m₁ := O.keep' w23 fun _ q => q.elim (fun q => ds.1 q.symm) fun q => ns.1 q.symm
  have A3 : Around O m3 := ⟨Mem.valid_block_unchanged_on _ _ _ _ w23.rest hA.sig, hA.err.keep w23, hA.er.keep w23 fun _ q => q.elim (fun q => ds.2 q.symm) fun q => ns.2 q.symm, hA.ne⟩
  -- fd = file_open(path, id)
  apply wp_seq; apply wp_seq
  refine wp_calls (ho pb p xb) (hn _) (argsC (eval_tmp g0.head) rfl (args1 (eval_tmp g0.tail.tail.tail.head) rfl))
    ⟨rfl, hP.keep w23 fun _ q => q.elim (fun q => dq q.symm) fun q => nq q.symm, hps, hRx.keep w23, xp, xs, A3⟩ ?_
  rintro t4 v m4 ⟨K4, h4⟩
  have v3 : ∀ {b}, Mem.valid_block m₁ b → Mem.valid_block m3 b := fun h => Mem.valid_block_unchanged_on _ _ _ _ w23.rest h
  have l2' : ld8 m4 dp nullP := Thru.ld K4.thru (v3 C.vd) id (fun _ q => q.elim (fun q => q.elim ds.1 ds.2) fun q => dx q.1) (w3.load l2 (n := 8) rfl fun _ _ q => nd q.1.symm)
  have l3' : ld8 m4 np (.Vlong (lr (0 : Nat))) := Thru.ld K4.thru (v3 C.vn) id (fun _ q => q.elim (fun q => q.elim ns.1 ns.2) fun q => nx q.1) l3
  have L4 : ∀ {z}, IdAt m4 xb z → Ld O xb dp np m₁ z m4 := fun hi =>
    ⟨Thru.far (Only.thru ((w2.mono (W' := LoadW O xb dp np) fun _ _ q => .inr (.inr (.inl q))).trans (w3.mono fun _ _ q => .inr (.inr (.inr q))))) K4.thru (fun _ _ q => q) fun _ _ _ q => q.imp id .inl, K4.er, fun g hg => (K4.fds g (by rw [o3]; exact hg)).trans (by rw [o3]), hi, l2', l3'⟩
  refine wp_set (eval_tmp (opt_gss' _ _ _)) ?_
  have g1 := (g0.set (idOf 120) v rfl).put (idOf 65) v rfl
  show Wp xi ge _ _ _ empty_env (PTree.set (idOf 65) v (PTree.set (idOf 120) v le0)) m4
  revert g1; generalize PTree.set (idOf 65) v (PTree.set (idOf 120) v le0) = le1; intro g1
  apply wp_seq; apply wp_seq; apply wp_skip
  rcases h4 with ⟨rfl, hi, y, hy, hsh⟩ | ⟨fd, i, x, rfl, hlt, hf3, ho4, a4, hi, hx⟩
  · have L := L4 hi
    refine wp_if (v := Val.of_bool true) (b := true) ((eval_bin (eval_tmp g1.head) ev0 (ltz (by omega) (by omega))).trans rfl) rfl ?_
    apply wp_seq; apply wp_seq
    refine wp_calls A.errno (hn _) (vargs := []) rfl rfl ?_
    rintro t5 v5 m5 ⟨rfl, rfl, rfl⟩
    refine wp_if (eval_enoIs 2 (opt_gss' _ _ _) hy) (Exec.bool_of_bool _ _ _) ?_
    have calm : Calm O (LoadW O xb dp np) m₁ m5 := ⟨L.th, L.er, L.fds⟩
    rcases hsh with ⟨h2, a4⟩ | ⟨h2, a4⟩
    · rw [h2]; apply wp_seq; apply wp_skip
      refine wp_set (v := .Vint (ir 0)) (by simp only [Exec.evalExpr]; rfl) (wp_return_some (eval_tmp (temps_gss _ _ _)) rfl (free_empty _) ⟨calm, ?_, .inl ⟨rfl, ?_, L.id, L.d, L.n⟩⟩)
      · intro a ha; simp only [O.app, O.nil, a4, List.append_nil, List.nil_append, List.mem_singleton] at ha; subst ha; trivial
      · simp only [O.app, O.nil, a4, List.append_nil, List.nil_append]
    · rw [Bool.not_eq_true] at h2; rw [h2]; apply wp_seq; apply wp_skip
      refine wp_set (v := .Vint (ir (-1))) (by simp only [Exec.evalExpr]; rfl) (wp_return_some (eval_tmp (temps_gss _ _ _)) rfl (free_empty _) ⟨calm, ?_, .inr (.inr ⟨rfl, L.id, L.d, L.n⟩)⟩)
      intro a ha
      rcases a4 with a4 | ⟨j, r, a4⟩ <;> simp only [O.app, O.nil, a4, List.append_nil, List.nil_append, List.mem_singleton, List.mem_cons, List.not_mem_nil, or_false] at ha
      · subst ha; trivial
      · rcases ha with rfl | rfl <;> trivial
  have hfd : O.open_ m₁ fd = none := by rw [← o3]; exact hf3
  have L := L4 hi
  refine wp_if (v := Val.of_bool false) (b := false) ((eval_bin (eval_tmp g1.head) ev0 (ltz (by omega) (by omega))).trans (by rw [decide_eq_false (by omega)])) (Exec.bool_of_bool _ _ _) (wp_skip ?_)
  have hsz := hx.size
  -- the room, a byte more than the file had
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_set (v := .Vlong (lr (x.size + 1 : Nat))) (eval_bin (v := .Vlong (lr x.size)) (w := .Vint (ir 1)) (eval_cast ((eval_fld (o := 0) (c := .Mint64) hz rfl (by simp only [Exec.evalExpr, g1.tail.tail.tail.tail.head]; rfl) rfl (by omega)).trans (by rw [Nat.zero_add]; exact hi.2.2.2.1)) rfl) (by simp only [Exec.evalExpr]) ?_) ?_
  · refine (rfl : _ = some (Common.Values.val.Vlong (Lib.Integers.Int64.add (lr x.size) (lr (1 : Nat))))).trans ?_
    rw [lr_add]; rfl
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_set (v := .Vlong (lr (0 : Nat))) (eval_cast ev0 c0) ?_
  have g2 := ((Tmp.sub g1 (l' := LB fd dp np xb) (by reord)).put (idOf 76) (.Vlong (lr (x.size + 1 : Nat))) rfl).put (idOf 77) (.Vlong (lr (0 : Nat))) rfl
  revert g2; generalize PTree.set (idOf 77) (Common.Values.val.Vlong (lr (0 : Nat))) (PTree.set (idOf 76) (.Vlong (lr (x.size + 1 : Nat))) le1) = le2; intro g2
  apply wp_seq; apply wp_seq
  refine wp_calls (A.malloc (x.size + 1)) (hn _) (args1 (eval_tmp g2.tail.head) rfl) ⟨rfl, by omega, by omega⟩ ?_
  rintro t5 v m5 ⟨M5, h5⟩
  refine wp_set (eval_tmp (opt_gss' _ _ _)) ?_
  have g3 := (g2.set (idOf 123) v rfl).put (idOf 66) v rfl
  have o5 : O.open_ m5 fd = some (i, 0) := by rw [M5.fds]; exact ho4
  have B5 : Buf O H m₁ fd i [] (x.size + 1) v m5 := ⟨⟨0, o5⟩, h5.imp id fun ⟨b, hv, hn, hb, hI⟩ => ⟨b, hv, Nat.succ_pos _, hn, hI, Held.nil _ _ _, fun h => hb ((L.th).valid h)⟩⟩
  apply wp_seq
  refine wp_loopL C A hr ⟨L.mal C M5 fun _ q => q.elim, .nil, by decide, g3, B5⟩ (fun _ => o5) hfd fun t6 le' m' h => ?_
  refine wp_tailL (pb := pb) (p := p) (t0 := t4 ++ t5) C A hs rfl hx hRx hRd hRn hfd h (by simp only [O.app, a4, M5.acts, List.append_nil]) fun t' v m' h => ?_
  show (loadSpec O H pb p dp np xb).post [] m₁ (_ ++ _) v m'
  have q : t4 ++ t5 ++ (t6 ++ t') = E0 ++ (E0 ++ E0 ++ (E0 ++ E0 ++ (t4 ++ E0 ++ (E0 ++ E0 ++ (E0 ++ E0 ++ (E0 ++ E0 ++ (t5 ++ E0 ++ (t6 ++ t')))))))) := by flat
  rw [q] at h; exact h

#print axioms load_ok
#print axioms wp_tailL
#print axioms wp_loopL
#print axioms read_ok
end Homeros.Reader.Sv
