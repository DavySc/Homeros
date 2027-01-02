import HomerosProof.QBatch
import HomerosProof.Fixed

/-! # A batch for SQL Server, from its specification to x86-64 assembly

`main` (at the end of c/sq.c) is told a connection and a batch and sends it with `tds_batch`.  `batch_asm`: whatever assembly the compiler
makes of src/sql/tds_send.c with that `main`, what it asks of the connection is the batch's packets and nothing else. -/

namespace Homeros.Reader.Sq

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Smallstep CompCert4Lean.Common.Behaviors
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source
open Homeros.Tds (request server_gets part_none message batch)
open Homeros.Reader.Sv (retI wp_retI ld8)

variable {xi : ExternalCalls} {ge : genv}

abbrev varsQ : List (ident × type) := sq.fn.main.fn_vars
abbrev tP : type := tptr tTds
kernel_rfl mainQ_body : sq.body.main = .Ssequence (.Ssequence (skip1 (.Scall none (.Evar (idOf 145) (tfun [tptr tP, tptr cp] .Tvoid)) [.Eaddrof (.Evar (idOf 127) tP) (tptr tP), .Eaddrof (.Evar (idOf 143) cp) (tptr cp)]))
  (.Ssequence (skip1 (.Scall (some (idOf 166)) (.Evar (idOf 144) (tfun [tP, cp] tint)) [.Evar (idOf 127) tP, .Evar (idOf 143) cp])) (.Sreturn (some (tmp 166 tint))))) (retI 0)

/-- The world: from the program's start (`init`) it makes a connection, of which `hist` was asked till then, in the state `st`, with packets of `pkt` bytes and the
transaction `txn`; and it gives the text `z`. -/
def ToldQ (A : Out xi) (ge : genv) (tb : block) (st pkt txn : Nat) (zb : block) (z : List UInt8) (hist : List Act) (init : mem → Prop) : Prop := ∀ V : ident → block, Calls xi ge (idOf 145) [tptr tP, tptr cp] .Tvoid
  { pre := fun args m => args = [.Vptr (V (idOf 127)) (ofs 0), .Vptr (V (idOf 143)) (ofs 0)] ∧ ∃ m₀ e, init m₀ ∧ Lcl ge m₀ varsQ e m V
    post := fun _ m t _ m' => A.acts t = hist ∧ Only (fun _ _ => True) m m' ∧ ld8 m' (V (idOf 127)) (.Vptr tb (ofs 0)) ∧ ld8 m' (V (idOf 143)) (.Vptr zb (ofs 0)) ∧
      (∀ x ∈ varsQ, V x.1 ≠ tb ∧ ¬ A.own m' (V x.1)) ∧ (batchSpec A tb st pkt txn zb z).pre [.Vptr tb (ofs 0), .Vptr zb (ofs 0)] m' }

/-- What the whole run did: it asked `A.acts t2` of the connection, and ended with `r`. -/
def Did (A : Out xi) (st pkt txn : Nat) (z : List UInt8) (hist : List Act) (t : trace) (r : Lib.Integers.int) : Prop :=
  ∃ t1 t2, t = t1 ++ t2 ∧ A.acts t1 = hist ∧ ((st ≠ 3 ∧ r = ir (-1) ∧ A.acts t2 = []) ∨ (st = 3 ∧ ∃ ok : Bool, Went A (request pkt txn z) ok t2 ∧ r = ir (if ok then 0 else -1)))

theorem mainQ_ok (A : Out xi) {tb : block} {st pkt txn : Nat} {zb : block} {z : List UInt8} {hist : List Act} {init : mem → Prop} (told : ToldQ A ge tb st pkt txn zb z hist init)
    (B : Calls xi ge (idOf 144) [tP, cp] tint (batchSpec A tb st pkt txn zb z)) :
    Satisfies xi ge (.Internal sq.fn.main) { pre := fun args m => args = [] ∧ init m, post := fun _ _ t v _ => ∃ r, v = .Vint r ∧ Did A st pkt txn z hist t r } := by
  refine framed (by decide) (by decide) (by decide) ?_
  rintro args m₀ ⟨rfl, hi⟩
  refine ⟨_, rfl, fun e m₁ V L0 => ?_⟩
  have h1 : (idOf 127, tP) ∈ varsQ := by decide
  have h2 : (idOf 143, cp) ∈ varsQ := by decide
  have ev : ∀ {i : Nat} {t : type} {v : val} {le m}, (idOf i, t) ∈ varsQ → access_mode t = .By_value .Mint64 → ld8 m (V (idOf i)) v → Exec.evalExpr ge e le m (.Evar (idOf i) t) = some v := fun h hc hl => by
    simp only [Exec.evalExpr, Homeros.Reader.lval_var (L0.get _ h)]
    simp only [Exec.derefLoc, hc]; exact hl
  rw [sq.fn.main.fn_body_eq, mainQ_body]
  apply wp_seq; apply wp_seq
  refine wp_calls (told V) (L0.none _ (by decide)) (argsC (Homeros.Reader.eval_addr (L0.get _ h1)) rfl (args1 (Homeros.Reader.eval_addr (L0.get _ h2)) rfl)) ⟨rfl, m₀, e, hi, L0⟩ ?_
  rintro t1 v1 m1 ⟨a1, w1, l1, l2, hv, hp⟩
  apply wp_seq
  refine wp_calls B (L0.none _ (by decide)) (argsC (ev h1 rfl l1) rfl (args1 (ev h2 rfl l2) rfl)) hp ?_
  rintro t2 v m2 ⟨s2, hr⟩
  obtain ⟨m3, hf, -, -⟩ := Homeros.leave' L0.ent m2 fun i b t hi => by
    obtain ⟨x, hx, rfl, rfl⟩ : ∃ x ∈ varsQ, V x.1 = b ∧ x.2 = t := by
      by_cases hx : i ∈ varsQ.map Prod.fst
      · obtain ⟨x, hx', rfl⟩ := List.mem_map.1 hx
        rw [L0.get x hx'] at hi; cases hi; exact ⟨x, hx', rfl, rfl⟩
      · rw [L0.none i hx] at hi; cases hi
    intro o ho
    have hp := w1.perm _ _ _ _ (L0.own x hx o ho)
    exact s2.thru.perm _ _ _ _ (Mem.perm_valid_block _ _ _ _ _ hp) (fun q => q.elim (hv x hx).2 id) hp
  obtain ⟨r, rfl, hd⟩ : ∃ r, v = .Vint r ∧ ((st ≠ 3 ∧ r = ir (-1) ∧ A.acts t2 = []) ∨ (st = 3 ∧ ∃ ok : Bool, Went A (request pkt txn z) ok t2 ∧ r = ir (if ok then 0 else -1))) := by
    rcases hr with ⟨h, rfl, a, -⟩ | ⟨h, ok, w, rfl, -⟩
    · exact ⟨_, rfl, .inl ⟨h, rfl, a⟩⟩
    · exact ⟨_, rfl, .inr ⟨h, ok, w, rfl⟩⟩
  exact wp_retT (eval_tmp (Homeros.Reader.Sv.opt_gss' _ _ _)) rfl rfl ⟨m3, hf, r, rfl, t1, t2, by show _ ++ (_ ++ E0) = _; rw [append_E0], a1, hd⟩

#print axioms mainQ_ok

/-! ## The functions of the unit, each as the others take it -/

/-- What tds_send.c asks of the functions outside it. -/
structure OutsideQ (xi : ExternalCalls) where
  A : Out xi
  K : Asks A sge

kernel_rfl s84 : Genv.find_symbol sge.genv_genv (idOf 84) = some (bl 68)
kernel_rfl f84 : Genv.find_funct sge.genv_genv (.Vptr (bl 68) Ptrofs.zero) = some (.Internal sq.fn.grow)
kernel_rfl s86 : Genv.find_symbol sge.genv_genv (idOf 86) = some (bl 69)
kernel_rfl f86 : Genv.find_funct sge.genv_genv (.Vptr (bl 69) Ptrofs.zero) = some (.Internal sq.fn.str_add)
kernel_rfl s100 : Genv.find_symbol sge.genv_genv (idOf 100) = some (bl 74)
kernel_rfl f100 : Genv.find_funct sge.genv_genv (.Vptr (bl 74) Ptrofs.zero) = some (.Internal sq.fn.str_free)
kernel_rfl s117 : Genv.find_symbol sge.genv_genv (idOf 121) = some (bl 81)
kernel_rfl f117 : Genv.find_funct sge.genv_genv (.Vptr (bl 81) Ptrofs.zero) = some (.Internal sq.fn.uni_len)
kernel_rfl s119 : Genv.find_symbol sge.genv_genv (idOf 123) = some (bl 83)
kernel_rfl f119 : Genv.find_funct sge.genv_genv (.Vptr (bl 83) Ptrofs.zero) = some (.Internal sq.fn.dec)
kernel_rfl s120 : Genv.find_symbol sge.genv_genv (idOf 124) = some (bl 84)
kernel_rfl f120 : Genv.find_funct sge.genv_genv (.Vptr (bl 84) Ptrofs.zero) = some (.Internal sq.fn.uni_cp)
kernel_rfl s133 : Genv.find_symbol sge.genv_genv (idOf 135) = some (bl 90)
kernel_rfl f133 : Genv.find_funct sge.genv_genv (.Vptr (bl 90) Ptrofs.zero) = some (.Internal sq.fn.uni_put16)
kernel_rfl s136 : Genv.find_symbol sge.genv_genv (idOf 138) = some (bl 93)
kernel_rfl f136 : Genv.find_funct sge.genv_genv (.Vptr (bl 93) Ptrofs.zero) = some (.Internal sq.fn.tds_send)
kernel_rfl s137 : Genv.find_symbol sge.genv_genv (idOf 139) = some (bl 94)
kernel_rfl f137 : Genv.find_funct sge.genv_genv (.Vptr (bl 94) Ptrofs.zero) = some (.Internal sq.fn.tds_le)
kernel_rfl s141 : Genv.find_symbol sge.genv_genv (idOf 142) = some (bl 95)
kernel_rfl f141 : Genv.find_funct sge.genv_genv (.Vptr (bl 95) Ptrofs.zero) = some (.Internal sq.fn.tds_utf16)
kernel_rfl s143 : Genv.find_symbol sge.genv_genv (idOf 144) = some (bl 96)
kernel_rfl f143 : Genv.find_funct sge.genv_genv (.Vptr (bl 96) Ptrofs.zero) = some (.Internal sq.fn.tds_batch)
kernel_rfl sM : Genv.find_symbol sge.genv_genv sq.locals.prog_main = some (bl 98)
kernel_rfl fM : Genv.find_funct_ptr sge.genv_genv (bl 98) = some (.Internal sq.fn.main)
kernel_rfl z8 : sizeof sge.genv_cenv (tarray tschar 8) = zOfInt 8
kernel_rfl z4 : sizeof sge.genv_cenv (tarray tushort 2) = zOfInt 4
kernel_rfl zP : sizeof sge.genv_cenv (tarray tschar 32768) = zOfInt 32768

theorem batch_fn (E : OutsideQ xi) (tb : block) (st pkt txn : Nat) (zb : block) (z : List UInt8) : Calls xi sge (idOf 144) [tP, cp] tint (batchSpec E.A tb st pkt txn zb z) :=
  have grow : ∀ tb b d s n, Calls xi sge (idOf 84) [tptr tStr, tulong] tint (growSpec E.A tb b d s n) := fun tb b d s n => ⟨_, _, s84, f84, rfl, grow_ok slay E.K tb b d s n⟩
  have add : Adds E.A sge := fun tb b d s pb po x => ⟨_, _, s86, f86, rfl, add_ok slay E.K grow tb b d s pb po x⟩
  have le : Lows E.A sge := fun tb b d s v n => ⟨_, _, s137, f137, rfl, le_ok add tb b d s v n z8⟩
  have len : Lens xi sge := fun b s i => ⟨_, _, s117, f117, rfl, len_ok b s i⟩
  have cp : Cps xi sge := fun b s i => ⟨_, _, s120, f120, rfl, cp_ok len (fun b s i => ⟨_, _, s119, f119, rfl, dec_ok b s i⟩) b s i⟩
  ⟨_, _, s143, f143, rfl, batch_ok slay le (fun tb b d s zb z => ⟨_, _, s141, f141, rfl, u16_ok E.K le cp (fun b c => ⟨_, _, s133, f133, rfl, put_ok b c⟩) len z4 tb b d s zb z⟩)
    (fun tb ty pkt sb s => ⟨_, _, s136, f136, rfl, tsend_ok slay E.K zP tb ty pkt sb s⟩) (fun tb b d s => ⟨_, _, s100, f100, rfl, sfree_ok slay E.K tb b d s⟩) tb st pkt txn zb z⟩

/-! ## What the server makes of it -/

/-- The bytes given to the connection, in order. -/
def wire (l : List Act) : List UInt8 := l.flatMap fun | .put s => s | _ => []

theorem wire_put (p : List (List UInt8)) (l : List Act) : wire (p.map .put ++ l) = p.flatten ++ wire l := by
  induction p with
  | nil => rfl
  | cons a p ih => simp only [wire, List.map_cons, List.cons_append, List.flatMap_cons, List.flatten_cons, List.append_assoc] at ih ⊢; rw [ih]

/-- **The server and a batch.**  When `tds_batch` says 0, a server that reads as [MS-TDS] says finds on the connection one batch, in the transaction `txn`, its text `s` character
for character, and nothing behind it.  When it says -1 the server found no whole batch and has nothing to run, or the batch is all there and only then the connection failed:
then nobody can know whether it ran (sql.c names such a batch). -/
theorem went_server (A : Out xi) {pkt txn : Nat} {s : List Char} {ok : Bool} {t : trace} (h1 : 512 ≤ pkt) (h2 : pkt ≤ 32767) (h3 : txn < 2 ^ 64) (h : Went A (request pkt txn (s.flatMap String.utf8EncodeChar)) ok t) :
    (∃ n body, message n (wire (A.acts t)) = some (1, body, []) ∧ batch body = some (txn, s) ∧ (ok = false → ∃ l, A.acts t = l ++ [.flush false])) ∨ ok = false ∧ ∀ n, message n (wire (A.acts t)) = none := by
  obtain ⟨body, hm, hb⟩ := server_gets pkt txn s [] h1 h2 h3
  cases ok with
  | true =>
    have h : A.acts t = _ ++ [Act.flush true] := h
    exact .inl ⟨_, body, by rw [h, wire_put]; exact hm, hb, nofun⟩
  | false =>
    rcases (h : _ ∨ _) with ⟨p, hp, hne, h | h⟩ | h
    · exact .inr ⟨rfl, fun n => by rw [h, show p.map Act.put = p.map Act.put ++ [] by simp, wire_put]; simpa [wire] using part_none (pkt - 8) 1 1 _ p n (by omega) (by omega) (by omega) hp hne⟩
    · exact .inr ⟨rfl, fun n => by rw [h, wire_put]; simpa [wire] using part_none (pkt - 8) 1 1 _ p n (by omega) (by omega) (by omega) hp hne⟩
    · exact .inl ⟨_, body, by rw [h, wire_put]; exact hm, hb, fun _ => ⟨_, h⟩⟩

#print axioms went_server

/-! ## The machine code -/

theorem qbackward (xi : ExternalCalls) (tp : X86.Asm.program) (hc : Build.compile sq.fresh sq.program = .ok tp) : backward_simulation (Homeros.LX xi sq.locals) (X86.Asm.semantics Build.config xi tp) := by
  have hcomp : Driver.Compiler.transf_c_program false Build.config (Prototype.selectionFor Build.config)
      Build.inlining (Allocator.regalloc Build.config .empty) Prototype.enumeration (Source.freshContext sq.fresh) sq.program = .OK tp := by
    unfold Build.compile at hc
    split at hc
    · cases hc; assumption
    · cases hc
  exact Driver.Compiler.transf_c_program_clight_correct false Build.config _ _ _ _ _ xi _ _ _ tp hcomp
    sq.clight_eq (sq.locals_eq Build.config.options Build.config.x86_64ABI Build.config.relocation)

def StartQ (m : mem) : Prop := Genv.init_mem (program_of_program sq.locals) = some m
kernel_rfl qinit : (Genv.init_mem (program_of_program sq.locals)).isSome = true
kernel_rfl qvols : (sq.locals.prog_defs.all fun d => match d.2 with | .Gfun _ => true | .Gvar v => !v.gvar_volatile) = true

theorem qcalm : Homeros.Calm sq.locals := by
  intro b
  unfold Genv.block_is_volatile
  split
  · rfl
  · rename_i gv h
    obtain ⟨id, hm⟩ := Genv.find_def_inversion _ _ _ _ _ ((Genv.find_var_info_iff _ _ _ _ _).1 h)
    have := List.all_eq_true.1 qvols _ hm
    simpa using this

theorem qstar {xi : ExternalCalls} {s s' : state} {t : trace} (h : Steps xi sge s t s') : Homeros.XStar xi sq.locals s t s' := by
  induction h with
  | refl s => exact .star_refl s
  | step hs _ ih => exact .star_step _ _ _ _ _ _ hs ih rfl

/-- **The batch's promise, of the machine code.**  Whatever connection in whatever state the program is told, and whatever text: it ends, and what it asked of the connection is `Did`:
in any state but "ready" nothing, and -1; else the packets of `request pkt txn z`, each whole and in order and nothing else, then that the queue goes out, and 0; or a part of these, and -1.
`went_server` says what a server makes of them. -/
theorem batch_asm {xi : ExternalCalls} (hF : Homeros.Fixed xi) (E : OutsideQ xi) {tb : block} {st pkt txn : Nat} {zb : block} {z : List UInt8} {hist : List Act} (T : ToldQ E.A sge tb st pkt txn zb z hist StartQ)
    (tp : X86.Asm.program) (ht : Build.compile sq.fresh sq.program = .ok tp) :
    ∃ t r, Did E.A st pkt txn z hist t r ∧ ∀ beh, program_behaves (X86.Asm.semantics Build.config xi tp) beh → beh = .Terminates t r := by
  obtain ⟨m₀, hm⟩ := Option.isSome_iff_exists.1 qinit
  obtain ⟨t, v, m', hst, r, rfl, hs⟩ := mainQ_ok E.A T (batch_fn E tb st pkt txn zb z) [] m₀ ⟨rfl, hm⟩ .Kstop trivial
  exact ⟨t, r, hs, Homeros.binary_one hF qcalm (qbackward xi tp ht) (.intro _ _ m₀ hm sM fM rfl) (qstar hst) (.intro _ m')⟩

#print axioms batch_asm

end Homeros.Reader.Sq
