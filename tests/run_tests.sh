#!/bin/sh
# Golden-file tests.  ./tests/run_tests.sh            -> run
#                     ./tests/run_tests.sh --update   -> regenerate golden files
cd "$(dirname "$0")/.." || exit 2
BIN=./minorb
fail=0; n=0
check() {  # check <name> <actual-file> <expected-file>
  n=$((n+1))
  if [ "$UPDATE" = 1 ]; then cp "$2" "$3"; return; fi
  if cmp -s "$2" "$3"; then :; else echo "FAIL: $1"; diff "$3" "$2" | head -10; fail=$((fail+1)); fi
}
check_exit() {  # check_exit <name> <actual-code> <expected-code>
  n=$((n+1))
  if [ "$UPDATE" = 1 ] || [ "$2" -eq "$3" ]; then :; else
    echo "FAIL: $1 (expected exit $3, got $2)"
    fail=$((fail+1))
  fi
}
[ "$1" = "--update" ] && UPDATE=1
tmp=$(mktemp)
for f in tests/valid/*.b; do
  b=$(basename "$f" .b)
  # phase-1 "valid" files must be free of LEXICAL and SYNTAX errors (semantic findings are allowed)
  $BIN --check "$f" | grep -E "\[(lexical|syntax)\]" > "$tmp"
  if [ -s "$tmp" ]; then echo "FAIL: $b should be error-free:"; cat "$tmp"; fail=$((fail+1)); fi
  $BIN --tokens "$f" > "$tmp" 2>/dev/null; check "$b.tokens" "$tmp" "tests/expected/$b.tokens"
  $BIN --ast "$f" > "$tmp" 2>/dev/null;    check "$b.ast"    "$tmp" "tests/expected/$b.ast"
  $BIN --html "$f" > "$tmp" 2>/dev/null;   check "$b.html"   "$tmp" "tests/expected/$b.html"
done
for f in tests/invalid/*.b; do
  b=$(basename "$f" .b)
  $BIN --check "$f" > "$tmp"; rc=$?
  check_exit "$b.check-exit" "$rc" 1
  check "$b.diag" "$tmp" "tests/expected/$b.diag"
  $BIN --ast "$f" > "$tmp" 2>/dev/null;   check "$b.ast" "$tmp" "tests/expected/$b.ast"
  $BIN --ansi "$f" > "$tmp" 2>/dev/null;  check "$b.ansi" "$tmp" "tests/expected/$b.ansi"
done
# phase 2: semantic analysis - diagnostics and symbol table of every program
for f in tests/semantic/*.b; do
  b=$(basename "$f" .b)
  $BIN --check "$f" > "$tmp"; rc=$?
  check "$b.diag" "$tmp" "tests/expected/$b.diag"
  expected_rc=0
  grep -q ': error \[' "tests/expected/$b.diag" && expected_rc=1
  check_exit "$b.check-exit" "$rc" "$expected_rc"
  $BIN --symbols "$f" > "$tmp" 2>/dev/null; check "$b.symbols" "$tmp" "tests/expected/$b.symbols"
  $BIN --ast "$f" > "$tmp" 2>/dev/null; check "$b.ast" "$tmp" "tests/expected/$b.ast"
done
# phase 2, part 4: IntelliSense. The FIRST LINE of every tests/ide/*.b names the mode and the
# cursor, e.g.  /* @complete 7:9 */  or  /* @hover 7:9 */  (LINE:COL of the whole file).
# Both modes must exit with 0 even for unfinished programs.
for f in tests/ide/*.b; do
  b=$(basename "$f" .b)
  spec=$(head -n 1 "$f" | sed -n 's#.*@\([a-z]*\) \([0-9]*:[0-9]*\).*#\1 \2#p')
  if [ -z "$spec" ]; then echo "FAIL: $b has no '@complete L:C' / '@hover L:C' first line"; fail=$((fail+1)); continue; fi
  mode=${spec%% *}; pos=${spec#* }
  $BIN "--$mode" "$f" "$pos" > "$tmp" 2>/dev/null; rc=$?
  check_exit "$b.$mode-exit" "$rc" 0
  check "$b.$mode" "$tmp" "tests/expected/$b.$mode"
done
# the 74 sample programs: no crash (exit 0 or 1) and the same diagnostics every time
for f in tests/samples/*.b; do
  b=$(basename "$f" .b)
  $BIN --check "$f" > "$tmp"; rc=$?
  n=$((n+1))
  [ $rc -gt 1 ] && { echo "FAIL: $b crashed (exit $rc)"; fail=$((fail+1)); }
  check "$b.sample" "$tmp" "tests/expected/$b.sample"
done
rm -f "$tmp"
[ "$UPDATE" = 1 ] && { echo "golden files updated"; exit 0; }
[ $fail -eq 0 ] && echo "all $n checks passed" || { echo "$fail failure(s)"; exit 1; }
