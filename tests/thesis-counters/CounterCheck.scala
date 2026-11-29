package gemmini

import chisel3._

/** Calibration checks the same monitor used in the full system. */
class ThesisPerfMonitorCheck extends Module {
  val io = IO(new Bundle {
    val begin = Input(Bool()); val end = Input(Bool()); val tag = Input(UInt(32.W))
    val eventIncrement = Input(UInt(64.W)); val byteIncrement = Input(UInt(64.W))
  })
  val m = Module(new ThesisPerfMonitor("calibration", Seq("events", "bytes")))
  m.io.begin := io.begin; m.io.end := io.end; m.io.tag := io.tag
  m.io.increment(0) := io.eventIncrement; m.io.increment(1) := io.byteIncrement
}

object ThesisPerfMonitorCheckMain extends App {
  _root_.circt.stage.ChiselStage.emitSystemVerilogFile(new ThesisPerfMonitorCheck,
    Array("--target-dir",args(0)),Array("--disable-all-randomization"))
}

