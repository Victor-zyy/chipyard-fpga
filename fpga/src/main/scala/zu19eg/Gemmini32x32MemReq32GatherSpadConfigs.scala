package chipyard.fpga.zu19eg

import org.chipsalliance.cde.config.Config

/** Serial Gather -> SPAD -> LoopMatmul experiment. Original configurations and
  * their generated software headers remain selectable independently.
  */
object Zu19egGemmini32x32MemReq32GatherSpadConfigs {
  val inferenceConfig = Zu19egGemmini32x32MemReq32Configs.inferenceConfig.copy(
    has_exact_gather_spad = true,
    has_layer_matmul = false,
    headerFileName = "gemmini_params_zu19eg_32x32_sp512_acc128_memreq32_gather_spad.h")
}

class GemminiRocketZu19eg32x32Sp512Acc128100MHzScalePipeMemReq32GatherSpadConfig extends Config(
  new gemmini.DefaultGemminiConfig(Zu19egGemmini32x32MemReq32GatherSpadConfigs.inferenceConfig) ++
  new WithZu19egPMU(8) ++ new WithZu19egTweaks(100.0) ++
  new freechips.rocketchip.subsystem.WithNBanks(1) ++
  new freechips.rocketchip.subsystem.WithInclusiveCache(nWays = 4, capacityKB = 128) ++
  new chipyard.config.WithSystemBusWidth(128) ++ new chipyard.RocketConfig)

class GemminiRocketZu19eg32x32Sp512Acc128100MHzScalePipeMemReq32GatherSpadRunLedConfig extends Config(
  new WithRoCCRunLedDebug ++
  new GemminiRocketZu19eg32x32Sp512Acc128100MHzScalePipeMemReq32GatherSpadConfig)
