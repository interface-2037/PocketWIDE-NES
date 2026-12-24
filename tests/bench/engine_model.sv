// A stand-in for the save-state engine (savestates.vhd) as the controller sees it: the same bus handshake
// (one-cycle req, wait for ack), the same header word and check, and the same SDRAM byte accesses between
// words (reads while saving; writes while loading, the last one still running when the next word is asked for).
// The "game" is a counter that moves while the NES runs and isn't paused; a state holds it, so a load can be
// checked word by word.
module engine_model #(parameter [1:0] GAME = 2'd1, parameter [1:0] LAY = 2'd2, parameter integer N = 609) (
    input wire clk,
    input wire nes_run,
    input wire pausecore,
    input wire ss_save,
    input wire ss_load,
    output reg [63:0] ss_din = 0,
    input wire [63:0] ss_dout,
    output reg ss_rnw = 0,
    output reg ss_req = 0,
    input wire ss_ack,
    output wire ss_busy,
    output reg ss_loaded = 0,
    output reg sleep_savestate = 0,
    output reg [24:0] sd_addr = 0,
    output reg sd_rd = 0,
    output reg sd_wr = 0,
    output reg [7:0] sd_din = 0
);
  reg [31:0] gen = 32'h100;
  reg paused = 0;
  reg [5:0] pdly = 0;
  reg [11:0] tick = 0;
  integer st = 0, settle = 0, k = 0, n = 0, bi = 0, slow = 0;
  reg [31:0] id = 0;
  integer mism = 0, refused = 0, loads_ok = 0, loads_bad = 0, saves = 0;
  reg saving = 0;
  integer wrc = 0;

  function automatic [63:0] word(input [31:0] g, input integer kk);
    word = {g ^ (kk * 32'h01000193), kk[31:0] ^ 32'hA5A5A5A5};
  endfunction
  wire [31:0] hdr_mine = {4'hA, 4'd1, LAY, GAME, 20'(N * 2)};

  assign ss_busy = st != 0;

  always @(posedge clk) begin
    // the game moves while it runs
    if (pausecore) begin if (pdly != 30) pdly <= pdly + 1; end else pdly <= 0;
    paused <= pausecore && pdly == 30;
    if (nes_run && !pausecore && !paused) begin
      tick <= tick + 1;
      if (tick == 2000) begin tick <= 0; gen <= gen + 1; end
    end
    ss_req <= 0;
    ss_loaded <= 0;
    case (st)
      0: begin
        sleep_savestate <= 0;
        if (ss_save) begin st <= 1; saving <= 1; sleep_savestate <= 1; settle <= 0; end
        else if (ss_load) begin st <= 1; saving <= 0; sleep_savestate <= 1; settle <= 0; end
      end
      1: if (paused) begin
        if (settle < 20) settle <= settle + 1;
        else if (saving) begin
          ss_din <= {hdr_mine, gen}; ss_rnw <= 0; ss_req <= 1; k <= 0; st <= 10;
        end else begin
          ss_rnw <= 1; ss_req <= 1; st <= 20;
        end
      end
      // save
      10: if (ss_ack) begin
        if (k + 1 == N) begin st <= 0; saves <= saves + 1; end
        else if (k + 1 >= 8) begin k <= k + 1; bi <= 0; slow <= 0; st <= 11; end
        else begin k <= k + 1; ss_din <= word(gen, k + 1); ss_req <= 1; end
      end
      11: begin  // 8 byte reads, 8 clocks each
        slow <= slow + 1;
        if (slow == 0) begin sd_rd <= 1; sd_addr <= 25'h0200000 + k * 8 + bi; end
        if (slow == 6) sd_rd <= 0;
        if (slow == 7) begin
          slow <= 0;
          if (bi == 7) begin ss_din <= word(gen, k); ss_req <= 1; st <= 10; end
          else bi <= bi + 1;
        end
      end
      // load
      20: if (ss_ack) begin
        if (ss_dout[63:32] != hdr_mine) begin refused <= refused + 1; st <= 0; end
        else begin id <= ss_dout[31:0]; mism <= 0; k <= 1; ss_req <= 1; st <= 21; end
      end
      21: if (ss_ack) begin
        if (ss_dout != word(id, k)) begin mism <= mism + 1; if (mism < 4) $display("  [eng] load word %0d got %h want %h", k, ss_dout, word(id, k)); end
        if (k + 1 == N) st <= 23;
        else begin bi <= 0; slow <= 0; st <= 22; end
      end
      22: begin  // 8 byte writes, 8 clocks each; ask for the next word as the last one starts
        slow <= slow + 1;
        if (slow == 0) begin sd_wr <= 1; wrc <= 0; sd_addr <= 25'h0200000 + k * 8 + bi; sd_din <= bi[7:0]; end
        if (slow == 0 && bi == 7) begin k <= k + 1; ss_req <= 1; st <= 21; end
        if (slow == 7) begin slow <= 0; bi <= bi + 1; end
      end
      23: begin
        if (mism == 0) begin gen <= id; ss_loaded <= 1; loads_ok <= loads_ok + 1; end
        else begin gen <= 32'hBAD; loads_bad <= loads_bad + 1; end
        st <= 0;
      end
    endcase
    // a write drops 6 clocks after it starts, also while the engine waits for the next word
    if (sd_wr) begin wrc <= wrc + 1; if (wrc == 5) sd_wr <= 0; end
  end
endmodule
