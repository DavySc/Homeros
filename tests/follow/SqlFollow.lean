
/-! sql.c against design/proofs/SqlRun.lean and the batches of Split.lean, which `make follow` puts above this: each line of `tests/follow/sql.c`'s log is a step of `step`, and
what sql.c gave the server since the last `=` must be what the model sends, to the same server, byte for byte; before a batch may stand only `DECLARE name value; ` of
variables that :Declare holds.  A text that is not text (a NUL, not UTF-8) is not sent. -/

open Homeros Homeros.SqlRun

abbrev Bytes := List UInt8

def hex (s : String) : Bytes := if s = "-" then [] else go s.toList where
  d (c : Char) : Nat := if c.isDigit then c.toNat - 48 else c.toNat - 87
  go : List Char → Bytes | a :: b :: r => UInt8.ofNat (16 * d a + d b) :: go r | _ => []

def utf8 (s : String) : Bytes := s.toUTF8.toList

def cutB (b : Bytes) (r : Nat × Nat) : List (Bytes × Nat) := (Split.batches b r.1 r.2).1.map fun x => ((b.drop x.a).take (x.z - x.a), x.count)
def sameB (b b' : Bytes) (r : Nat × Nat) : Bool := (b.drop r.1).take (r.2 - r.1) == (b'.drop r.1).take (r.2 - r.1)
def isText (b : Bytes) (r : Nat × Nat) : Bool := let t := (b.drop r.1).take (r.2 - r.1); !t.contains 0 && ByteArray.validateUTF8 ⟨t.toArray⟩

def pairs : List Bytes → List (Bytes × Bytes) | a :: b :: r => (a, b) :: pairs r | _ => []

/-- `p` is DECLAREs of `vs`. -/
partial def decls (vs : List (Bytes × Bytes)) (p : Bytes) : Bool :=
  p.isEmpty || vs.any fun (n, v) => let d := utf8 "DECLARE " ++ n ++ utf8 " " ++ v ++ utf8 "; "; d.isPrefixOf p && decls vs (p.drop d.length)

abbrev M := St String Bytes (Nat × Nat) Bytes

structure L where
  m : M
  vars : List (Bytes × Bytes) := []
  q : List (String × Bytes) := []       -- what sql.c sent, and what of it the model knows of
  n : Nat := 0
  sends : Nat := 0
  runs : Nat := 0

def sent (m : M) : List (String × Bytes) := m.f5s.flatMap (·.sent)
def plan (p : String) : Option (Bytes × Bytes) := match p with
  | "1" => some (utf8 "SET SHOWPLAN_XML ON", utf8 "SET SHOWPLAN_XML OFF")
  | "2" => some (utf8 "SET STATISTICS XML ON", utf8 "SET STATISTICS XML OFF")
  | _ => none

def first : String := "ha"   -- the folder's connection, the first F5's

def line (s : L) (l : String) : Except String L :=
  let ev (ok : String) (e : Ev String Bytes (Nat × Nat) Bytes) : Except String L := .ok { s with m := step cutB sameB s.m (ok = "1") e }
  match l.splitOn " " with
  | ["N"] => .ok { m := { buf := [] }, sends := s.sends, runs := s.runs + s.m.f5s.length }
  | ["T", h] => ev "1" (.edit (hex h))
  | ["V", h] => .ok { s with vars := pairs ((hex h).splitOn 0) }
  | ["F", ok, p, asks, a, z] =>
    let r := (a.toNat!, z.toNat!)
    let s := if s.m.shown.isNone then { s with m := { s.m with shown := some first } } else s
    if asks = "0" && !isText s.m.buf r then .ok { s with m := step cutB sameB s.m true .key } else .ok { s with m := step cutB sameB s.m (ok = "1") (.f5 r (plan p) (asks = "1")) }
  | ["A", ok, asks] => match s.m.ask with
    | some (r, _) => if asks = "0" && !isText s.m.buf r then ev "1" .key else ev ok (.declared (asks = "1"))
    | none => .error "no prompt"
  | ["K"] => ev "1" .key
  | ["L", ok] => ev ok .login
  | ["R", ok] => ev ok .answer
  | ["C", ok] => ev ok .ack
  | ["X"] => ev "1" .lost
  | ["B", ok] => ev ok .brk
  | [":", h] => ev "1" (.connect h)
  | ["D"] => ev "1" .disconnect
  | ["Q", h, t] => .ok { s with q := s.q ++ [(h, hex t)] }
  | ["=", run, link, shown] => do
    let new := (sent s.m).drop s.n
    if new.length ≠ s.q.length then throw s!"{s.q.length} texts sent, not {new.length}"
    for (q, w) in s.q.zip new do
      if q.1 ≠ w.1 then throw s!"sent to {q.1}, not to {w.1}"
      unless w.2.isSuffixOf q.2 && decls s.vars (q.2.take (q.2.length - w.2.length)) do throw "another text was sent"
    if s.m.cur.isSome ≠ (run = "1") then throw "a run is on, or is not"
    let k := match s.m.link with | none => "-" | some (_, .login) => "L" | some (_, .busy) => "B" | some (_, .ready) => "R" | some (_, .cancel) => "C"
    if k ≠ link then throw s!"the connection is {link}, not {k}"
    unless s.m.shown.getD first = shown || s.m.shown.isNone && shown = "-" do throw "another connection is shown"
    return { s with q := [], n := (sent s.m).length, sends := s.sends + new.length }
  | _ => .error "unknown line"

def main (args : List String) : IO UInt32 := do
  let mut s : L := { m := { buf := [] } }
  let mut k := 0
  for l in ← IO.FS.lines args.head! do
    k := k + 1
    match line s l with
    | .ok s' => s := s'
    | .error e => IO.println s!"FAIL line {k}: {l}: {e}"; return 1
  IO.println s!"{s.runs + s.m.f5s.length} runs sent the {s.sends} texts that the model sends"
  return 0
