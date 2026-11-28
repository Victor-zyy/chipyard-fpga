#!/usr/bin/env bash
# Run on EDA after installing/committing the Scala and these test files.
set -euo pipefail
test_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
chipyard_root="${CHIPYARD:?Set CHIPYARD to the checked-out Chipyard repository}"
out_dir="${1:?Specify a new output directory}"
mkdir -p "$out_dir"
out_dir=$(cd -- "$out_dir" && pwd)
export CHISEL_FIRTOOL_PATH="${CHISEL_FIRTOOL_PATH:-$chipyard_root/.conda-env/riscv-tools/bin}"
cd "$chipyard_root"
"${SBT:-sbt}" -J-Xmx8G -J-Xss8M -J-XX:ActiveProcessorCount=4 \
  "set gemmini / Compile / unmanagedSources ++= Seq(file(\"$test_dir/GatherSpadCheck.scala\"), file(\"$test_dir/GatherBusyCheck.scala\"))" \
  "gemmini/runMain gemmini.GatherSpadCheckMain $out_dir/rtl" \
  "gemmini/runMain gemmini.GatherBusyCheckMain $out_dir/rtl/legacy" \
  2>&1 | tee "$out_dir/elaboration.log"
shopt -s nullglob
for entry in 'frontend GatherSpadFrontendCheck frontend_check.cpp' \
             'writer GatherSpadWriterCheck writer_check.cpp' \
             'legacy GatherBusyCheck gather_busy_check.cpp'; do
  read -r dir top source <<< "$entry"
  files=("$out_dir/rtl/$dir/"*.sv "$out_dir/rtl/$dir/"*.v)
  ((${#files[@]})) || { echo "Missing RTL: $dir" >&2; exit 1; }
  "${VERILATOR:-verilator}" --assert --cc --exe --build -j 4 \
    --top-module "$top" -Wno-fatal --Mdir "$out_dir/obj_$dir" \
    "${files[@]}" "$test_dir/$source" 2>&1 | tee "$out_dir/build_$dir.log"
  timeout "${TEST_TIMEOUT:-180}" "$out_dir/obj_$dir/V$top" 2>&1 | tee "$out_dir/result_$dir.log"
done
timeout "${TEST_TIMEOUT:-180}" "$out_dir/obj_writer/VGatherSpadWriterCheck" --watchdog \
  2>&1 | tee "$out_dir/result_watchdog.log"
negative() {
  local exe="$1" arg="$2" pattern="$3" log="$4" status
  set +e
  (ulimit -c 0; timeout "${TEST_TIMEOUT:-180}" "$exe" "$arg") > "$log" 2>&1
  status=$?
  set -e
  if [[ $status -eq 0 || $status -eq 124 ]] || ! grep -q "$pattern" "$log"; then
    cat "$log"; echo "FAIL expected RTL assertion: $arg status=$status" >&2; exit 1
  fi
  echo "[PASS] negative case $arg asserted as expected"
}
negative "$out_dir/obj_frontend/VGatherSpadFrontendCheck" --negative-stride \
  'Gather SPAD stride must be DIM-aligned padded K' "$out_dir/negative_stride.log"
negative "$out_dir/obj_frontend/VGatherSpadFrontendCheck" --negative-overlap \
  'Gather SPAD branches must cover contiguous' "$out_dir/negative_overlap.log"
negative "$out_dir/obj_writer/VGatherSpadWriterCheck" --negative-row \
  'Gather SPAD destination row is out of range' "$out_dir/negative_row.log"
negative "$out_dir/obj_writer/VGatherSpadWriterCheck" --negative-fragment \
  'Gather SPAD fragment crosses a row boundary' "$out_dir/negative_fragment.log"
echo '[PASS] Gather SPAD v1 module regressions complete; full SoC DMA/Matmul and board tests remain separate'
