import HomerosProof.Final
import HomerosProof.LMain

/-! The theorems the rest is for, and what they rest on: Lean's own axioms, no `sorry`, no compiled check. -/

/-- info: 'Homeros.u16_correct' depends on axioms: [propext, Classical.choice, Quot.sound] -/
#guard_msgs in #print axioms Homeros.u16_correct

/-- info: 'Homeros.Reader.journal_correct' depends on axioms: [propext, Classical.choice, Quot.sound] -/
#guard_msgs in #print axioms Homeros.Reader.journal_correct

/-- info: 'Homeros.Reader.journal_kill' depends on axioms: [propext, Classical.choice, Quot.sound] -/
#guard_msgs in #print axioms Homeros.Reader.journal_kill

/-- info: 'Homeros.Reader.Sv.save_asm' depends on axioms: [propext, Classical.choice, Quot.sound] -/
#guard_msgs in #print axioms Homeros.Reader.Sv.save_asm

/-- info: 'Homeros.Reader.Sv.load_asm' depends on axioms: [propext, Classical.choice, Quot.sound] -/
#guard_msgs in #print axioms Homeros.Reader.Sv.load_asm

/-- info: 'Homeros.Reader.Sv.write_moment' depends on axioms: [propext, Classical.choice, Quot.sound] -/
#guard_msgs in #print axioms Homeros.Reader.Sv.write_moment

/-- info: 'Homeros.Reader.Sv.fileOpen_ok' depends on axioms: [propext, Classical.choice, Quot.sound] -/
#guard_msgs in #print axioms Homeros.Reader.Sv.fileOpen_ok

/-- info: 'Homeros.Reader.Sv.watch_ok' depends on axioms: [propext, Classical.choice, Quot.sound] -/
#guard_msgs in #print axioms Homeros.Reader.Sv.watch_ok
