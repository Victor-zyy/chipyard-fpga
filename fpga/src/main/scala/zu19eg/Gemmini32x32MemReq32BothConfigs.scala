package chipyard.fpga.zu19eg

import chisel3._
import org.chipsalliance.cde.config.Config

/** Runtime-selectable WS/OS on the existing MemReq32 board design.
  * OS feeds each MAC result back into its accumulator: retain all 32 bits
  * through the array instead of the WS-only design's 20-bit partial sum.
  * Keep the existing WS-only configurations and generated headers available.
  */
object Zu19egGemmini32x32MemReq32BothConfigs {
  val inferenceConfig = Zu19egGemmini32x32MemReq32Configs.inferenceConfig.copy(
    dataflow = gemmini.Dataflow.BOTH,
    spatialArrayOutputType = SInt(32.W),
    headerFileName = "gemmini_params_zu19eg_32x32_sp512_acc128_memreq32_both.h")
}

class GemminiRocketZu19eg32x32Sp512Acc128100MHzScalePipeMemReq32BothConfig extends Config(
  // Instantiate one shared array supporting both dataflows.
  new gemmini.DefaultGemminiConfig(Zu19egGemmini32x32MemReq32BothConfigs.inferenceConfig) ++
  new WithZu19egPMU(8) ++ new WithZu19egTweaks(100.0) ++
  new freechips.rocketchip.subsystem.WithNBanks(1) ++
  new freechips.rocketchip.subsystem.WithInclusiveCache(nWays = 4, capacityKB = 128) ++
  new chipyard.config.WithSystemBusWidth(128) ++ new chipyard.RocketConfig)

class GemminiRocketZu19eg32x32Sp512Acc128100MHzScalePipeMemReq32BothRunLedConfig extends Config(
  new WithRoCCRunLedDebug ++
  new GemminiRocketZu19eg32x32Sp512Acc128100MHzScalePipeMemReq32BothConfig)
