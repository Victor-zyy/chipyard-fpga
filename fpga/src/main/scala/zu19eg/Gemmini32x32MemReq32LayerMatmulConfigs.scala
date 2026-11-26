package chipyard.fpga.zu19eg

import org.chipsalliance.cde.config.Config

/** WS-only whole-layer matmul frontend on the existing MemReq32 design.
  * Inherit the WS baseline directly, including its 20-bit array partial sums;
  * the abandoned BOTH/32-bit-array experiment is not part of this design.
  */
object Zu19egGemmini32x32MemReq32LayerMatmulConfigs {
  val inferenceConfig = Zu19egGemmini32x32MemReq32Configs.inferenceConfig.copy(
    dataflow = gemmini.Dataflow.WS,
    has_layer_matmul = true,
    headerFileName = "gemmini_params_zu19eg_32x32_sp512_acc128_memreq32_layer_matmul.h")
}

class GemminiRocketZu19eg32x32Sp512Acc128100MHzScalePipeMemReq32LayerMatmulConfig extends Config(
  new gemmini.DefaultGemminiConfig(Zu19egGemmini32x32MemReq32LayerMatmulConfigs.inferenceConfig) ++
  new WithZu19egPMU(8) ++ new WithZu19egTweaks(100.0) ++
  new freechips.rocketchip.subsystem.WithNBanks(1) ++
  new freechips.rocketchip.subsystem.WithInclusiveCache(nWays = 4, capacityKB = 128) ++
  new chipyard.config.WithSystemBusWidth(128) ++ new chipyard.RocketConfig)

class GemminiRocketZu19eg32x32Sp512Acc128100MHzScalePipeMemReq32LayerMatmulRunLedConfig extends Config(
  new WithRoCCRunLedDebug ++
  new GemminiRocketZu19eg32x32Sp512Acc128100MHzScalePipeMemReq32LayerMatmulConfig)
