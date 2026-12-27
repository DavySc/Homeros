/- A name in its quotes is read back as itself, and nothing after it is
   (src/snip/scope.c: scope_quote writes [a]]b] or "a""b"; src/syntax/tsql.c
   and bare read it, as SQL Server, Postgres, Oracle and Db2 do).  So a
   picked name cannot end its quotes early, whatever it holds. -/

/-- the name with each closing mark z twice -/
def double (z : Char) : List Char → List Char
  | [] => []
  | c :: s => if c = z then z :: z :: double z s else c :: double z s

/-- after the opening mark: the name, and what comes after its closing z;
    zz is a z in the name; none: never closed -/
def scan (z : Char) : List Char → Option (List Char × List Char)
  | [] => none
  | c :: s =>
    if c = z then
      match s with
      | [] => some ([], [])
      | d :: t => if d = z then (scan z t).map (fun p => (z :: p.1, p.2)) else some ([], d :: t)
    else (scan z s).map (fun p => (c :: p.1, p.2))

theorem scan_double (z : Char) (name rest : List Char) (h : rest.head? ≠ some z) :
    scan z (double z name ++ z :: rest) = some (name, rest) := by
  induction name with
  | nil =>
    cases rest with
    | nil => simp [double, scan]
    | cons d t =>
      have : d ≠ z := fun e => h (by simp [e])
      simp [double, scan, this]
  | cons c s ih =>
    by_cases e : c = z
    · subst e; simp [double, scan, ih]
    · simp only [double, e, ite_false, List.cons_append]
      rw [scan.eq_def]
      simp [e, ih]

/-- two names are never written the same -/
theorem double_injective (z : Char) (a b : List Char) (h : double z a = double z b) : a = b := by
  have x := scan_double z a [] (by simp)
  have y := scan_double z b [] (by simp)
  rw [h, y] at x
  simpa using x.symm
