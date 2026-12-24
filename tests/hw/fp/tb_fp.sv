`timescale 1ns/1ns
// rom_fp unit test: feeds a ROM file through the loader's write order (header at 0-15, PRG from 0, CHR from
// 0x200000), then done, and prints what rom_fp reports.
module tb_fp;
  reg clk = 0; always #5 clk = ~clk;
  reg downloading = 0, wr = 0, done = 0;
  reg [24:0] addr = 0; reg [7:0] data = 0; reg [63:0] flags = 0;
  wire is_bm, is_mt, legacy_ok; wire [31:0] fp128; wire [63:0] trail;
  rom_fp dut (.clk(clk), .downloading(downloading), .loader_write(wr), .loader_addr(addr), .loader_write_data(data),
              .loader_done(done), .loader_flags(flags), .is_bm(is_bm), .is_mt(is_mt), .fp128(fp128),
              .legacy_ok(legacy_ok), .trail(trail));
  task automatic put(input [24:0] a, input [7:0] d);
    @(posedge clk) begin addr <= a; data <= d; wr <= 1; end
    @(posedge clk) wr <= 0;   // two cycles: the address repeats once, as a held write would
    @(posedge clk);
  endtask
  string fn, name; integer fd, n, prg, chr; byte b[]; reg [63:0] fl;
  initial begin
    void'($value$plusargs("rom=%s", fn)); void'($value$plusargs("name=%s", name)); void'($value$plusargs("flags=%h", fl));
    fd = $fopen(fn, "rb"); b = new[4 * 1024 * 1024]; n = 0;
    while (!$feof(fd) && n < b.size()) begin int c; c = $fgetc(fd); if (c < 0) break; b[n] = c[7:0]; n++; end
    $fclose(fd);
    prg = b[4] * 16384; chr = b[5] * 8192;
    @(posedge clk) downloading <= 1; flags <= fl;
    repeat (4) @(posedge clk);
    for (int i = 0; i < 16; i++) put(25'(i), b[i]);
    for (int i = 0; i < prg; i++) put(25'(i), b[16 + i]);
    for (int i = 0; i < chr; i++) put(25'h200000 + 25'(i), b[16 + prg + i]);
    @(posedge clk) downloading <= 0;
    repeat (3) @(posedge clk); done <= 1; repeat (3) @(posedge clk);
    $display("%s %0h %08h %0d %0d %0d %016h", name, fl, fp128, legacy_ok, is_bm, is_mt, trail);
    $finish;
  end
endmodule
