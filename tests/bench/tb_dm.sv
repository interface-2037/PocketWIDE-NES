// 3.0 bench for resume_port's new users: map-program DMA reads (dm) and package writes (pk), mixed with the
// controller's resume-buffer word moves (rs), on the SDRAM model with the other channels taking turns at random.
// Checks every DMA byte, every rs read-back, and that every package byte lands at 0x1E00000.
`timescale 1ns/1ps
module tb_dm;
  reg clk85 = 0, clkppu = 0;
  always #5.82 clk85 = ~clk85;
  always #23.28 clkppu = ~clkppu;
  reg rs_req = 0, rs_we = 0, dm_req = 0, pk_wr = 0;
  reg [12:0] rs_idx = 0;
  reg [63:0] rs_wdata = 0;
  wire [63:0] rs_rdata, dm_rdata;
  wire rs_done, dm_done;
  reg [21:0] dm_addr = 0;
  reg [15:0] pk_addr = 0;
  reg [7:0] pk_dout = 0;
  wire [24:0] ch2_addr;
  wire ch2_wr, ch2_rd, save_busy;
  wire [7:0] ch2_din, save_dout;
  resume_port rp (
      .clk(clk85), .rs_req(rs_req), .rs_we(rs_we), .rs_idx(rs_idx), .rs_wdata(rs_wdata), .rs_rdata(rs_rdata),
      .rs_done(rs_done), .sleep_savestate(1'b0), .ss_sdram_addr(25'd0), .ss_sdram_rd(1'b0), .ss_sdram_wr(1'b0),
      .ss_sdram_din(8'd0), .rb_wr(1'b0), .rb_rd(1'b0), .rb_addr(16'd0), .rb_dout(8'd0),
      .dm_req(dm_req), .dm_addr(dm_addr), .dm_rdata(dm_rdata), .dm_done(dm_done),
      .pk_wr(pk_wr), .pk_addr(pk_addr), .pk_dout(pk_dout),
      .save_addr(18'd0), .sd_buff_wr(1'b0), .sd_buff_rd(1'b0), .sd_buff_dout(8'd0), .clearing_ram(1'b0),
      .save_busy(save_busy), .save_dout(save_dout), .ch2_addr(ch2_addr), .ch2_wr(ch2_wr), .ch2_rd(ch2_rd),
      .ch2_din(ch2_din));
  sdram_model sd (.clk(clk85), .ch2_addr(ch2_addr), .ch2_rd(ch2_rd), .ch2_wr(ch2_wr), .ch2_din(ch2_din),
      .ch2_dout(save_dout), .ch2_busy(save_busy), .noise(1'b1));

  integer fails = 0, dm_n = 0, rs_n = 0, pk_n = 0;
  logic [7:0] pkimg [0:1023];
  logic [63:0] rsmem [0:63];
  function automatic [7:0] expect8(input [24:0] a);
    if (a >= 25'h1E00000 && a < 25'h1E00400 && pk_done_upto > (a - 25'h1E00000)) expect8 = pkimg[a - 25'h1E00000];
    else expect8 = 8'h5A ^ a[7:0];
  endfunction
  integer pk_done_upto = 0;
  always @(posedge clk85) if (sd.state == 6 && sd.mine && sd.we && sd.a >= 25'h1E00000 && sd.a < 25'h1E00400 && sd.data !== pkimg[sd.a - 25'h1E00000])
    $display("%t WRONG pk write a=%h d=%h want %h", $time, sd.a, sd.data, pkimg[sd.a - 25'h1E00000]);
  integer pkw_cnt = 0;
  always @(posedge clk85) if (sd.state == 6 && sd.mine && sd.we && sd.a >= 25'h1E00000) pkw_cnt++;

  // the package: 1024 bytes written as the Pocket's data_loader would (3-clock pulses, ~28 PPU clocks apart)
  initial begin
    for (int i = 0; i < 1024; i++) pkimg[i] = 8'(i * 37 + 11);
    repeat (50) @(posedge clkppu);
    for (int i = 0; i < 1024; i++) begin
      pk_addr <= 16'(i); pk_dout <= pkimg[i];
      @(posedge clkppu); pk_wr <= 1; repeat (3) @(posedge clkppu); pk_wr <= 0;
      repeat (25) @(posedge clkppu);
      pk_n++;
    end
    repeat (200) @(posedge clk85);
    pk_done_upto = 1024;
  end
  // the controller: write then read back 64 words of the resume buffer, at random times
  initial begin
    repeat (300) @(posedge clkppu);
    for (int i = 0; i < 64; i++) begin
      rsmem[i] = {$urandom, $urandom};
      rs_idx <= 13'(i); rs_we <= 1; rs_wdata <= rsmem[i];
      @(posedge clkppu); rs_req <= ~rs_req;
      wait (rs_done == rs_req); repeat ($urandom_range(0, 40)) @(posedge clkppu);
      rs_n++;
    end
    for (int i = 0; i < 64; i++) begin
      rs_idx <= 13'(i); rs_we <= 0;
      @(posedge clkppu); rs_req <= ~rs_req;
      wait (rs_done == rs_req); @(posedge clkppu);
      if (rs_rdata !== rsmem[i]) begin fails++; $display("FAIL rs word %0d: %h want %h", i, rs_rdata, rsmem[i]); end
      rs_n++;
    end
  end
  // the map program: 400 DMA reads anywhere (ROM area, package area)
  initial begin
    repeat (100) @(posedge clkppu);
    for (int i = 0; i < 400; i++) begin
      logic [24:0] a;
      a = (i % 3 == 0) ? 25'h1E00000 + 25'($urandom_range(0, 127) * 8) : 25'($urandom_range(0, 25'h3FFFF) * 8);
      dm_addr <= a[24:3];
      @(posedge clkppu); dm_req <= ~dm_req;
      wait (dm_done == dm_req); @(posedge clkppu);
      for (int j = 0; j < 8; j++) begin
        logic [7:0] e = expect8(a + 25'(j));
        // a package byte may or may not be written yet while the package is still arriving: accept either
        if (dm_rdata[8*j +: 8] !== e && !(a >= 25'h1E00000 && pk_done_upto == 0 &&
            (dm_rdata[8*j +: 8] === pkimg[a - 25'h1E00000 + 25'(j)] || dm_rdata[8*j +: 8] === (8'h5A ^ 8'(a + 25'(j)))))) begin
          fails++; if (fails < 10) $display("FAIL dm %h byte %0d: %h want %h", a, j, dm_rdata[8*j +: 8], e);
        end
      end
      dm_n++;
    end
  end
  initial begin
    wait (dm_n == 400 && rs_n == 128 && pk_done_upto == 1024);
    for (int i = 0; i < 1024; i++)
      if (sd.rd8(25'h1E00000 + 25'(i)) !== pkimg[i]) begin fails++; if (fails < 20) $display("FAIL pk byte %0d", i); end
    $display("pk writes seen %0d", pkw_cnt); $display("== dm/pk/rs: %0d DMA reads, %0d resume words, %0d package bytes, %0d failures ==", dm_n, rs_n, pk_n, fails);
    $display(fails ? "FAIL" : "PASS");
    $finish;
  end
  initial begin #50ms; $display("TIMEOUT dm=%0d rs=%0d pk=%0d", dm_n, rs_n, pk_n); $finish; end
endmodule
