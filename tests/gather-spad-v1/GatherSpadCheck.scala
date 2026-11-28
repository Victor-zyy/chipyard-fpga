package gemmini

import chisel3._
import chisel3.util._
import org.chipsalliance.cde.config.Parameters
import freechips.rocketchip.tile.{RocketTileParams, TileKey}

/** Real frontend with externally controlled DMA acceptance/completion. */
class GatherSpadFrontendCheck extends Module {
  implicit val p: Parameters = Parameters.empty.alterPartial { case TileKey => RocketTileParams() }
  val io = IO(new Bundle {
    val inValid = Input(Bool()); val inReady = Output(Bool())
    val funct = Input(UInt(7.W)); val rs1 = Input(UInt(64.W)); val rs2 = Input(UInt(64.W))
    val outReady = Input(Bool()); val outValid = Output(Bool())
    val outFunct = Output(UInt(7.W))
    val dmaReady = Input(Bool()); val dmaBusy = Input(Bool()); val dmaCompleted = Input(Bool())
    val dmaValid = Output(Bool()); val src = Output(UInt(40.W)); val dst = Output(UInt(40.W))
    val dstSpad = Output(Bool()); val lane = Output(UInt(16.W)); val cols = Output(UInt(16.W))
    val scale = Output(UInt(32.W)); val busy = Output(Bool())
  })
  val dut = Module(new ExactGather(32, 40, 16, 32, spadEnabled=true))
  dut.io.in.valid := io.inValid; dut.io.in.bits := 0.U.asTypeOf(dut.io.in.bits)
  dut.io.in.bits.cmd.inst.funct := io.funct
  dut.io.in.bits.cmd.rs1 := io.rs1; dut.io.in.bits.cmd.rs2 := io.rs2
  io.inReady := dut.io.in.ready
  dut.io.out.ready := io.outReady; io.outValid := dut.io.out.valid
  io.outFunct := dut.io.out.bits.cmd.inst.funct
  dut.io.dma.req.ready := io.dmaReady; dut.io.dma.busy := io.dmaBusy
  dut.io.dma.completed := io.dmaCompleted
  io.dmaValid := dut.io.dma.req.valid; io.src := dut.io.dma.req.bits.src
  io.dst := dut.io.dma.req.bits.dst; io.dstSpad := dut.io.dma.req.bits.dstSpad
  io.lane := dut.io.dma.req.bits.dstLane; io.cols := dut.io.dma.req.bits.cols
  io.scale := dut.io.dma.req.bits.scale; io.busy := dut.io.busy
}

/** Real writer, shared production arbiter, and real single-ported SRAM banks.
  * allowWrite injects bank backpressure; normal writes exercise priority.
  */
class GatherSpadWriterCheck extends Module {
  val io = IO(new Bundle {
    val inValid = Input(Bool()); val inReady = Output(Bool())
    val row = Input(UInt(40.W)); val lane = Input(UInt(16.W)); val cols = Input(UInt(16.W))
    val data = Input(UInt(256.W)); val tag = Input(UInt(5.W))
    val allowWrite = Input(UInt(4.W)); val normalValid = Input(UInt(4.W))
    val normalRow = Input(UInt(6.W)); val normalData = Input(UInt(256.W)); val normalMask = Input(UInt(32.W))
    val writeFire = Output(UInt(4.W)); val gatherFire = Output(Bool())
    val writtenTag = Output(UInt(5.W))
    val writeRow = Output(Vec(4, UInt(6.W))); val writeData = Output(Vec(4, UInt(256.W)))
    val writeMask = Output(Vec(4, UInt(32.W)))
    val busy = Output(Bool()); val accepted = Output(UInt(32.W)); val committed = Output(UInt(32.W))
    val blocked = Output(UInt(32.W)); val stalled = Output(Bool())
    val readValid = Input(Bool()); val readBank = Input(UInt(2.W)); val readRow = Input(UInt(6.W))
    val readReady = Output(Bool()); val readOutValid = Output(Bool()); val readData = Output(UInt(256.W))
  })
  val w = Module(new ExactGatherSpadWriter(32, 4, 64, 40, 5))
  val a = Module(new ExactGatherSpadWriteArbiter(32, 4, 64, 5))
  a.io.gather <> w.io.out
  w.io.in.valid := io.inValid
  w.io.in.bits.row := io.row; w.io.in.bits.lane := io.lane; w.io.in.bits.cols := io.cols
  w.io.in.bits.data := io.data; w.io.in.bits.tag := io.tag
  io.inReady := w.io.in.ready; io.busy := w.io.busy
  io.accepted := w.io.accepted; io.committed := w.io.committed
  io.blocked := w.io.blockedCycles; io.stalled := w.io.stalled
  io.gatherFire := w.io.out.fire; io.writtenTag := w.io.out.bits.tag
  val fired = Wire(Vec(4, Bool()))
  val readValid = Wire(Vec(4, Bool())); val readData = Wire(Vec(4, UInt(256.W)))
  io.readReady := false.B
  for (i <- 0 until 4) {
    a.io.normal(i).valid := io.normalValid(i)
    a.io.normal(i).addr := io.normalRow
    a.io.normal(i).data := io.normalData
    a.io.normal(i).mask := io.normalMask.asBools
    val bank = Module(new ScratchpadBank(64, 256, 1, true, false, false))
    bank.io.write.valid := a.io.bank(i).valid && io.allowWrite(i)
    a.io.bank(i).ready := bank.io.write.ready && io.allowWrite(i)
    bank.io.write.addr := a.io.bank(i).addr
    bank.io.write.data := a.io.bank(i).data
    bank.io.write.mask := a.io.bank(i).mask
    fired(i) := bank.io.write.fire
    io.writeRow(i) := a.io.bank(i).addr
    io.writeData(i) := a.io.bank(i).data
    io.writeMask(i) := a.io.bank(i).mask.asUInt
    bank.io.read.req.valid := io.readValid && io.readBank === i.U
    bank.io.read.req.bits.addr := io.readRow; bank.io.read.req.bits.fromDMA := false.B
    bank.io.read.resp.ready := true.B
    when (io.readBank === i.U) { io.readReady := bank.io.read.req.ready }
    readValid(i) := bank.io.read.resp.valid
    readData(i) := bank.io.read.resp.bits.data
  }
  io.writeFire := fired.asUInt
  io.readOutValid := readValid.asUInt.orR
  io.readData := Mux1H(readValid, readData)
}

object GatherSpadCheckMain extends App {
  val out=args(0)
  _root_.circt.stage.ChiselStage.emitSystemVerilogFile(new GatherSpadFrontendCheck,
    Array("--target-dir", out+"/frontend"), Array("--disable-all-randomization"))
  _root_.circt.stage.ChiselStage.emitSystemVerilogFile(new GatherSpadWriterCheck,
    Array("--target-dir", out+"/writer"), Array("--disable-all-randomization"))
}
