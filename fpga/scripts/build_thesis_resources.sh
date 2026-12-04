#!/usr/bin/env bash
# Run from any directory. Each CONFIG uses the existing independent build tree.
set -euo pipefail

script_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
chipyard_dir=$(cd -- "$script_dir/../.." && pwd)
configs=(
  RocketThesisBaselineZu19egConfig
  GemminiThesisBaselineZu19egConfig
  GemminiThesisSiluZu19egConfig
  GemminiThesisGatherDramZu19egConfig
  GemminiThesisGatherSpadZu19egConfig
)
if [[ ${1:-} == --list ]]; then
  printf '%s\n' "${configs[@]}"
  exit 0
fi
if (( $# != 0 )); then
  printf 'Usage: JOBS=4 TARGET=bitstream bash %s [--list]\n' "$0" >&2
  exit 2
fi
jobs=${JOBS:-4}
target=${TARGET:-bitstream}
[[ $jobs =~ ^[1-9][0-9]*$ ]] || { echo 'JOBS must be a positive integer' >&2; exit 2; }
case "$target" in bitstream|verilog) ;; *) echo 'TARGET must be bitstream or verilog' >&2; exit 2 ;; esac
command -v make >/dev/null
if [[ $target == bitstream ]]; then command -v vivado >/dev/null; fi
log_dir="$chipyard_dir/fpga/logs/thesis-resources-$(date +%Y%m%d-%H%M%S)-$$"
mkdir -p -- "$log_dir"
printf 'config\tstatus\tmake_exit\tbuild_dir\tlog\n' > "$log_dir/summary.tsv"
printf 'THESIS_FPGA_BEGIN target=%s logs=%s\n' "$target" "$log_dir"
failed=0
for config in "${configs[@]}"; do
  build_dir="$chipyard_dir/fpga/generated-src/chipyard.fpga.zu19eg.Zu19egHarness.$config"
  log="$log_dir/$config.log"
  printf 'BUILD_BEGIN config=%s log=%s\n' "$config" "$log"
  if make -C "$chipyard_dir/fpga" SUB_PROJECT=zu19eg SBT_PROJECT=chipyard_fpga \
      CONFIG_PACKAGE=chipyard.fpga.zu19eg CONFIG="$config" -j"$jobs" "$target" \
      > "$log" 2>&1; then
    rc=0
    status=PASS
    if [[ $target == bitstream ]]; then
      if [[ ! -s "$build_dir/obj/Zu19egHarness.bit" || ! -s "$build_dir/obj/report/utilization.txt" ]] ||
          ! grep -Fq 'All user specified timing constraints are met.' "$build_dir/obj/report/timing.txt"; then
        status=INCOMPLETE_OR_TIMING_FAIL
        failed=1
      fi
    fi
  else
    rc=$?
    status=FAIL
    failed=1
  fi
  printf '%s\t%s\t%s\t%s\t%s\n' "$config" "$status" "$rc" "$build_dir" "$log" >> "$log_dir/summary.tsv"
  printf 'BUILD_END config=%s status=%s make_exit=%s\n' "$config" "$status" "$rc"
done
cat "$log_dir/summary.tsv"
if (( failed )); then
  echo 'THESIS_FPGA_END status=FAIL'
  exit 1
fi
echo 'THESIS_FPGA_END status=PASS'
