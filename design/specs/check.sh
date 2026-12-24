#!/usr/bin/env bash
# Runs every model.  Each .cfg says on its first line what TLC must find:
#   \* expect: pass N      no error, in exactly N distinct states
#   \* expect: fail NAME   the property NAME violated ("liveness" for a
#                          temporal one, which TLC does not name)
# So a model that lost or gained states, or that fails for another reason
# than the planted one, turns the check red until its line is changed too.
# Needs tlc on PATH (nixpkgs#tlaplus).  Arguments: the .cfg files, all by default.
# TLC writes a states/ directory; run from a local copy if this folder is slow.
cd "$(dirname "$0")"; rc=0
[ $# -gt 0 ] || set -- *.cfg
for cfg; do
  # one state directory per config: TLC names it by the second, so two fast
  # models in the same second collide ("directory already exists")
  out=$(tlc -workers 4 -deadlock -metadir "states/${cfg%.cfg}" -config "$cfg" "${cfg%%_*}.tla" 2>&1)
  # a parse error prints neither, so it says error
  got=$(sed -nE '/^Model checking completed. No error/,$s/^[0-9]+ states generated, ([0-9]+) distinct .*/pass \1/p
    s/^Error: (Invariant|Action property) ([^ ]+) is violated.*/fail \2/p
    s/^Error: Temporal propert.* violated.*/fail liveness/p' <<<"$out" | head -1)
  got=${got:-error}
  want=$(sed -n '1s/^\\\* expect: //p' "$cfg")
  [ "$got" = "$want" ] && s=OK || { s=WRONG; rc=1; }
  [ "$got" != error ] || tail -n 20 <<<"$out" | sed 's/^/  got error: /'   # planted.sh takes no such line for a catch
  printf '%-28s want %-18s got %-18s %s\n' "$cfg" "$want" "$got" "$s"
done
exit $rc
