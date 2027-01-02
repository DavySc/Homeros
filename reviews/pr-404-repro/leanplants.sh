export PATH=/home/claude/elan/bin:/usr/bin:/bin:$PATH
P="python3 /tmp/rv/pl.py"
$P "A packet number stays 1 (spec)" HomerosProof/Tds.lean "UInt8.ofNat id, 0] ++ s" "1, 0] ++ s"
$P "B no transaction in the headers (spec)" HomerosProof/Tds.lean "low 2 2 ++ low 8 txn ++" "low 2 2 ++ low 8 0 ++"
$P "C a tab is no blank on a GO line (spec)" HomerosProof/Split.lean "c = 32 || c = 9 || c = 13
" "c = 32 || c = 13
"
$P "D GO/ is SQL, not refused (spec)" HomerosProof/Split.lean "[36, 33, 91, 34, 39, 40, 58, 47]" "[36, 33, 91, 34, 39, 40, 58]"
$P "G a batch keeps the blanks before GO (spec)" HomerosProof/Split.lean "part s a (back s a p) n ++ r.1" "part s a p n ++ r.1"
$P "E a sorry in a new file" HomerosProof/Split.lean "end Homeros.Split" "theorem zz : (1 : Nat) = 2 := sorry
end Homeros.Split"
lake build >/dev/null 2>&1; echo "control rc=$?"
