
/-! The C against design/proofs/Undo.lean, which `make follow` puts above this: `tests/follow/undo.c` logs what src/undo/undo.c
records and does, and each undo, redo or move of it must give the text that
`jump` gives: the groups from the common ancestor down to where it was,
inverted in reverse, then those down to where it goes. -/

structure Node where
  parent : Nat
  group : List (Edit Char)
  deriving Inhabited

/-- An edit of the C, one element at a time. -/
def spread (p : Nat) (del ins : List Char) : List (Edit Char) :=
  del.map (.del p) ++ ins.mapIdx fun i c => .ins (p + i) c

partial def up (t : Array Node) (n : Nat) : List Nat := if n = 0 then [0] else n :: up t t[n]!.parent

def path (t : Array Node) (a b : Nat) : List (Edit Char) :=
  let below (n m : Nat) := (up t n).takeWhile fun x => !(up t m).contains x
  let groups (l : List Nat) := (l.reverse.map fun n => t[n]!.group).flatten
  (groups (below a b)).reverse.map Edit.inv ++ groups (below b a)

structure St where
  tree : Array Node := #[]
  cur : Nat := 0
  text : List Char := []
  live : List Char := []           -- the text as the open group or the hook leaves it
  group : List (Edit Char) := []
  jumps : Nat := 0

def chars (s : String) : List Char := if s = "-" then [] else s.toList

def step (s : St) (l : String) : Except String St :=
  match l.splitOn " " with
  | ["N", t] => .ok { tree := #[⟨0, []⟩], text := chars t, live := chars t, jumps := s.jumps }
  | ["E", p, d, i] =>
    let es := spread p.toNat! (chars d) (chars i)
    match run es s.live with
    | some t => .ok { s with live := t, group := s.group ++ es }
    | none => .error "the recorded edit does not fit the text"
  | ["S", n] =>
    if n.toNat! = s.cur ∧ s.group = [] then .ok s
    else if n.toNat! = s.tree.size then
      .ok { s with tree := s.tree.push ⟨s.cur, s.group⟩, cur := n.toNat!, text := s.live, group := [] }
    else .error "not the next number"
  | ["H", p, n, i] =>
    let d := (s.live.drop p.toNat!).take n.toNat!
    match run (spread p.toNat! d (chars i)) s.live with
    | some t => .ok { s with live := t }
    | none => .error "the hook's edit does not fit the text"
  | ["J", n, t] =>
    if n.toNat! ≥ s.tree.size then .error "no such state"
    else if run (path s.tree s.cur n.toNat!) s.text ≠ some (chars t) then .error "not the text `jump` gives"
    else if s.live ≠ chars t then .error "the hook told another change"
    else .ok { s with cur := n.toNat!, text := s.live, jumps := s.jumps + 1 }
  | _ => .error "unknown line"

def main (args : List String) : IO UInt32 := do
  let mut s : St := {}
  let mut k := 0
  for l in ← IO.FS.lines args.head! do
    k := k + 1
    match step s l with
    | .ok s' => s := s'
    | .error e => IO.println s!"FAIL line {k}: {l}: {e}"; return 1
  IO.println s!"{s.jumps} undos, redos and moves give the text `jump` gives"
  return 0
