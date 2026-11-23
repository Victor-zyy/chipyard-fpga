package chipyard.fpga.zu19eg

import org.chipsalliance.cde.config.Config

/** Independent concurrency experiment, based on the 100 MHz DIM=32 ScalePipe
  * design. Keep the original 16-request configurations available for comparison.
  * The dedicated header name protects the existing software build inputs.
  */
object Zu19egGemmini32x32MemReq32Configs {
  val inferenceConfig = Zu19egGemmini32x32Configs.inferenceConfig.copy(
    max_in_flight_mem_reqs = 32,
    headerFileName = "gemmini_params_zu19eg_32x32_sp512_acc128_memreq32.h")
}

class GemminiRocketZu19eg32x32Sp512Acc128100MHzScalePipeMemReq32Config extends Config(
  // Append exactly one accelerator; do not inherit a second Gemmini config.
  new gemmini.DefaultGemminiConfig(Zu19egGemmini32x32MemReq32Configs.inferenceConfig) ++
  new WithZu19egPMU(8) ++ new WithZu19egTweaks(100.0) ++
  new freechips.rocketchip.subsystem.WithNBanks(1) ++
  new freechips.rocketchip.subsystem.WithInclusiveCache(nWays = 4, capacityKB = 128) ++
  new chipyard.config.WithSystemBusWidth(128) ++ new chipyard.RocketConfig)

/** Same four RUN diagnostic LEDs as the existing MemReq16 board configuration. */
class GemminiRocketZu19eg32x32Sp512Acc128100MHzScalePipeMemReq32RunLedConfig extends Config(
  new WithRoCCRunLedDebug ++
  new GemminiRocketZu19eg32x32Sp512Acc128100MHzScalePipeMemReq32Config)
