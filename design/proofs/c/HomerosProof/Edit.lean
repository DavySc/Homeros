import HomerosProof.Take
import HomerosProof.Hash

/-! # `replay`: one edit record (src/file/journal.c) -/

namespace Homeros.Reader

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

/-! ## The body, in pieces -/

abbrev tText : type := .Tstruct jr.id.Text at0
abbrev tId : type := .Tstruct (idOf 8) at0
abbrev xr : expr := .Evar R tRd
abbrev pX : expr := .Efield xr FP (tptr tschar)
abbrev nX : expr := .Efield xr N tulong
abbrev kX : expr := .Efield xr FK tint
abbrev VE := jr.id.e
abbrev VST := jr.id.st
abbrev VS := jr.id.s
abbrev eA : expr := .Evar VE (tarray tulong 3)
abbrev eX (k : Int) : expr := .Ederef (.Ebinop .Oadd eA (ci k tint) (tptr tulong)) tulong
abbrev AT := jr.id.at
abbrev INS := jr.id.ins
abbrev TP := jr.id.t
abbrev tX : expr := .Ederef (.Etempvar TP (tptr (tptr tText))) (tptr tText)
abbrev tmp (t : Nat) (ty : type) : expr := .Etempvar (idOf t) ty
abbrev atT : expr := .Etempvar AT (tptr tschar)
abbrev insT : expr := .Etempvar INS (tptr tschar)

abbrev skip1 (s : statement) : statement := .Ssequence .Sskip s
/-- `if (a || b) return ...`, as the front end writes it, `t` holding the `||`. -/
abbrev orS (t : Nat) (a b : expr) : statement := .Sifthenelse a (.Sset (idOf t) (ci 1 tint)) (skip1 (.Sset (idOf t) (.Ecast b tbool)))
abbrev thenRet (t : Nat) (r : expr) : statement := .Sifthenelse (tmp t tint) (skip1 (.Sreturn (some r))) .Sskip
abbrev takeS (out n : expr) : statement := skip1 (.Scall none (.Evar jr.id.take (tfun [tptr tRd, tptr .Tvoid, tulong] .Tvoid)) [.Eaddrof xr (tptr tRd), out, n])
abbrev lenS (t : Nat) : statement := skip1 (.Scall (some (idOf t)) (.Evar jr.id.text_len (tfun [tptr tText] tulong)) [tX])

abbrev atS : statement := skip1 (.Sset AT pX)
abbrev take3 : statement := takeS eA (.Esizeof (tarray tulong 3) tulong)
abbrev takeSt : statement := takeS (.Eaddrof (.Evar VST tuint) (tptr tuint)) (ci 4 tint)
abbrev shortS : statement := .Ssequence (skip1 (orS 227 (.Eunop .Onotbool kX tint) (.Ebinop .Ogt (eX 2) nX tint))) (thenRet 227 (ci 0 tint))
abbrev insS : statement := skip1 (.Sset INS pX)
abbrev advP : statement := skip1 (.Sassign pX (.Ebinop .Oadd pX (eX 2) (tptr tschar)))
abbrev advN : statement := skip1 (.Sassign nX (.Ebinop .Osub nX (.Ecast (eX 2) tulong) tulong))
abbrev takeSum : statement := takeS (.Eaddrof (.Evar VS tuint) (tptr tuint)) (ci 4 tint)
abbrev sumS : statement := .Ssequence (skip1 (.Sifthenelse (.Eunop .Onotbool kX tint) (.Sset (idOf 228) (ci 1 tint))
  (.Ssequence (skip1 (.Scall (some (idOf 229)) (.Evar jr.id.str_hash (tfun [tuint, tptr .Tvoid, tulong] tuint))
      [ci 2166136261 tuint, atT, .Ecast (.Ebinop .Osub (.Ebinop .Osub pX (ci 4 tint) (tptr tschar)) atT tlong) tulong]))
    (.Sset (idOf 228) (.Ecast (.Ebinop .One (.Evar VS tuint) (tmp 229 tuint) tint) tbool))))) (thenRet 228 (ci 0 tint))
abbrev fitS : statement := .Ssequence (.Ssequence (lenS 230) (.Sifthenelse (.Ebinop .Ogt (eX 0) (tmp 230 tulong) tint) (.Sset (idOf 231) (ci 1 tint))
  (.Ssequence (lenS 232) (.Sset (idOf 231) (.Ecast (.Ebinop .Ogt (eX 1) (.Ebinop .Osub (tmp 232 tulong) (eX 0) tulong) tint) tbool))))) (thenRet 231 (ci 0 tint))
abbrev applyS : statement := .Ssequence (.Ssequence (skip1 (.Scall (some (idOf 233)) (.Evar jr.id.text_delete (tfun [tptr tText, tulong, tulong] tint))
    [tX, .Ecast (eX 0) tulong, .Ecast (eX 1) tulong])) (.Sifthenelse (tmp 233 tint) (.Sset (idOf 234) (ci 1 tint))
  (.Ssequence (skip1 (.Scall (some (idOf 235)) (.Evar jr.id.text_insert (tfun [tptr tText, tulong, tptr tschar, tulong] tint))
    [tX, .Ecast (eX 0) tulong, insT, .Ecast (eX 2) tulong])) (.Sset (idOf 234) (.Ecast (tmp 235 tint) tbool))))) (thenRet 234 (.Eunop .Oneg (ci 1 tint) tint))
abbrev stateS : statement := skip1 (.Sassign (.Ederef (.Etempvar jr.id.state (tptr tuint)) tuint) (.Evar VST tuint))

abbrev editS : statement := .Ssequence atS (.Ssequence take3 (.Ssequence takeSt (.Ssequence shortS (.Ssequence insS (.Ssequence advP
  (.Ssequence advN (.Ssequence takeSum (.Ssequence sumS (.Ssequence fitS (.Ssequence applyS stateS))))))))))

abbrev isBase : statement := .Ssequence (skip1 (.Sifthenelse (.Eunop .Onotbool tX tint) (.Sset (idOf 225) (ci 1 tint))
    (skip1 (.Sifthenelse (.Ebinop .Oge nX (ci 8 tint) tint)
      (.Ssequence (.Ssequence (skip1 (.Scall (some (idOf 226)) (.Evar jr.id.memcmp (tfun [tptr .Tvoid, tptr .Tvoid, tulong] tint))
          [pX, .Evar jr.id.MAGIC (tarray tschar 8), ci 7 tint])) (.Sset (idOf 225) (.Ecast (.Eunop .Onotbool (tmp 226 tint) tint) tbool)))
        (.Sset (idOf 225) (.Ecast (tmp 225 tint) tbool)))
      (skip1 (.Sset (idOf 225) (.Ecast (ci 0 tint) tbool)))))))
  (.Sifthenelse (tmp 225 tint)
    (.Ssequence (.Ssequence (skip1 (.Scall (some (idOf 224)) (.Evar jr.id.replay_base
          (tfun [tptr tRd, tptr tschar, tptr (tptr tText), tptr tuint, tptr tId] tint))
          [.Eaddrof xr (tptr tRd), .Etempvar jr.id.file (tptr tschar), .Etempvar TP (tptr (tptr tText)), .Etempvar jr.id.state (tptr tuint), .Etempvar jr.id.id (tptr tId)]))
        (.Sset jr.id.k (tmp 224 tint)))
      (.Ssequence (skip1 (.Sifthenelse (.Ebinop .Ole (.Etempvar jr.id.k tint) (ci 0 tint) tint) (skip1 (.Sreturn (some (.Etempvar jr.id.k tint)))) .Sskip)) .Scontinue))
    .Sskip)
abbrev endS : statement := skip1 (.Sassign (.Ederef (.Etempvar jr.id.end (tptr tulong)) tulong)
  (.Ecast (.Ebinop .Osub pX (.Etempvar jr.id.b (tptr tschar)) tlong) tulong))

kernel_rfl replay_body : jr.body.replay = .Ssequence (skip1 (.Sassign pX (.Etempvar jr.id.b (tptr tschar))))
  (.Ssequence (skip1 (.Sassign nX (.Etempvar N tulong))) (.Ssequence (skip1 (.Sassign kX (ci 1 tint)))
    (.Sloop (.Ssequence (.Ssequence .Sskip .Sskip) (.Ssequence isBase editS)) endS)))

/-! ## Local variables -/

variable {xi : ExternalCalls} {ge : genv}

/-- `replay`'s variables that live in memory, and nothing else. -/
structure Locals (e : env) (rb eb stb zb : block) : Prop where
  r : PTree.get R e = some (rb, tRd)
  arr : PTree.get VE e = some (eb, tarray tulong 3)
  st : PTree.get VST e = some (stb, tuint)
  s : PTree.get VS e = some (zb, tuint)
  none : ∀ i, i ∉ [R, VE, VST, VS] → PTree.get i e = none

theorem lval_var {e : env} {i : ident} {t : type} {b : block} (h : PTree.get i e = some (b, t)) :
    Exec.lvalOfVar ge e i t = some (b, ofs 0, .Full) := by
  simp only [Exec.lvalOfVar, h, ite_true]; rfl

theorem eval_addr {e : env} {le : temp_env} {m : mem} {i : ident} {t : type} {b : block} (h : PTree.get i e = some (b, t)) :
    Exec.evalExpr ge e le m (.Eaddrof (.Evar i t) (tptr t)) = some (.Vptr b (ofs 0)) := by
  simp only [Exec.evalExpr, Exec.evalLvalue, lval_var h]

theorem eval_var {e : env} {le : temp_env} {m : mem} {i : ident} {b : block} (h : PTree.get i e = some (b, tuint)) :
    Exec.evalExpr ge e le m (.Evar i tuint) = Mem.load .Mint32 m b (zOfInt (0 : Nat)) := by
  simp only [Exec.evalExpr, lval_var h]; rfl

theorem isRd_var {e : env} {le : temp_env} {m : mem} {b : block} (h : PTree.get R e = some (b, tRd)) :
    IsRd ge e le m xr b 0 := ⟨rfl, by simp only [Exec.evalExpr, lval_var h]; rfl⟩

theorem eval_arr {e : env} {le : temp_env} {m : mem} {b : block} (h : PTree.get VE e = some (b, tarray tulong 3)) :
    Exec.evalExpr ge e le m eA = some (.Vptr b (ofs 0)) := by
  simp only [Exec.evalExpr, lval_var h]; rfl

theorem eval_eX {e : env} {le : temp_env} {m : mem} {b : block} (h : PTree.get VE e = some (b, tarray tulong 3)) (k : Nat) (hk : k < 3) :
    Exec.evalExpr ge e le m (eX k) = Mem.load .Mint64 m b (zOfInt (8 * k : Nat)) := by
  have hb : Exec.evalExpr ge e le m (.Ebinop .Oadd eA (ci k tint) (tptr tulong)) = some (.Vptr b (ofs (8 * k))) := by
    refine eval_bin (eval_arr h) (w := .Vint (ir k)) (by simp only [Exec.evalExpr]) ?_
    match k, hk with
    | 0, _ => rfl
    | 1, _ => rfl
    | 2, _ => rfl
  simp only [Exec.evalExpr] at hb ⊢
  simp only [hb]
  show Mem.load _ _ _ (Ptrofs.unsigned _) = _
  rw [unsigned_ofs (by omega)]

/-! ## Calls -/

/-- `id` names a function that does what `S` says. -/
structure Calls (xi : ExternalCalls) (ge : genv) (id : ident) (targs : List type) (tres : type) (S : FunSpec) : Prop where
  ex : ∃ b fd, Genv.find_symbol ge.genv_genv id = some b ∧ Genv.find_funct ge.genv_genv (.Vptr b Ptrofs.zero) = some fd ∧
    type_of_fundef fd = tfun targs tres ∧ Satisfies xi ge fd S

theorem wp_callB {f : function} {optid : Option ident} {id : ident} {S : FunSpec} {Q : Post} {e : env} {le : temp_env}
    {m : mem} {targs : List type} {tres : type} {al : List expr} {vargs : List val} (hn : Calls xi ge id targs tres S)
    (he : PTree.get id e = none) (hargs : Exec.evalExprlist ge e le m al targs = some vargs) (hpre : S.pre vargs m)
    (h : ∀ t v m', S.post vargs m t v m' → Q.normal t e (set_opttemp optid v le) m') :
    Wp xi ge f (.Scall optid (.Evar id (tfun targs tres)) al) Q e le m := by
  obtain ⟨b, fd, hsym, hfun, hty, hS⟩ := hn.ex
  refine wp_call (vf := .Vptr b Ptrofs.zero) (vargs := vargs) fd S hS rfl ?_ hargs hfun hty hpre h
  simp only [Exec.evalExpr, Exec.lvalOfVar, he, hsym]; rfl

theorem wp_calls {f : function} {optid : Option ident} {id : ident} {S : FunSpec} {Q : Post} {e : env} {le : temp_env}
    {m : mem} {targs : List type} {tres : type} {al : List expr} {vargs : List val} (hn : Calls xi ge id targs tres S)
    (he : PTree.get id e = none) (hargs : Exec.evalExprlist ge e le m al targs = some vargs) (hpre : S.pre vargs m)
    (h : ∀ t v m', S.post vargs m t v m' → Q.normal t e (set_opttemp optid v le) m') :
    Wp xi ge f (skip1 (.Scall optid (.Evar id (tfun targs tres)) al)) Q e le m := by
  apply wp_seq; apply wp_skip; exact wp_callB hn he hargs hpre h

theorem args1 {e le m a t v w} (h : Exec.evalExpr ge e le m a = some v) (hc : sem_cast v (typeof a) t m = some w) :
    Exec.evalExprlist ge e le m [a] [t] = some [w] := by simp only [Exec.evalExprlist, h, hc]
theorem argsC {e le m a t v w l ts vs} (h : Exec.evalExpr ge e le m a = some v) (hc : sem_cast v (typeof a) t m = some w)
    (hl : Exec.evalExprlist ge e le m l ts = some vs) : Exec.evalExprlist ge e le m (a :: l) (t :: ts) = some (w :: vs) := by
  simp only [Exec.evalExprlist, h, hc, hl]

abbrev takeFn (xi : ExternalCalls) (ge : genv) : Prop := ∀ rb ro sb so s k ob o n,
  Calls xi ge jr.id.take [tptr tRd, tptr .Tvoid, tulong] .Tvoid (takeSpec rb ro sb so s k ob o n)

/-- `take(&r, out, n)`. -/
theorem wp_takeS {f : function} {Q : Post} {e : env} {le : temp_env} {m : mem} {rb eb stb zb jb ob : block} {so n : Nat}
    {s : List UInt8} {k : Bool} {out sz : expr} {vo vn : val} (ht : takeFn xi ge) (hv : Locals e rb eb stb zb)
    (hr : Rd m rb 0 jb so s k) (ho : Exec.evalExpr ge e le m out = some vo) (hoc : sem_cast vo (typeof out) (tptr .Tvoid) m = some (.Vptr ob (ofs 0)))
    (hn : Exec.evalExpr ge e le m sz = some vn) (hnc : sem_cast vn (typeof sz) tulong m = some (.Vlong (lr n)))
    (hw : Room m ob 0 n) (h1 : ob ≠ rb) (h2 : ob ≠ jb) (h3 : n < 2 ^ 64)
    (hq : ∀ m', Only (fun b i => Span rb 0 24 b i ∨ Span ob 0 n b i) m m' →
      (if after s k n then Rd m' rb 0 jb (so + n) (s.drop n) true ∧ Held m' ob 0 (s.take n) else Rd m' rb 0 jb so s false) →
      Q.normal E0 e le m') :
    Wp xi ge f (takeS out sz) Q e le m := by
  refine wp_calls (ht rb 0 jb so s k ob 0 n) (hv.none _ (by decide)) (argsC (eval_addr hv.r) rfl (argsC ho hoc (args1 hn hnc)))
    ⟨rfl, hr, hw, h1, h2, by omega⟩ ?_
  rintro t v m' ⟨rfl, hO, hR⟩
  refine hq m' hO ?_
  split at hR <;> rename_i h
  · rw [ite_eq_left h]; exact hR
  · rw [ite_eq_right h]; exact hR.1

end Homeros.Reader
