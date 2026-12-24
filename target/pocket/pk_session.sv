// Candidate (branch v3-pkg-session, not built): what data slot 13 got in the current load, so the map program can
// tell a package written in this load from one an earlier load left in SDRAM (beta2 can't: see tests/swap).
// A load is every slot write request from the Pocket until it says all complete. Slot 13's request carries the
// file's size; the core counts the bytes the bridge delivered to slot 13's window (whole words). A load that doesn't write slot 13 leaves fresh low.
module pk_session (
    input wire clk_74a,
    input wire requestwrite,            // core_bridge_cmd: the Pocket starts writing a data slot
    input wire [15:0] requestwrite_id,
    input wire [31:0] requestwrite_size,
    input wire allcomplete,             // ... and has finished all of them
    input wire bridge_wr,               // a bridge write ...
    input wire [31:0] bridge_addr,      // ... to slot 13's window (0x6xxxxxxx) is 4 package bytes
    input wire clk,                     // the reader's clock (the map program's)
    output wire fresh,                  // synced to clk
    output wire [16:0] size,            // synced (settles long before allcomplete reaches the reader)
    output wire [16:0] count            // bytes of slot 13 delivered in this load, in whole words (saturates)
);
  reg open = 1'b0, fresh_74 = 1'b0;
  reg [16:0] size_74 = 17'd0, count_74 = 17'd0;
  always @(posedge clk_74a) begin
    if (requestwrite) begin
      if (!open) begin open <= 1'b1; fresh_74 <= 1'b0; size_74 <= 17'd0; count_74 <= 17'd0; end
      if (requestwrite_id == 16'd13) begin
        fresh_74 <= 1'b1;
        size_74 <= requestwrite_size > 32'h10000 ? 17'h1FFFF : requestwrite_size[16:0];
      end
    end else begin
      if (allcomplete) open <= 1'b0;
      if (bridge_wr && bridge_addr[31:28] == 4'h6 && count_74 < 17'h1FFFC) count_74 <= count_74 + 17'd4;
    end
  end
  reg [1:0] fresh_s = 2'd0;
  reg [16:0] size_s0 = 17'd0, size_s = 17'd0, count_s0 = 17'd0, count_s = 17'd0;
  always @(posedge clk) begin
    fresh_s <= {fresh_s[0], fresh_74};
    size_s0 <= size_74; size_s <= size_s0;        // both settle long before allcomplete reaches the reader
    count_s0 <= count_74; count_s <= count_s0;
  end
  assign fresh = fresh_s[1];
  assign size = size_s;
  assign count = count_s;
endmodule
