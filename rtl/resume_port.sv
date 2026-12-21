// PocketWIDE NES auto-resume (2.0.0-beta4): SDRAM channel 2 for the resume buffer.
//
// The game's resume file (data slot 12) lives in SDRAM at 0x1F00000, 32 KB at most, in the same format as a
// save state: file byte 8i+j is byte j (bits 8j+7:8j) of state word i.
//
// Channel 2 has four users, first one first:
//   rs:     save_state_controller, one 64-bit word of the buffer at a time (rs_req and rs_done toggle).
//           It waits until the channel has been quiet for 16 clocks (no save-state engine access, no save file
//           or resume file transfer, no RAM clear), takes it, moves 8 bytes, gives it back. The save-state
//           engine is waiting on the controller meanwhile, so it doesn't touch the channel.
//   engine: the save-state engine's own memory (CHR and cart RAM), while it runs (sleep_savestate).
//   rb:     the Pocket reading or writing the resume file (core_top's data_loader/data_unloader at 0x50000000).
//   save:   the Pocket reading or writing the save file, and the RAM clear after a load.
// The Pocket moves one data slot at a time, so rb and save never overlap; whichever is active picks the address.
//
// The SDRAM controller starts a request on a rising read or write seen while it isn't busy, and holds a
// request that is still high until it can take it; busy goes high when it takes it and low with the data.

module resume_port (
    input wire clk,  // clk_85_9, the SDRAM's clock

    // save_state_controller (clk_ppu_21_47; everything is stable before rs_req toggles)
    input wire rs_req,
    input wire rs_we,
    input wire [11:0] rs_idx,
    input wire [63:0] rs_wdata,
    output reg [63:0] rs_rdata = 0,
    output reg rs_done = 0,

    // the save-state engine
    input wire sleep_savestate,
    input wire [24:0] ss_sdram_addr,
    input wire ss_sdram_rd,
    input wire ss_sdram_wr,
    input wire [7:0] ss_sdram_din,

    // the resume file (the Pocket)
    input wire rb_wr,
    input wire rb_rd,
    input wire [14:0] rb_addr,
    input wire [7:0] rb_dout,

    // the save file (the Pocket) and the RAM clear
    input wire [17:0] save_addr,
    input wire sd_buff_wr,
    input wire sd_buff_rd,
    input wire [7:0] sd_buff_dout,
    input wire clearing_ram,

    // channel 2
    input wire save_busy,
    input wire [7:0] save_dout,
    output wire [24:0] ch2_addr,
    output wire ch2_wr,
    output wire ch2_rd,
    output wire [7:0] ch2_din
);
  localparam [6:0] RB_PREFIX = 7'b1111100;  // 0x1F00000

  reg rs_own = 0, rs_rd = 0, rs_wr = 0;
  reg [24:0] rs_addr = 0;
  reg [7:0] rs_din = 0;
  reg [2:0] rs_req_s = 0;
  reg [2:0] rs_st = 0;
  reg [2:0] rs_j = 0;
  reg [3:0] rs_quiet = 0;

  // SDRAM controller only sees a rising read or write on a cycle it isn't busy
  wire save_wr = sd_buff_wr && ~save_busy;
  wire save_rd = sd_buff_rd && ~save_busy;

  // A resume file write from the Pocket is a 3-PPU-clock pulse (12 of these clocks). The CPU and PPU channels
  // go first, so the controller can take longer than that to get to it; a dropped pulse would lose the byte.
  // So each write is kept here until the controller has taken it (busy), and the next one is 28 clocks away.
  reg [1:0] rbw_s = 0;
  reg rbw_pend = 0;
  reg [14:0] rbw_addr = 0;
  reg [7:0] rbw_din = 0;
  wire rb_sel = ~rs_own && ~sleep_savestate;
  always @(posedge clk) begin
    rbw_s <= {rbw_s[0], rb_wr};
    if (rbw_s == 2'b01) begin  // one clock after it rose: the address and byte are settled
      rbw_pend <= 1;
      rbw_addr <= rb_addr;
      rbw_din  <= rb_dout;
    end else if (rbw_pend && rb_sel && save_busy) rbw_pend <= 0;  // taken
  end
  wire rb_act = rbw_pend || rb_rd;

  assign ch2_addr = rs_own ? rs_addr :
                    sleep_savestate ? ss_sdram_addr :
                    rb_act ? {RB_PREFIX, 3'b000, rbw_pend ? rbw_addr : rb_addr} : {7'b0001111, save_addr};
  assign ch2_wr = rs_own ? rs_wr : sleep_savestate ? ss_sdram_wr : rb_act ? (rbw_pend && ~save_busy) : save_wr;
  assign ch2_rd = rs_own ? rs_rd : sleep_savestate ? ss_sdram_rd : rb_act ? (~rbw_pend && rb_rd && ~save_busy) : save_rd;
  assign ch2_din = rs_own ? rs_din : sleep_savestate ? ss_sdram_din : rb_act ? rbw_din : sd_buff_dout;

  always @(posedge clk) begin
    rs_req_s <= {rs_req_s[1:0], rs_req};
    case (rs_st)
      3'd0: if (rs_req_s[2] != rs_req_s[1]) begin rs_st <= 3'd1; rs_quiet <= 0; end
      3'd1: begin
        if (ss_sdram_rd || ss_sdram_wr || clearing_ram || save_busy || sd_buff_wr || sd_buff_rd || rb_wr || rb_rd || rbw_pend)
          rs_quiet <= 0;
        else if (&rs_quiet) begin rs_own <= 1; rs_j <= 0; rs_st <= 3'd2; end
        else rs_quiet <= rs_quiet + 1'd1;
      end
      3'd2: begin
        rs_addr <= {RB_PREFIX, 3'b000, rs_idx, rs_j};
        rs_din  <= rs_wdata[8*rs_j +: 8];
        rs_wr   <= rs_we;
        rs_rd   <= ~rs_we;
        rs_st   <= 3'd3;
      end
      3'd3: if (save_busy) begin rs_wr <= 0; rs_rd <= 0; rs_st <= 3'd4; end  // taken
      3'd4: if (~save_busy) begin                                            // done
        if (~rs_we) rs_rdata[8*rs_j +: 8] <= save_dout;
        if (rs_j == 3'd7) begin rs_own <= 0; rs_st <= 3'd5; end
        else begin rs_j <= rs_j + 1'd1; rs_st <= 3'd2; end
      end
      default: begin rs_done <= ~rs_done; rs_st <= 3'd0; end
    endcase
  end
endmodule
