package chipyard.fpga.zu19eg

import org.chipsalliance.cde.config.Config

/** Independent full Rocket/Gemmini TestHarness configuration. Board configs
  * and counter CSR ABI remain unchanged. Not an FPGA synthesis configuration.
  */
class GemminiThesisCountersSimConfig extends Config(
  new Config((site, here, up) => { case gemmini.GemminiThesisPerfKey => true }) ++
  new gemmini.DefaultGemminiConfig(
    Zu19egGemmini32x32MemReq32GatherSpadConfigs.inferenceConfig.copy(
      headerFileName = "gemmini_params_thesis_counters_sim.h")) ++
  new chipyard.config.WithUniformBusFrequencies(100.0) ++
  new WithZu19egFrequency(100.0) ++
  new chipyard.config.WithSystemBusWidth(128) ++
  new RocketZu19egSimConfig)
