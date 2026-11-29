#!/usr/bin/env bash
set -euo pipefail
test_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
chipyard_root="${CHIPYARD:?Set CHIPYARD to the checked-out Chipyard repository}"
out_dir="${1:?Specify a new output directory}"
mkdir "$out_dir"
out_dir=$(cd -- "$out_dir" && pwd)
export CHISEL_FIRTOOL_PATH="${CHISEL_FIRTOOL_PATH:-$chipyard_root/.conda-env/riscv-tools/bin}"
cd "$chipyard_root"
"${SBT:-sbt}" -J-Xmx6G -J-Xss8M -J-XX:ActiveProcessorCount=4 \
  "set gemmini / Compile / unmanagedSources += file(\"$test_dir/CounterCheck.scala\")" \
  "gemmini/runMain gemmini.ThesisPerfMonitorCheckMain $out_dir/rtl" \
  2>&1 | tee "$out_dir/elaboration.log"
shopt -s nullglob
files=("$out_dir/rtl/"*.sv "$out_dir/rtl/"*.v)
((${#files[@]})) || { echo 'Missing monitor RTL' >&2; exit 1; }
"${VERILATOR:-verilator}" --assert --cc --exe --build -j 4 \
  --top-module ThesisPerfMonitorCheck -Wno-fatal --Mdir "$out_dir/obj" \
  "${files[@]}" "$test_dir/monitor_check.cpp" 2>&1 | tee "$out_dir/build.log"
timeout "${TEST_TIMEOUT:-180}" "$out_dir/obj/VThesisPerfMonitorCheck" 2>&1 | tee "$out_dir/result.log"
python3 - "$out_dir/result.log" <<'PY'
from pathlib import Path
import re,sys
text=Path(sys.argv[1]).read_text()
found={(int(tag),key):int(value) for key,tag,value in re.findall(
    r'THESIS_METRIC owner=calibration key=(\w+) id=\s*(\d+) value=\s*(\d+)',text)}
assert found=={(7,'cycles'):3,(7,'events'):2,(7,'bytes'):84,(8,'cycles'):2,(8,'events'):1,(8,'bytes'):8},found
assert 'THESIS_MONITOR_STIMULUS_END status=PASS' in text
print('[PASS] monitor window/reset/multibeat byte arithmetic')
PY
set +e
(ulimit -c 0; timeout "${TEST_TIMEOUT:-180}" "$out_dir/obj/VThesisPerfMonitorCheck" --unmatched-end) \
  > "$out_dir/negative.log" 2>&1
status=$?
set -e
if [[ $status -eq 0 || $status -eq 124 ]] || ! grep -Fq 'Thesis counter unmatched end' "$out_dir/negative.log"; then
  cat "$out_dir/negative.log"; echo 'FAIL expected unmatched-end assertion' >&2; exit 1
fi
echo 'THESIS_MONITOR_CHECK_END status=PASS'
