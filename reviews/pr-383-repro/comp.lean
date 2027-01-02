import HomerosProof
open CompCert4Lean NautyVerified NautyVerified.Source
def say {α ε} (n : String) (r : Except ε α) : String := n ++ (match r with | .ok _ => ": the compiler gives assembly" | .error _ => ": the compiler REFUSES")
#eval say "u16+main" (Build.compile prog.fresh prog.program)
#eval say "jr" (Build.compile jr.fresh jr.program)
#eval say "fl" (Build.compile fl.fresh fl.program)
#eval say "rl" (Build.compile rl.fresh rl.program)
