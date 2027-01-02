import HomerosProof.Columns
import NautyVerified.Proofs.Alloc.Malloc
import NautyVerified.Statement.Compose

/-! # The whole program

`main` reads a line and a column and writes `units` and `byteOf` of them; so
does every program CompCert's compiler makes of it. -/

namespace Homeros

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source
open NautyVerified.Statement (xi reads writes VloadsZero nameRead nameWrite sigRead sigWrite)
open NautyVerified.Proofs.Alloc (Fresh mallocSpec malloc_satisfies)

open Homeros.U16 (units byteOf)

/-! ## What a trace read and wrote -/

/-- The trace read `r` and wrote `w`. -/
structure Io (t : trace) (r w : List Int) : Prop where
  reads : reads t = r.map some
  writes : writes t = w
  quiet : VloadsZero t

theorem writes_append : ∀ t₁ t₂ : List event, writes (List.append t₁ t₂) = writes t₁ ++ writes t₂
  | [], _ => rfl
  | .Event_vload _ _ _ _ :: t₁, t₂ => by show writes (_ :: List.append t₁ t₂) = _; simp only [writes]; exact writes_append t₁ t₂
  | .Event_vstore _ _ _ _ :: t₁, t₂ => by show writes (_ :: List.append t₁ t₂) = _; simp only [writes]; exact writes_append t₁ t₂
  | .Event_annot _ _ :: t₁, t₂ => by show writes (_ :: List.append t₁ t₂) = _; simp only [writes]; exact writes_append t₁ t₂
  | .Event_syscall _ args _ :: t₁, t₂ => by
    show writes (_ :: List.append t₁ t₂) = _
    have ih := writes_append t₁ t₂
    rcases args with _ | ⟨a, _ | ⟨_, _⟩⟩ <;> (try cases a) <;> simp only [writes, ih]
    split <;> rfl

theorem Io.nil : Io E0 [] [] := ⟨rfl, rfl, fun _ _ _ _ h => by cases h⟩

theorem Io.app {t₁ t₂ : trace} {r₁ r₂ w₁ w₂} (h₁ : Io t₁ r₁ w₁) (h₂ : Io t₂ r₂ w₂) : Io (t₁ ++ t₂) (r₁ ++ r₂) (w₁ ++ w₂) where
  reads := by rw [List.map_append, ← h₁.reads, ← h₂.reads]; exact NautyVerified.Statement.reads_append t₁ t₂
  writes := by rw [← h₁.writes, ← h₂.writes]; exact writes_append t₁ t₂
  quiet := fun c i o v h => (List.mem_append.1 (show _ ∈ List.append t₁ t₂ from h)).elim (h₁.quiet c i o v) (h₂.quiet c i o v)

theorem signed_lr {a : Int} (h1 : -2 ^ 63 ≤ a) (h2 : a < 2 ^ 63) : intOfZ (Lib.Integers.Int64.signed (lr a)) = a := by
  rw [intOfZ_Int64_signed, bv64_repr, intOfZ_zOfInt, BitVec.toInt_ofInt]
  apply Int.bmod_eq_of_le <;> omega

/-- `nv_read()` returning `a`. -/
def readSpec (a : Nat) : FunSpec where
  pre args _ := args = [] ∧ a < 2 ^ 63
  post _ m t v m' := Io t [(a : Int)] [] ∧ v = .Vlong (lr a) ∧ m' = m

/-- `nv_write(a)`. -/
def writeSpec (a : Nat) : FunSpec where
  pre args _ := args = [.Vlong (lr a)] ∧ a < 2 ^ 63
  post _ m t _ m' := Io t [] [(a : Int)] ∧ m' = m

theorem read_ok {ge : genv} (a : Nat) :
    Satisfies xi ge (.External (.EF_external nameRead sigRead) [] tlong cc_default) (readSpec a) :=
  satisfies_external fun args m ⟨hargs, ha⟩ => by
    subst hargs
    refine ⟨[.Event_syscall nameRead [] (.EVlong (lr a))], .Vlong (lr a), m, ?_, ⟨?_, rfl, ?_⟩, rfl, rfl⟩
    · show Statement.extSem _ _ _ _ _ _ _ _
      simp only [Statement.extSem, and_self, ite_true]
      exact .intro _ m (.EVlong (lr a)) (.Vlong (lr a)) (.ev_match_long _)
    · show (if nameRead = nameRead then some (intOfZ (Lib.Integers.Int64.signed (lr a))) :: reads [] else reads []) = _
      rw [ite_eq_left rfl, signed_lr (by omega) (by omega)]; rfl
    · intro _ _ _ _ h; cases h with | tail _ h => cases h

theorem write_ok {ge : genv} (a : Nat) :
    Satisfies xi ge (.External (.EF_external nameWrite sigWrite) [tlong] .Tvoid cc_default) (writeSpec a) :=
  satisfies_external fun args m ⟨hargs, ha⟩ => by
    subst hargs
    refine ⟨[.Event_syscall nameWrite [.EVlong (lr a)] (.EVint Lib.Integers.Int.zero)], .Vundef, m, ?_, ⟨rfl, ?_, ?_⟩, rfl⟩
    · show Statement.extSem _ _ _ _ _ _ _ _
      simp only [Statement.extSem, and_self, ite_true]
      rw [ite_eq_right (fun h => absurd h.1 (by decide +kernel))]
      exact .intro _ m _ _
    · show (if nameWrite = nameWrite then intOfZ (Lib.Integers.Int64.signed (lr a)) :: writes [] else writes []) = _
      rw [ite_eq_left rfl, signed_lr (by omega) (by omega)]; rfl
    · intro _ _ _ _ h; cases h with | tail _ h => cases h

/-! ## The program's functions -/

/-- The linked program's global environment. -/
def pge : genv := Cfrontend.Clight.globalenv prog.locals

/-- `id` names `fd`. -/
def Names (id : ident) (fd : fundef) : Prop :=
  ∃ b, Genv.find_symbol pge.genv_genv id = some b ∧ Genv.find_funct pge.genv_genv (.Vptr b Ptrofs.zero) = some fd

abbrev blockOf (n : Nat) : block := PArith.BinPos.Pos.of_nat n

kernel_rfl sym_step : Genv.find_symbol pge.genv_genv prog.id.«u16:step» = some (blockOf 10)
kernel_rfl fun_step : Genv.find_funct pge.genv_genv (.Vptr (blockOf 10) Ptrofs.zero) = some (.Internal prog.fn.«u16:step»)
kernel_rfl sym_u16 : Genv.find_symbol pge.genv_genv prog.id.lsp_u16 = some (blockOf 57)
kernel_rfl fun_u16 : Genv.find_funct pge.genv_genv (.Vptr (blockOf 57) Ptrofs.zero) = some (.Internal prog.fn.lsp_u16)
kernel_rfl sym_byte : Genv.find_symbol pge.genv_genv prog.id.lsp_u16_byte = some (blockOf 6)
kernel_rfl fun_byte : Genv.find_funct pge.genv_genv (.Vptr (blockOf 6) Ptrofs.zero) = some (.Internal prog.fn.lsp_u16_byte)
kernel_rfl sym_read : Genv.find_symbol pge.genv_genv prog.id.nv_read = some (blockOf 39)
kernel_rfl fun_read : Genv.find_funct pge.genv_genv (.Vptr (blockOf 39) Ptrofs.zero) =
  some (.External (.EF_external nameRead sigRead) [] tlong cc_default)
kernel_rfl sym_write : Genv.find_symbol pge.genv_genv prog.id.nv_write = some (blockOf 23)
kernel_rfl fun_write : Genv.find_funct pge.genv_genv (.Vptr (blockOf 23) Ptrofs.zero) =
  some (.External (.EF_external nameWrite sigWrite) [tlong] .Tvoid cc_default)
kernel_rfl sym_malloc : Genv.find_symbol pge.genv_genv prog.id.malloc = some (blockOf 27)
kernel_rfl fun_malloc : Genv.find_funct pge.genv_genv (.Vptr (blockOf 27) Ptrofs.zero) =
  some (.External .EF_malloc [tulong] (tptr .Tvoid) cc_default)
kernel_rfl sym_main : Genv.find_symbol pge.genv_genv prog.locals.prog_main = some (blockOf 61)
kernel_rfl fun_main : Genv.find_funct_ptr pge.genv_genv (blockOf 61) = some (.Internal prog.fn.main)

theorem has_step : HasStep pge := ⟨_, sym_step, fun_step⟩

/-- A call of a named function. -/
theorem wp_named {f : function} {optid : Option ident} {id : ident} {fd : fundef} {S : FunSpec} {Q : Post} {le : temp_env}
    {m : mem} {targs : List type} {tres : type} {al : List expr} {vargs : List val} (hn : Names id fd)
    (hS : Satisfies xi pge fd S) (hty : type_of_fundef fd = tfun targs tres)
    (hargs : Exec.evalExprlist pge empty_env le m al targs = some vargs) (hpre : S.pre vargs m)
    (h : ∀ t v m', S.post vargs m t v m' → Q.normal t empty_env (set_opttemp optid v le) m') :
    Wp xi pge f (.Scall optid (.Evar id (tfun targs tres)) al) Q empty_env le m := by
  obtain ⟨b, hsym, hfun⟩ := hn
  refine wp_call (vf := .Vptr b Ptrofs.zero) (vargs := vargs) fd S hS rfl ?_ hargs hfun hty hpre h
  simp only [Exec.evalExpr, Exec.lvalOfVar, show PTree.get id empty_env = none from PTree.gempty _ _, hsym]
  rfl

/-! ## `main` -/

abbrev P := prog.id.s

abbrev readS (t : Nat) (x : ident) : statement :=
  .Ssequence (.Ssequence .Sskip (.Scall (some (idOf t)) (.Evar prog.id.nv_read (tfun [] tlong)) []))
    (.Sset x (.Etempvar (idOf t) tlong))
abbrev writeS (t : Nat) : statement :=
  .Scall none (.Evar prog.id.nv_write (tfun [tlong] .Tvoid)) [.Etempvar (idOf t) tulong]
abbrev fillS : statement :=
  .Ssequence condS (.Ssequence
    (.Ssequence .Sskip (.Scall (some (idOf 74)) (.Evar prog.id.nv_read (tfun [] tlong)) []))
    (.Sassign (sAt (.Etempvar I tulong)) (.Etempvar (idOf 74) tlong)))
abbrev incS : statement := .Ssequence .Sskip (.Sset I (.Ebinop .Oadd (.Etempvar I tulong) (ci 1 tint) tulong))

kernel_rfl main_body : prog.body.main =
  .Ssequence
    (.Ssequence (readS 72 N)
    (.Ssequence
      (.Ssequence (.Ssequence .Sskip (.Scall (some (idOf 73)) (.Evar prog.id.malloc (tfun [tulong] (tptr .Tvoid))) [.Etempvar N tulong]))
        (.Sset S (.Etempvar (idOf 73) (tptr .Tvoid))))
    (.Ssequence (.Ssequence (zeroS I) (.Sloop fillS incS))
    (.Ssequence (readS 75 C)
    (.Ssequence
      (.Ssequence (.Ssequence .Sskip (.Scall (some (idOf 76)) (.Evar prog.id.lsp_u16 (tfun [tptr tuchar, tulong] tulong))
        [.Etempvar S (tptr tuchar), .Etempvar N tulong])) (writeS 76))
    (.Ssequence
      (.Ssequence (.Ssequence .Sskip (.Scall (some (idOf 77)) (.Evar prog.id.lsp_u16_byte (tfun [tptr tuchar, tulong, tulong] tulong))
        [.Etempvar S (tptr tuchar), .Etempvar N tulong, .Etempvar C tulong])) (writeS 77))
      (ret 0)))))))
    (ret 0)

/-! ### Filling the buffer -/

/-- The integers a line of bytes is read from. -/
abbrev ints (s : List UInt8) : List Int := s.map fun b => (b.toNat : Int)

theorem plus_zero (i : Nat) (h : i < 2 ^ 64) : Ptrofs.unsigned (plus Ptrofs.zero i) = zOfInt i := by
  apply intOfZ_injective
  rw [intOfZ_Ptrofs_unsigned, intOfZ_zOfInt, plus]
  simp only [bvp_add, bvp_mul, bvp_repr, bvp_of_int64, bvp_zero, bv64_repr, intOfZ_zOfInt]
  rw [show BitVec.ofInt 64 1 = 1#64 from rfl]
  simp only [BitVec.toNat_add, BitVec.toNat_mul, BitVec.toNat_ofInt, BitVec.toNat_ofNat, BitVec.ofNat_eq_ofNat]
  omega

theorem zext8 (a : Nat) (h : a < 256) : Lib.Integers.Int.zero_ext (zOfInt 8) (ir a) = ir a := by
  apply bv32_inj.1; apply BitVec.eq_of_toNat_eq
  have := Lib.Integers.Int.zero_ext_mod_proof_api (zOfInt 8) (ir a) ⟨by change (0 : _root_.Int) ≤ 8; omega,
    by change (8 : _root_.Int) < 32; omega⟩
  have hx : intOfZ (Lib.Integers.Int.unsigned (ir a)) = a := by
    rw [intOfZ_Int_unsigned, toNat_ir (by omega) (by omega)]; simp
  rw [ZArith.BinInt.Z.mod_small _ _ ⟨by change (0 : _root_.Int) ≤ intOfZ _; omega,
    by change intOfZ _ < (256 : _root_.Int); omega⟩] at this
  have h2 := congrArg intOfZ this
  rw [intOfZ_Int_unsigned, intOfZ_Int_unsigned] at h2
  exact Int.ofNat_inj.1 h2

/-- The block with `i` bytes of `s` read in. -/
structure Filled (m : mem) (b : block) (s : List UInt8) (i : Nat) : Prop where
  load : ∀ j < i, Mem.load .Mint8unsigned m b (zOfInt j) = some (.Vint (ir (byte s j)))
  room : ∀ j < s.length, Mem.valid_access m .Mint8unsigned b (zOfInt j) .Writable

theorem filled_zero {m m' : mem} {b : block} {s : List UInt8} (h : Fresh m m' b s.length) : Filled m' b s 0 where
  load j hj := by omega
  room j hj := by
    refine ⟨fun o ho => ?_, ⟨zOfInt j, by apply intOfZ_injective; show _ = intOfZ (ZArith.BinInt.Z.mul _ _); rw [intOfZ_mul, intOfZ_zOfInt, show intOfZ (Common.Memdata.align_chunk .Mint8unsigned) = 1 from rfl, Int.one_mul]⟩⟩
    have h1 : intOfZ (zOfInt j) ≤ intOfZ o := ho.1
    have h2 : intOfZ o < intOfZ (ZArith.BinInt.Z.add (zOfInt j) (Common.Memdata.size_chunk .Mint8unsigned)) := ho.2
    rw [intOfZ_zOfInt] at h1
    rw [intOfZ_add, intOfZ_zOfInt, show intOfZ (Common.Memdata.size_chunk .Mint8unsigned) = 1 from rfl] at h2
    have := h.perm (intOfZ o) (by omega) (by omega)
    rw [zOfInt_intOfZ] at this
    exact Mem.perm_implies _ _ _ _ _ _ this (.perm_F_any _)

theorem filled_store {m : mem} {b : block} {s : List UInt8} {i : Nat} (h : Filled m b s i) (hi : i < s.length) :
    ∃ m', Mem.store .Mint8unsigned m b (zOfInt i) (.Vint (ir (byte s i))) = some m' ∧ Filled m' b s (i + 1) := by
  obtain ⟨m', hst⟩ := Mem.valid_access_store m .Mint8unsigned b _ (.Vint (ir (byte s i))) (h.room i hi)
  have hb := byte_lt s i
  refine ⟨m', hst, fun j hj => ?_, fun j hj => Mem.store_valid_access_1 _ _ _ _ _ _ hst _ _ _ _ (h.room j hj)⟩
  by_cases hij : j = i
  · subst hij
    rw [Mem.load_store_same _ _ _ _ _ _ hst]
    show some (val.Vint (Lib.Integers.Int.zero_ext (zOfInt 8) (ir (byte s j)))) = _
    rw [zext8 _ hb]
  · rw [Mem.load_store_other _ _ _ _ _ _ hst _ _ _ (.inr (.inl ?_))]
    · exact h.load j (by omega)
    · show intOfZ (ZArith.BinInt.Z.add _ _) ≤ intOfZ _
      rw [intOfZ_add, intOfZ_zOfInt, intOfZ_zOfInt, show intOfZ (Common.Memdata.size_chunk .Mint8unsigned) = 1 from rfl]
      omega

/-! ### The body -/

section
variable {f : function} {m : mem} {Q : Post} {le : temp_env}

/-- `x = nv_read()`. -/
theorem wp_readS {t : Nat} {x : ident} (a : Nat) (ha : a < 2 ^ 63)
    (h : ∀ tr, Io tr [(a : Int)] [] → Q.normal tr empty_env (PTree.set x (.Vlong (lr a)) (PTree.set (idOf t) (.Vlong (lr a)) le)) m) :
    Wp xi pge f (readS t x) Q empty_env le m := by
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_named ⟨_, sym_read, fun_read⟩ (read_ok a) rfl (vargs := []) rfl ⟨rfl, ha⟩ ?_
  rintro tr v m' ⟨hio, rfl, rfl⟩
  refine wp_set (v := .Vlong (lr a)) (temps_gss _ _ _) ?_
  simpa only [seqPost, Post.after, E0_append, append_E0, set_opttemp] using h tr hio

/-- `nv_write(t)`. -/
theorem wp_writeS {t : Nat} (a : Nat) (ha : a < 2 ^ 63) (ht : PTree.get (idOf t) le = some (.Vlong (lr a)))
    (h : ∀ tr, Io tr [] [(a : Int)] → Q.normal tr empty_env le m) :
    Wp xi pge f (writeS t) Q empty_env le m := by
  refine wp_named ⟨_, sym_write, fun_write⟩ (write_ok a) rfl (vargs := [.Vlong (lr a)]) ?_ ⟨rfl, ha⟩ ?_
  · simp only [Exec.evalExprlist, Exec.evalExpr, ht]; rfl
  · rintro tr v m' ⟨hio, rfl⟩
    exact h tr hio
end

theorem getD_ints (s : List UInt8) (i : Nat) (h : i < s.length) : (ints s).take (i + 1) = (ints s).take i ++ [(byte s i : Int)] := by
  rw [List.take_succ_eq_append_getElem (by simpa using h)]
  simp [byte, List.getD_eq_getElem?_getD, h]

/-- What `main` does with a line `s` and a column `c`. -/
def mainSpec (s : List UInt8) (c : Nat) : FunSpec where
  pre args _ := args = [] ∧ s.length < 2 ^ 63 ∧ c < 2 ^ 63
  post _ _ t v _ := v = .Vint (ir 0) ∧ Io t ((s.length : Int) :: ints s ++ [(c : Int)]) [(units s : Int), (byteOf s c : Int)]

theorem units_le (s : List UInt8) : units s ≤ s.length := by
  induction s using U16.units.induct with
  | case1 => simp [units]
  | case2 a r ih =>
    have := U16.len_le a r; have := U16.len_pos a r
    have hw : U16.width (U16.len a r) ≤ U16.len a r := by unfold U16.width; split <;> omega
    rw [units]; simp at ih ⊢; omega

theorem byteOf_le (s : List UInt8) (c : Nat) : byteOf s c ≤ s.length := by
  induction s, c using U16.byteOf.induct with
  | case1 => simp [byteOf]
  | case2 a r c h => rw [byteOf, ite_eq_left h]; omega
  | case3 a r c h ih =>
    have := U16.len_le a r; have := U16.len_pos a r
    rw [byteOf, ite_eq_right h]; simp at ih ⊢; omega

theorem main_ok (s : List UInt8) (c : Nat) : Satisfies xi pge (.Internal prog.fn.main) (mainSpec s c) := by
  refine satisfies_internal (Entry := fun _ _ e _ _ => e = empty_env) ?_ ?_
  · rintro args m ⟨rfl, -⟩
    exact ⟨empty_env, create_undef_temps prog.fn.main.fn_temps, m, ⟨.nil _, .nil _,
      fun x y hx hy => (by decide : ∀ x ∈ _, ∀ y ∈ _, x ≠ y) x hx y hy, .nil _ _, rfl⟩, rfl⟩
  · rintro args m₀ ⟨rfl, hn, hc⟩
    rw [triple_iff_wp]
    rintro e le m rfl
    rw [prog.fn.main.fn_body_eq, main_body]
    have hu := units_le s
    have hb := byteOf_le s c
    apply wp_seq; apply wp_seq
    refine wp_readS s.length hn fun t1 h1 => ?_
    -- s = malloc(n)
    apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
    refine wp_named ⟨_, sym_malloc, fun_malloc⟩ (malloc_satisfies s.length) rfl (vargs := [.Vlong (lr s.length)]) ?_ ⟨rfl, hn⟩ ?_
    · simp only [Exec.evalExprlist, Exec.evalExpr, temps_gss]; rfl
    rintro t v m1 ⟨rfl, b, rfl, hfresh⟩
    refine wp_set (v := .Vptr b Ptrofs.zero) (temps_gss _ _ _) ?_
    -- the loop
    apply wp_seq; apply wp_seq; apply wp_zero
    refine wp_loop
      (I := fun v t e' le' m' => e' = empty_env ∧ ∃ i, v = s.length - i ∧ i ≤ s.length ∧ Io t ((ints s).take i) [] ∧ Filled m' b s i ∧
        PTree.get S le' = some (.Vptr b Ptrofs.zero) ∧ PTree.get N le' = some (.Vlong (lr s.length)) ∧ PTree.get I le' = some (.Vlong (lr i)))
      (J := fun v t e' le' m' => e' = empty_env ∧ ∃ i, v = s.length - i ∧ i < s.length ∧ Io t ((ints s).take (i + 1)) [] ∧ Filled m' b s (i + 1) ∧
        PTree.get S le' = some (.Vptr b Ptrofs.zero) ∧ PTree.get N le' = some (.Vlong (lr s.length)) ∧ PTree.get I le' = some (.Vlong (lr i))) ?_ ?_
      (n := s.length) ⟨rfl, 0, by simp, by simp, by simpa using Io.nil, filled_zero hfresh, ?_, ?_, temps_gss _ _ _⟩
    · rintro v t e' le' m' ⟨rfl, i, rfl, hi, hio, hf, gs, gn, gi⟩
      apply wp_seq
      refine wp_cond (by omega) hi gi gn (fun hlt => ?_) (fun he => ?_)
      · have hx := byte_lt s i
        apply wp_seq; apply wp_seq; apply wp_skip
        refine wp_named ⟨_, sym_read, fun_read⟩ (read_ok (byte s i)) rfl (vargs := []) rfl ⟨rfl, by omega⟩ ?_
        rintro tr v m'' ⟨hio', rfl, rfl⟩
        obtain ⟨m2, hst, hf2⟩ := filled_store hf hlt
        refine wp_assign (loc := b) (ofs := plus Ptrofs.zero i) (bf := .Full) (v2 := .Vlong (lr (byte s i)))
          (v := .Vint (ir (byte s i))) (m' := m2) ?_ (temps_gss _ _ _) ?_ ?_ ?_
        · have e1 : PTree.get S (set_opttemp (some (idOf 74)) (.Vlong (lr (byte s i))) le') = some (.Vptr b Ptrofs.zero) := by
            rw [← gs]; exact temps_gso _ _ (by decide)
          have e2 : PTree.get I (set_opttemp (some (idOf 74)) (.Vlong (lr (byte s i))) le') = some (.Vlong (lr i)) := by
            rw [← gi]; exact temps_gso _ _ (by decide)
          simp only [Exec.evalLvalue, Exec.evalExpr, e1, e2, typeof, Exec.add_pul]; rfl
        · show some (val.Vint (Lib.Integers.Int.zero_ext (zOfInt 8) (Lib.Integers.Int.repr (Lib.Integers.Int64.unsigned (lr (byte s i)))))) = _
          rw [show Lib.Integers.Int.repr (Lib.Integers.Int64.unsigned (lr (byte s i))) = ir (byte s i) from bv32_inj.1 (by
            rw [bv32_repr, intOfZ_Int64_unsigned, lr_nat _ (by omega), bv32_ir]), zext8 _ hx]
        · show Mem.store .Mint8unsigned m'' b (Ptrofs.unsigned (plus Ptrofs.zero i)) _ = _
          rw [plus_zero i (by omega)]; exact hst
        · refine ⟨rfl, i, rfl, hlt, ?_, hf2, ?_, ?_, ?_⟩
          · rw [getD_ints s i hlt]
            simpa only [E0_append, append_E0, List.append_nil] using hio.app hio'
          · rw [← gs]; exact temps_gso _ _ (by decide)
          · rw [← gn]; exact temps_gso _ _ (by decide)
          · rw [← gi]; exact temps_gso _ _ (by decide)
      · -- after the loop
        subst he
        have hio : Io t (ints s) [] := by rwa [List.take_of_length_le (by simp)] at hio
        have hm : Bytes m' b Ptrofs.zero s := fun j hj => by
          show Mem.load _ _ _ (Ptrofs.unsigned (plus Ptrofs.zero j)) = _
          rw [plus_zero j (by omega)]; exact hf.load j hj
        apply wp_seq
        refine wp_readS c hc fun t2 h2 => ?_
        apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
        refine wp_named ⟨_, sym_u16, fun_u16⟩ (u16_ok has_step b Ptrofs.zero s) rfl
          (vargs := [.Vptr b Ptrofs.zero, .Vlong (lr s.length)]) ?_ ⟨rfl, hm, by omega⟩ ?_
        · simp (config := {decide := true}) only [Exec.evalExprlist, Exec.evalExpr, temps_gso, gs, gn]; rfl
        rintro t v m'' ⟨rfl, rfl, rfl⟩
        refine wp_writeS (units s) (by omega) (temps_gss _ _ _) fun t3 h3 => ?_
        apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
        refine wp_named ⟨_, sym_byte, fun_byte⟩ (byte_ok has_step b Ptrofs.zero s c) rfl
          (vargs := [.Vptr b Ptrofs.zero, .Vlong (lr s.length), .Vlong (lr c)]) ?_ ⟨rfl, hm, by omega, by omega⟩ ?_
        · simp (config := {decide := true}) only [Exec.evalExprlist, Exec.evalExpr, set_opttemp, temps_gso, temps_gss, gs, gn]; rfl
        rintro t v m'' ⟨rfl, rfl, rfl⟩
        refine wp_writeS (byteOf s c) (by omega) (temps_gss _ _ _) fun t4 h4 => ?_
        apply wp_seq; apply wp_skip
        apply wp_return_some_eval
        simp only [Exec.evalExpr, typeof, prog.fn.main.fn_return_eq, Exec.cast_ii, free_empty]
        refine ⟨rfl, ?_⟩
        have := h1.app (hio.app (h2.app (h3.app h4)))
        simpa only [seqPost, Post.after, E0_append, append_E0, trace_append_assoc, List.nil_append, List.append_nil, List.cons_append, List.singleton_append, List.append_assoc] using this
    · rintro v t e' le' m' ⟨rfl, i, rfl, hi, hio, hf, gs, gn, gi⟩
      apply wp_seq; apply wp_skip
      refine wp_set (v := .Vlong (lr ((i + 1 : Nat) : Int))) ?_ ⟨s.length - (i + 1), by omega, rfl, i + 1, rfl, by omega, ?_, hf, ?_, ?_, temps_gss _ _ _⟩
      · simp only [Exec.evalExpr, gi, typeof, Exec.add_li, signed_ir (show InInt 1 by omega), lr_add]; rfl
      · simpa only [E0_append, append_E0] using hio
      · rw [← gs]; exact temps_gso _ _ (by decide)
      · rw [← gn]; exact temps_gso _ _ (by decide)
    · simp (config := {decide := true}) only [temps_gso, temps_gss]
    · simp (config := {decide := true}) only [set_opttemp, temps_gso, temps_gss]

end Homeros
