// The access manager of rtl/upstream/sdram.sv (same request, busy and read-cache rules), with a memory array
// in place of the chip, and a second requester that keeps the controller busy at random (CPU, PPU, refresh).
module sdram_model (
    input wire clk,
    input wire [24:0] ch2_addr,
    input wire ch2_rd,
    input wire ch2_wr,
    input wire [7:0] ch2_din,
    output reg [7:0] ch2_dout = 0,
    output reg ch2_busy = 0,
    input wire noise   // the other channels and refresh take turns
);
  localparam STATE_IDLE = 0, STATE_START = 1, STATE_READY = 6;
  reg [2:0] state = 0;
  reg [24:0] a;
  reg [7:0] data;
  reg we, ram_req, mine;
  reg old_rd = 0, old_wr = 0;
  reg [24:1] last_a = '1;
  reg [15:0] last_data;
  byte mem [int];
  integer lfsr = 32'h1234567;
  integer writes = 0, reads = 0;

  function automatic [7:0] rd8(input [24:0] ad);
    rd8 = mem.exists(ad) ? mem[ad] : 8'h5A ^ ad[7:0];
  endfunction

  wire waiting2 = (~old_rd & ch2_rd) | (~old_wr & ch2_wr);
  reg [1:0] lost = 0;
  always @(posedge clk) begin
    lfsr <= {lfsr[30:0], lfsr[31] ^ lfsr[21] ^ lfsr[1] ^ lfsr[0]};
    old_rd <= old_rd & ch2_rd;
    old_wr <= old_wr & ch2_wr;
    if (state == STATE_IDLE) begin
      ch2_busy <= 0;
      mine <= 0;
      // The real controller serves ch0 (CPU) and ch1 (PPU) first, but each of those asks at most once
      // between two of channel 2's turns, so a waiting channel 2 request loses at most 2 turns.
      if (noise && lfsr[3:0] < 4 && !(waiting2 && lost >= 2)) begin
        if (waiting2) lost <= lost + 1;
        state <= STATE_START;  // another channel's access
      end else if ((~old_rd & ch2_rd) | (~old_wr & ch2_wr)) begin
        old_rd <= ch2_rd;
        old_wr <= ch2_wr;
        we <= ch2_wr;
        a <= ch2_addr;
        data <= ch2_din;
        ram_req <= ch2_wr || (last_a != ch2_addr[24:1]);
        last_a <= ch2_wr ? '1 : ch2_addr[24:1];
        ch2_busy <= 1;
        mine <= 1;
        lost <= 0;
        state <= STATE_START;
      end
    end else begin
      state <= state == STATE_READY ? STATE_IDLE : state + 1;
      if (state == STATE_READY) begin
        ch2_busy <= 0;
        if (mine) begin
          if (ram_req) begin
            if (we) begin mem[a] = data; ch2_dout <= data; writes <= writes + 1; end
            else begin
              ch2_dout <= rd8(a);
              last_data <= a[0] ? {rd8(a), rd8({a[24:1], 1'b0})} : {rd8({a[24:1], 1'b1}), rd8(a)};
              reads <= reads + 1;
            end
          end else ch2_dout <= a[0] ? last_data[15:8] : last_data[7:0];
        end
      end
    end
  end
endmodule
