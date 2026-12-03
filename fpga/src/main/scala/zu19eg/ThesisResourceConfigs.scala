package chipyard.fpga.zu19eg

import org.chipsalliance.cde.config.{Config, Parameters}
import freechips.rocketchip.tile.{BuildRoCC, RoCCRunLedDebugKey}

/** One Rocket-only control plus four cumulative Gemmini FPGA configurations.
  * Rocket, L2, bus width and board clocks are shared across all five variants.
  * The four accelerators share the array, memories, ScalePipe and DMA concurrency.
  * ExactGather requires ExactResAdd; its prerequisite is charged to Gather-DRAM.
  */
object Zu19egThesisResourceConfigs {
  val baseline = Zu19egGemmini32x32MemReq32Configs.inferenceConfig.copy(
    has_silu_lut = false,
    has_exact_resadd = false,
    has_exact_gather = false,
    has_exact_gather_spad = false,
    has_layer_matmul = false,
    headerFileName = "gemmini_params_zu19eg_thesis_baseline.h")

  val silu = baseline.copy(
    has_silu_lut = true,
    headerFileName = "gemmini_params_zu19eg_thesis_silu.h")

  val gatherDram = silu.copy(
    has_exact_resadd = true,
    has_exact_gather = true,
    headerFileName = "gemmini_params_zu19eg_thesis_gather_dram.h")

  val gatherSpad = gatherDram.copy(
    has_exact_gather_spad = true,
    headerFileName = "gemmini_params_zu19eg_thesis_gather_spad.h")

  // Accept a RoCC-selection fragment, rather than stacking complete board
  // configurations (DefaultGemminiConfig appends BuildRoCC).
  def soc(accelerator: Config): Parameters =
    new Config((site, here, up) => {
      case gemmini.GemminiThesisPerfKey => false
      case RoCCRunLedDebugKey => false
    }) ++
    accelerator ++
    new WithZu19egPMU(8) ++ new WithZu19egTweaks(100.0) ++
    new freechips.rocketchip.subsystem.WithNBanks(1) ++
    new freechips.rocketchip.subsystem.WithInclusiveCache(nWays = 4, capacityKB = 128) ++
    new chipyard.config.WithSystemBusWidth(128) ++ new chipyard.RocketConfig
}

class RocketThesisBaselineZu19egConfig extends Config(
  Zu19egThesisResourceConfigs.soc(
    new Config((site, here, up) => {
      case BuildRoCC => Nil
    })))

class GemminiThesisBaselineZu19egConfig extends Config(
  Zu19egThesisResourceConfigs.soc(
    new gemmini.DefaultGemminiConfig(Zu19egThesisResourceConfigs.baseline)))

class GemminiThesisSiluZu19egConfig extends Config(
  Zu19egThesisResourceConfigs.soc(
    new gemmini.DefaultGemminiConfig(Zu19egThesisResourceConfigs.silu)))

class GemminiThesisGatherDramZu19egConfig extends Config(
  Zu19egThesisResourceConfigs.soc(
    new gemmini.DefaultGemminiConfig(Zu19egThesisResourceConfigs.gatherDram)))

class GemminiThesisGatherSpadZu19egConfig extends Config(
  Zu19egThesisResourceConfigs.soc(
    new gemmini.DefaultGemminiConfig(Zu19egThesisResourceConfigs.gatherSpad)))
