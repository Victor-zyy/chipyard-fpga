Gather -> scratchpad v1 (DIM32, MemReq32, WS), 2026-11-28

STATUS
  Scala compilation, module elaboration, full ZU19EG Harness elaboration and
  firtool static checks are recorded in static-check/verification.json.
  Verilator execution is deliberately left to the EDA server. These static
  checks do not establish cycle-level correctness, timing closure or speedup.
  No Vivado or board tests have run. No production inference SDK is changed.

CONFIGURATION
  GemminiRocketZu19eg32x32Sp512Acc128100MHzScalePipeMemReq32GatherSpadRunLedConfig
  32x32, SPAD512KiB, ACC128KiB, MemReq32, WS only, LayerMatmul disabled,
  original RUN LEDs retained. New capability is default-off in other configs.
  Generated header:
    gemmini_params_zu19eg_32x32_sp512_acc128_memreq32_gather_spad.h
  New capability macro: HAS_EXACT_GATHER_SPAD
  Keep the old bitstream, configuration, SDK and software package available.
  Existing inference still uses the unchanged Gather -> DRAM path until a
  separate software integration explicitly selects the new destination mode.

RTL CHANGES
  generators/gemmini/src/main/scala/gemmini/
    ExactGather.scala             destination mode, tile addresses, fragments
    ExactGatherSpadWriter.scala   registered masked writes + shared arbiter
    Scratchpad.scala              route/metadata/retirement/bank integration
    GemminiConfigs.scala          default-off switch, guards, capability macro
    Controller.scala              pass configuration into the frontend
  fpga/src/main/scala/zu19eg/
    Gemmini32x32MemReq32GatherSpadConfigs.scala  independent board configuration
  LoopMatmul, Load/Store/Execute controllers, reservation station, Gemmini ISA
  opcodes and Rocket RTL are not changed. No Git commits are made by tools.

COMMAND CONTRACT (NON-TRANSPOSED MATMUL A ONLY)
  Existing funct 26..29 and rs2 bit51 select the destination, no new opcode.
  DRAM mode bit51=0: dst remains a virtual byte address; stride remains bytes.
  SPAD mode bit51=1:
    dst is a LINEAR SPAD ROW index, not a byte address or encoded LocalAddr.
    rows=M, cols=logical K, dst_stride=round_up(K,DIM) elements.
    Branch offsets cover [0,K) contiguously without gaps or overlaps.
    src and src_stride retain byte-address/INT8-element semantics.
    For logical element A[m,k]:
      spad_row = dst + ((m/DIM)*(dst_stride/DIM) + k/DIM)*DIM + m%DIM
      spad_lane = k%DIM
    Fragments are split at row boundaries, including branch offsets not
    divisible by DIM. Existing fixed-point scaler and INT8 clamp are reused.
    Unwritten I/K padding and unrelated lanes are preserved by byte masks.
    Consumer must use the correct pad_I/pad_K; padding is not pre-zeroed.
  Geometry guards require native INT8 byte-mask SPAD, square power-of-two DIM,
  and no shared external SRAM / TL external-memory mode.
  Current SPAD capability has only one in-use software buffer. Its physical
  capacity must include rounded I/K extents and avoid resident B weights.

SERIAL OWNERSHIP / COMPLETION CONTRACT
  1. Fence all preceding accelerator work before filling the SPAD tile.
  2. Issue Gather and fence for all destination writes to commit.
  3. Issue low-level normal LOOP_WS using A DRAM address=0 (skip A load),
     and the explicit A SPAD half selected by a_ex_spad_id=1 or 2.
     Gather dst must match that half's starting row. B/D/C retain normal
     loading/output behavior. Do NOT select spad_only / LOOP_WS_SPAD: that
     also changes output handling and is a different operation.
  4. Fence the Matmul before overwriting its A tile.
  The normal high-level tiled_matmul helper must not be passed a null pointer
  without auditing its pointer arithmetic and internal tile iteration.
  No automatic dependency is created between Gather and reservation-station
  entries. Software ownership/fences are required in v1.
  Metadata slots are retained through scale/queue until the actual SRAM-bank
  write handshake. Global Gather completion includes that queue and all reads.

OBSERVABILITY
  Frontend state/branch/row/channel and issuedFragments are dontTouch anchors.
  Scratchpad readFragmentsCompleted and gatherInFlight distinguish completed
  source fragments from requests that have not returned or not yet committed.
  Writer accepted, committed, blockedCycles and sticky stalled are retained
  for a later ILA. stalled sets after 2^20 consecutive blocked output cycles;
  it does not abort, reset, drop writes or release busy. These are internal
  signals, NOT CPU-readable status registers and not additional LED outputs.
  Existing four RUN LEDs continue to monitor LoopConv, not this new path.

EDA MODULE VERILATOR TESTS (EXECUTE BEFORE VIVADO)
  From Chipyard root after syncing the parent and Gemmini commits:
    export CHIPYARD="$PWD"
    bash tests/gather-spad-v1/run-verilator.sh "$PWD/tests/build-gather-spad-v1"
  Optional SBT, VERILATOR, CHISEL_FIRTOOL_PATH and TEST_TIMEOUT can override
  local tool paths. Output directory should be separate from source control.
  The runner uses --assert, shell pipefail and bounded timeouts. Any failed
  positive case, missing expected negative assertion or timeout fails the run.

  frontend_check.cpp:
    Actual ExactGather controller; 240 command streams, legacy DRAM and SPAD,
    M=1/4/31/32/33/65, 1..4 branches, 16/32 and arbitrary channel boundaries,
    DIM32 layout, source strides, bank crossing, request stalls, downstream
    command held until explicit completion. Negative stride/overlap cases.
  writer_check.cpp:
    Actual writer + production arbiter + real single-port ScratchpadBank.
    4096 fragments, full/partial masks, tags, all banks, blocked write ports,
    normal-writer priority and full SRAM readback. Negative row/fragment cases.
    Separate 2^20-cycle stall case checks sticky diagnostics and safe drain.
  gather_busy_check.cpp:
    Existing default-off DIM16 frontend regression, preserves ordinary command
    queue busy/passthrough and legacy Gather completion behavior.

  SCOPE LIMIT
    Frontend test models the DMA handshake; writer test receives already scaled
    fragments. They do NOT simulate StreamReader/Writer, real TLB/TileLink,
    full Scratchpad metadata response reordering or the Matmul consumer.
    After these pass, whole-SoC Gather readback and Gather->Matmul arithmetic
    equivalence must be checked before relying on full-network performance.
    A module PASS alone is not permission to assume board correctness.

EDA VERILOG GENERATION (AFTER MODULE TESTS PASS)
  From fpga/ with the normal Chipyard environment activated:
    config=GemminiRocketZu19eg32x32Sp512Acc128100MHzScalePipeMemReq32GatherSpadRunLedConfig
    make SUB_PROJECT=zu19eg CONFIG="$config" verilog
  Review timing/resources after Vivado; do not assume the previous reports
  cover the new shifter, queue and write arbitration.

NEXT PHASE
  Dual-buffer overlap is not implemented. Its ownership/consumer dependencies
  need separate design and tests after v1 correctness and benefit are measured.
