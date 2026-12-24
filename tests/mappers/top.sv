// one upstream mapper module, always enabled, for the mapper bench (MOD picks it)
module top(input clk, input ce, input cpu_ce, input [63:0] flags, input [15:0] prg_ain, input prg_read, input prg_write,
  input [7:0] prg_din, input [13:0] chr_ain, input chr_read, input enable,
  output [21:0] prg_aout, output [21:0] chr_aout, output vram_a10, output vram_ce, output irq, output prg_allow, output chr_allow);
  wire [21:0] pa, ca; wire [7:0] pd, cd; wire pal, cal, va, vc, iq; wire [15:0] fo, au;
  assign prg_aout = pa; assign chr_aout = ca; assign vram_a10 = va; assign vram_ce = vc; assign irq = iq;
  assign prg_allow = pal; assign chr_allow = cal;
  `MOD u (.clk(clk), .ce(ce), .enable(enable), .flags(flags), .prg_ain(prg_ain), .prg_aout_b(pa), .prg_read(prg_read),
    .prg_write(prg_write), .prg_din(prg_din), .prg_dout_b(pd), .prg_allow_b(pal), .chr_ain(chr_ain), .chr_aout_b(ca),
    .chr_read(chr_read), .chr_allow_b(cal), .vram_a10_b(va), .vram_ce_b(vc), .irq_b(iq), .flags_out_b(fo),
    .audio_in(16'd0), .audio_b(au)
    `ifdef CHRDOUT , .chr_dout_b(cd) `endif
    `ifdef AINO , .chr_ain_o(chr_ain), .paused(1'b0) `endif
    `ifdef M2INV , .m2_inv(cpu_ce) `endif
    , .SaveStateBus_Din(64'd0), .SaveStateBus_Adr(10'd0), .SaveStateBus_wren(1'b0), .SaveStateBus_rst(1'b0),
    .SaveStateBus_load(1'b0), .SaveStateBus_Dout());
endmodule
