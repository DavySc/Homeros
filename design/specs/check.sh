#!/usr/bin/env bash
# Runs every model.  Each .cfg says on its first line what TLC must find:
#   \* expect: pass N checks K   no error, in exactly N distinct states, of
#                                the K properties the .cfg lists
#   \* expect: fail NAME         the property NAME violated, the only one the
#                                .cfg lists: TLC does not say which temporal
#                                property fails, nor always the same of several
# So a model that lost or gained states, that no longer checks a property, or
# that fails for another reason than the planted one, turns the check red
# until its line is changed too.  Not seen: a property's own text made weaker,
# unless a variant that must break it then passes.
# Needs tlc on PATH (nixpkgs#tlaplus).  Arguments: the .cfg files, all by default.
# TLC writes a states/ directory; run from a local copy if this folder is slow.
cd "$(dirname "$0")"; rc=0
[ $# -gt 0 ] || set -- *.cfg
for cfg; do
  # one state directory per config: TLC names it by the second, so two fast
  # models in the same second collide ("directory already exists")
  out=$(tlc -workers 4 -deadlock -metadir "states/${cfg%.cfg}" -config "$cfg" "${cfg%%_*}.tla" 2>&1)
  props=$(sed 's/\\\*.*//' "$cfg" | awk '{ for (i = 1; i <= NF; i++) if ($i ~ /^[A-Z_]+$/) on = $i ~ /^(INVARIANT|PROPERT)/; else if (on) print $i }' | xargs)
  # a parse error prints neither, so it says error
  got=$(sed -nE '/^Model checking completed. No error/,$s/^[0-9]+ states generated, ([0-9]+) distinct .*/pass \1 checks '"$(wc -w <<<"$props")"'/p
    s/^Error: (Invariant|Action property|Temporal propert).* violated.*/fail '"$props"'/p' <<<"$out" | head -1)
  got=${got:-error}
  want=$(sed -n '1s/^\\\* expect: //p' "$cfg")
  [ "$got" = "$want" ] && s=OK || { s=WRONG; rc=1; }
  [ "$got" != error ] || tail -n 20 <<<"$out" | sed 's/^/  got error: /'   # planted.sh takes no such line for a catch
  printf '%-28s want %-22s got %-22s %s\n' "$cfg" "$want" "$got" "$s"
done
exit $rc
