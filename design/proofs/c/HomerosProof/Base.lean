import HomerosProof.Sum

/-! # `replay_base`: its body, in pieces (src/file/journal.c) -/

namespace Homeros.Reader

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

/-! The variables: those in memory, then the temporaries. -/
abbrev VM := idOf 159
abbrev VPL := idOf 160
abbrev VF := idOf 161
abbrev VLEN := idOf 17
abbrev VMT := idOf 162
abbrev VID := idOf 108
abbrev TB := idOf 114
abbrev TOLD := idOf 164
abbrev TBASE := idOf 165
abbrev TWANT := idOf 166
abbrev TFILE := idOf 23
abbrev TSTATE := idOf 40
abbrev TID := idOf 35
abbrev tT : type := .Tstruct jr.id.Text at0

abbrev mA : expr := .Evar VM (tarray tschar 8)
abbrev hA : expr := .Evar HH (tarray tulong 4)
abbrev fA : expr := .Evar VF (tarray tulong 4)
abbrev plV : expr := .Evar VPL tulong
abbrev lenV : expr := .Evar VLEN tulong
abbrev magicA : expr := .Evar jr.id.MAGIC (tarray tschar 8)
abbrev atc (p i : expr) : expr := .Ederef (.Ebinop .Oadd p i (tptr tschar)) tschar
abbrev oldT : expr := .Etempvar TOLD tint
abbrev bT : expr := .Etempvar TB (tptr tschar)
abbrev pT : expr := .Etempvar FP (tptr tschar)
abbrev baseT : expr := .Etempvar TBASE (tptr tschar)
abbrev fileT : expr := .Etempvar TFILE (tptr tschar)
abbrev noOk : expr := .Eunop .Onotbool kE tint
abbrev neg1 : expr := .Eunop .Oneg (ci 1 tint) tint
abbrev tTT : expr := .Ederef (.Etempvar TP (tptr (tptr tT))) (tptr tT)

abbrev zeroM (k : Int) : statement := skip1 (.Sassign (atc mA (ci k tint)) (ci 0 tint))
abbrev zeroH (k : Int) : statement := skip1 (.Sassign (at_ hA (ci k tint)) (ci 0 tint))
abbrev takeR (out n : expr) : statement :=
  skip1 (.Scall none (.Evar jr.id.take (tfun [tptr tRd, tptr .Tvoid, tulong] .Tvoid)) [.Etempvar R (tptr tRd), out, n])
abbrev addr (i : ident) (t : type) : expr := .Eaddrof (.Evar i t) (tptr t)
abbrev retS (r : expr) : statement := skip1 (.Sreturn (some r))
abbrev errS (t : Nat) : statement := .Ssequence (skip1 (.Scall (some (idOf t)) (.Evar (idOf 121) (tfun [] (tptr tint))) []))
  (.Sassign (.Ederef (tmp t (tptr tint)) tint) (ci 17 tint))
abbrev cmpS (t : Nat) (a b n : expr) : statement :=
  skip1 (.Scall (some (idOf t)) (.Evar jr.id.memcmp (tfun [tptr .Tvoid, tptr .Tvoid, tulong] tint)) [a, b, n])
abbrev moveP (n : expr) : statement := skip1 (.Sassign pE (.Ebinop .Oadd pE n (tptr tschar)))
abbrev moveN (n : expr) : statement := skip1 (.Sassign nE (.Ebinop .Osub nE (.Ecast n tulong) tulong))

/-- `if (r->ok && !memcmp(m, MAGIC, 7) && m[7] > MAGIC[7]) return -1;` -/
abbrev newerS : statement := .Ssequence (.Ssequence
    (skip1 (.Sifthenelse kE (.Ssequence (cmpS 226 mA magicA (ci 7 tint)) (.Sset (idOf 225) (.Ecast (.Eunop .Onotbool (tmp 226 tint) tint) tbool)))
      (.Sset (idOf 225) (ci 0 tint))))
    (.Sifthenelse (tmp 225 tint) (skip1 (.Sset (idOf 227) (.Ecast (.Ebinop .Ogt (atc mA (ci 7 tint)) (atc magicA (ci 7 tint)) tint) tbool)))
      (.Sset (idOf 227) (ci 0 tint))))
  (thenRet 227 neg1)
abbrev oldS : statement := skip1 (.Sset TOLD (.Ebinop .Oeq (atc mA (ci 7 tint)) (ci 1 tint) tint))
/-- `if (!r->ok || memcmp(m, MAGIC, 8 - old) || pl > r->n) return 0;` -/
abbrev magicS : statement := .Ssequence (.Ssequence
    (skip1 (.Sifthenelse noOk (.Sset (idOf 228) (ci 1 tint))
      (.Ssequence (cmpS 229 mA magicA (.Ecast (.Ebinop .Osub (ci 8 tint) oldT tint) tulong)) (.Sset (idOf 228) (.Ecast (tmp 229 tint) tbool)))))
    (.Sifthenelse (tmp 228 tint) (.Sset (idOf 230) (ci 1 tint)) (skip1 (.Sset (idOf 230) (.Ecast (.Ebinop .Ogt plV nE tint) tbool)))))
  (thenRet 230 (ci 0 tint))
abbrev shortB : statement := .Ssequence (skip1 (orS 231 noOk (.Ebinop .Ogt lenV nE tint))) (thenRet 231 (ci 0 tint))
abbrev sumB : statement := skip1 (.Sifthenelse (.Eunop .Onotbool oldT tint)
  (skip1 (.Scall none (.Evar jr.id.sum_text (tfun [tptr tulong, tptr tschar, tulong] .Tvoid)) [hA, baseT, .Ecast lenV tulong])) .Sskip)
abbrev hashE : expr := .Evar jr.id.str_hash (tfun [tuint, tptr .Tvoid, tulong] tuint)
abbrev wantS : statement := .Ssequence (.Ssequence
    (skip1 (.Sifthenelse oldT (skip1 (.Sset (idOf 232) (.Ecast (.Ebinop .Osub pE (ci 4 tint) (tptr tschar)) (tptr tschar))))
      (skip1 (.Sset (idOf 232) (.Ecast baseT (tptr tschar))))))
    (.Scall (some (idOf 233)) hashE [ci 2166136261 tuint, bT, .Ecast (.Ebinop .Osub (tmp 232 (tptr tschar)) bT tlong) tulong]))
  (.Sset TWANT (tmp 233 tuint))
abbrev checkS : statement := .Ssequence
  (skip1 (.Sifthenelse oldT (skip1 (.Sset (idOf 234) (.Ecast (.Etempvar TWANT tuint) tuint)))
    (.Ssequence (skip1 (.Scall (some (idOf 235)) hashE [.Etempvar TWANT tuint, hA, .Esizeof (tarray tulong 4) tulong]))
      (.Sset (idOf 234) (.Ecast (tmp 235 tuint) tuint)))))
  (.Sifthenelse (.Ebinop .One (.Evar VS tuint) (tmp 234 tuint) tint) (retS (ci 0 tint)) .Sskip)
/-- `if (!*file && pl < PATH_MAX) memcpy(file, p, pl), file[pl] = 0;` -/
abbrev fileS : statement := .Ssequence
  (skip1 (.Sifthenelse (.Eunop .Onotbool (.Ederef fileT tschar) tint) (skip1 (.Sset (idOf 236) (.Ecast (.Ebinop .Olt plV (ci 4096 tint) tint) tbool)))
    (.Sset (idOf 236) (ci 0 tint))))
  (.Sifthenelse (tmp 236 tint)
    (.Ssequence (skip1 (.Scall none (.Evar jr.id.memcpy (tfun [tptr .Tvoid, tptr .Tvoid, tulong] (tptr .Tvoid))) [fileT, pT, plV]))
      (.Sassign (atc fileT plV) (ci 0 tint))) .Sskip)
/-- `if (pl != strlen(file) || memcmp(p, file, pl)) return -1;` -/
abbrev nameS : statement := .Ssequence (.Ssequence (skip1 (.Scall (some (idOf 238)) (.Evar (idOf 91) (tfun [tptr tschar] tulong)) [fileT]))
    (.Sifthenelse (.Ebinop .One plV (tmp 238 tulong) tint) (.Sset (idOf 239) (ci 1 tint))
      (.Ssequence (cmpS 240 pT fileT plV) (.Sset (idOf 239) (.Ecast (tmp 240 tint) tbool)))))
  (thenRet 239 neg1)
abbrev freeS : statement := skip1 (.Scall none (.Evar jr.id.text_free (tfun [tptr tT] .Tvoid)) [tTT])
abbrev newT : statement := .Ssequence (.Ssequence (.Ssequence
      (skip1 (.Scall (some (idOf 241)) (.Evar jr.id.text_new (tfun [tptr tschar, tulong] (tptr tT))) [baseT, .Ecast lenV tulong]))
      (.Sset (idOf 242) (.Ecast (tmp 241 (tptr tT)) (tptr tT))))
    (.Sassign tTT (tmp 242 (tptr tT))))
  (.Sifthenelse (.Eunop .Onotbool (tmp 242 (tptr tT)) tint) (retS neg1) .Sskip)
abbrev cE : expr := .Evar VID tId
abbrev idS : statement := .Ssequence (.Ssequence (.Ssequence (.Ssequence (.Ssequence
      (skip1 (.Sassign (.Efield cE (idOf 9) tint) (.Ecast (at_ fA (ci 0 tint)) tint)))
      (.Sassign (.Efield cE (idOf 10) tulong) (at_ fA (ci 1 tint))))
      (.Sassign (.Efield cE (idOf 11) tulong) (at_ fA (ci 2 tint))))
      (.Sassign (.Efield cE (idOf 12) tulong) (at_ fA (ci 3 tint))))
      (.Sassign (.Efield cE (idOf 13) tlong) (.Evar VMT tlong)))
  (.Sassign (.Ederef (.Etempvar TID (tptr tId)) tId) cE)

/-- Statements one after the other. -/
def seqs : List statement → statement → statement
  | [], r => r
  | s :: l, r => .Ssequence s (seqs l r)

abbrev headB : List statement := [skip1 (.Sset TB pE), zeroM 0, zeroM 1, zeroM 2, zeroM 3, zeroM 4, zeroM 5, zeroM 6, zeroM 7,
  zeroH 0, zeroH 1, zeroH 2, zeroH 3]
abbrev takeMeta : List statement := [takeR fA (.Esizeof (tarray tulong 4) tulong), takeR (addr VMT tlong) (ci 8 tint),
  takeR (addr VST tuint) (ci 4 tint), takeR (addr VLEN tulong) (ci 8 tint)]
abbrev lastB : statement := seqs [freeS, newT, idS, skip1 (.Sassign (.Ederef (.Etempvar TSTATE (tptr tuint)) tuint) (.Evar VST tuint))] (retS (ci 1 tint))
abbrev judgeB : statement := seqs [sumB, wantS, checkS, fileS, errS 237, nameS] lastB
abbrev textB : statement := seqs [skip1 (.Sset TBASE pE), moveP lenV, moveN lenV, takeR (addr VS tuint) (ci 4 tint),
  skip1 (.Sifthenelse noOk (retS (ci 0 tint)) .Sskip)] judgeB
abbrev metaB : statement := seqs [skip1 (.Sset FP pE), moveP plV, moveN plV] (seqs takeMeta (seqs [shortB] textB))

kernel_rfl base_body : jr.body.replay_base = seqs headB (seqs [takeR mA (ci 8 tint), takeR (addr VPL tulong) (ci 8 tint), errS 224, newerS, oldS, magicS] metaB)

end Homeros.Reader
