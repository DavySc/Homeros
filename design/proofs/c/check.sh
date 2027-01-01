#!/bin/sh
# check.sh: the proofs hold (Lean's kernel checks them all), and are about the C in src/ as it is now
set -e
cd "$(dirname "$0")"
(cd ../../.. && sha256sum -c --quiet design/proofs/c/c/sources.sha256) || { echo "proofs: the C changed; run export.py, then prove what is red"; exit 1; }
sh setup.sh
lake build $LAKE_FLAGS
