`timescale 1ns/1ps
// pk_session (candidate) unit test: Pocket loads as the bridge command sees them, package bytes as the data loader
// writes them.
module tb_pksess;
  reg c74 = 0, c21 = 0; always #6.7 c74 = ~c74; always #23.3 c21 = ~c21;
  reg rq = 0, ac = 0, wr = 0; reg [15:0] id = 0; reg [31:0] sz = 0, ba = 0;
  wire fresh; wire [16:0] size, count;
  pk_session dut (.clk_74a(c74), .requestwrite(rq), .requestwrite_id(id), .requestwrite_size(sz), .allcomplete(ac),
                  .bridge_wr(wr), .bridge_addr(ba), .clk(c21), .fresh(fresh), .size(size), .count(count));
  integer fails = 0;
  task check(input bit ok, input string what); if (ok) $display("  PASS %s", what); else begin $display("  FAIL %s", what); fails++; end endtask
  task req(input [15:0] i, input [31:0] s); @(posedge c74) begin rq <= 1; id <= i; sz <= s; ac <= 0; end @(posedge c74) rq <= 0; endtask
  task done(); repeat (4) @(posedge c74); @(posedge c74) ac <= 1; repeat (30) @(posedge c21); endtask
  task bytes(input integer n);   // the bridge writes words; a write to another slot's window doesn't count
    for (int i = 0; i < (n + 3) / 4; i++) begin @(posedge c74) begin wr <= 1; ba <= 32'h60000000 + 4 * i; end @(posedge c74) wr <= 0; end
    @(posedge c74) begin wr <= 1; ba <= 32'h50000000; end @(posedge c74) wr <= 0;
  endtask
  initial begin
    repeat (5) @(posedge c74);
    req(0, 40976); req(12, 0); done();
    check(!fresh && count == 0, "load 1: cartridge, no package: not fresh");
    req(0, 40976); req(13, 992); bytes(992); done();
    check(fresh && size == 992 && count == 992, $sformatf("load 2: package of 992 bytes: fresh, size %0d, count %0d", size, count));
    req(0, 40976); done();
    check(!fresh && count == 0, "load 3: same cartridge, no package this time: not fresh, count cleared");
    req(13, 992); bytes(500); req(0, 40976); done();
    check(fresh && size == 992 && count == 500, $sformatf("load 4: package first, cut off at 500 bytes: count %0d of size %0d", count, size));
    req(0, 40976); req(13, 500); bytes(500); done();
    check(fresh && size == 500 && count == 500, "load 5: a shorter file: size and count 500");
    req(13, 200000); done();
    check(fresh && size == 17'h1FFFF, "load 6: a size over 64 KB reads as too big");
    $display("== pk_session: %0d failures ==", fails); $finish;
  end
endmodule
