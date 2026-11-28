package gemmini

import chisel3._
import org.chipsalliance.cde.config.Parameters
import freechips.rocketchip.tile.{RocketTileParams, TileKey}

/** Exercise the real ExactGather queue, not a model of its busy expression. */
class GatherBusyCheck(implicit p: Parameters) extends Module {
  val io = IO(new Bundle {
    val inValid = Input(Bool())
    val inReady = Output(Bool())
    val funct = Input(UInt(7.W))
    val rs1 = Input(UInt(64.W))
    val rs2 = Input(UInt(64.W))
    val outReady = Input(Bool())
    val outValid = Output(Bool())
    val outFunct = Output(UInt(7.W))
    val outRs1 = Output(UInt(64.W))
    val outRs2 = Output(UInt(64.W))
    val dmaReady = Input(Bool())
    val dmaBusy = Input(Bool())
    val dmaCompleted = Input(Bool())
    val dmaValid = Output(Bool())
    val dmaSrc = Output(UInt(40.W))
    val dmaDst = Output(UInt(40.W))
    val dmaCols = Output(UInt(16.W))
    val dmaScale = Output(UInt(32.W))
    val busy = Output(Bool())
  })
  val dut = Module(new ExactGather(16, 40, 16, 32))
  dut.io.in.valid := io.inValid
  dut.io.in.bits := 0.U.asTypeOf(dut.io.in.bits)
  dut.io.in.bits.cmd.inst.funct := io.funct
  dut.io.in.bits.cmd.rs1 := io.rs1
  dut.io.in.bits.cmd.rs2 := io.rs2
  io.inReady := dut.io.in.ready
  dut.io.out.ready := io.outReady
  io.outValid := dut.io.out.valid
  io.outFunct := dut.io.out.bits.cmd.inst.funct
  io.outRs1 := dut.io.out.bits.cmd.rs1
  io.outRs2 := dut.io.out.bits.cmd.rs2
  dut.io.dma.req.ready := io.dmaReady
  dut.io.dma.busy := io.dmaBusy
  dut.io.dma.completed := io.dmaCompleted
  io.dmaValid := dut.io.dma.req.valid
  io.dmaSrc := dut.io.dma.req.bits.src
  io.dmaDst := dut.io.dma.req.bits.dst
  io.dmaCols := dut.io.dma.req.bits.cols
  io.dmaScale := dut.io.dma.req.bits.scale
  io.busy := dut.io.busy
}

object GatherBusyCheckMain extends App {
  implicit val p: Parameters = Parameters.empty.alterPartial {
    case TileKey => RocketTileParams()
  }
  _root_.circt.stage.ChiselStage.emitSystemVerilogFile(new GatherBusyCheck,
    Array("--target-dir", args(0)), Array("--disable-all-randomization"))
}
