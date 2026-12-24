`timescale 1ns/1ns
// The real game loader reads a header; ss_layout (3.0.1) and beta 2's conditions (ss_layout_beta2, extracted from
// d5011b5 by run.sh) say which short state the cart gets.
module tb_lay;
  reg clk = 0; always #5 clk = ~clk;
  reg reset = 1, downloading = 0, iclk = 0; reg [7:0] ind = 0;
  wire [63:0] flags; wire [24:0] ma; wire [7:0] md; wire mw, busy, done, err, rl; wire [9:0] pm, cm;
  GameLoader gl (.clk(clk), .reset(reset), .downloading(downloading), .filetype(8'h02), .is_bios(1'b0), .indata(ind),
                 .indata_clk(iclk), .mem_addr(ma), .mem_data(md), .mem_write(mw), .mapper_flags(flags), .prg_mask(pm),
                 .chr_mask(cm), .busy(busy), .done(done), .error(err), .rom_loaded(rl));
  wire l_new, s_new, l_old, s_old;
  ss_layout nw (.mapper_flags(flags), .ss_mt(1'b0), .ss_lite(l_new), .ss_short3(s_new));
  ss_layout_beta2 od (.mapper_flags(flags), .ss_mt(1'b0), .ss_lite(l_old), .ss_short3(s_old));
  string name, hs; reg [127:0] h;
  initial begin
    void'($value$plusargs("name=%s", name)); void'($value$plusargs("hdr=%h", h));
    repeat (3) @(posedge clk); reset = 0; downloading = 1;
    for (int i = 0; i < 16; i++) begin
      @(posedge clk) begin ind = h[127 - 8 * i -: 8]; iclk = 1; end
      @(posedge clk) iclk = 0;
    end
    repeat (3) @(posedge clk);
    $display("%s new %0d %0d beta2 %0d %0d", name, l_new, s_new, l_old, s_old);
    $finish;
  end
endmodule
