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
// 3.0 adds two users:
//   dm:     the wide view's map program reading 8 bytes of SDRAM anywhere (the ROM, the package), the same way as rs
//           (dm_req and dm_done toggle; it waits for the same 16 quiet clocks; rs goes first). Unlike rs, nothing
//           makes the save-state engine wait for a dm word, so (candidate) a dm word waits while sleep_savestate
//           is high and gives the channel back at the next byte if the engine starts during it. The same while
//           dm_block is high: the Pocket reads its save and resume files back with no ack either (Quit, Load
//           Cartridge), from its read request until it next starts writing slots.
//   pk:     the Pocket writing the game package (data slot 13, core_top's data_loader at 0x60000000) to 0x1E00000,
//           64 KB at most, latched like the resume file's writes.
//
// The SDRAM controller starts a request on a rising read or write seen while it isn't busy, and holds a
// request that is still high until it can take it; busy goes high when it takes it and low with the data.

module resume_port (
    input wire clk,  // clk_85_9, the SDRAM's clock

    // save_state_controller (clk_ppu_21_47; everything is stable before rs_req toggles)
    input wire rs_req,
    input wire rs_we,
    input wire [12:0] rs_idx,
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
    input wire [15:0] rb_addr,
    input wire [7:0] rb_dout,

    // 3.0: the map program's DMA reads (clk_ppu_21_47; dm_addr is stable before dm_req toggles)
    input wire dm_req,
    input wire dm_block,     // candidate: the Pocket is reading data slots back (Quit, Load Cartridge): no dm words
    input wire [21:0] dm_addr,
    output reg [63:0] dm_rdata = 0,
    output reg dm_done = 0,

    // 3.0: the game package (the Pocket)
    input wire pk_wr,
    input wire [15:0] pk_addr,
    input wire [7:0] pk_dout,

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
  localparam [8:0] PK_PREFIX = 9'b111100000;  // 0x1E00000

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
  reg [15:0] rbw_addr = 0;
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

  // 3.0: the package's writes go through a 4-entry queue: a DMA or rs word move can hold the channel for up to
  // about two of the Pocket's write intervals, and a single latch would then lose a byte (seen in tb_dm).
  reg [1:0] pkw_s = 0;
  reg [15:0] pkq_addr [0:3];
  reg [7:0] pkq_din [0:3];
  reg [2:0] pkq_head = 0, pkq_tail = 0;   // one extra bit tells full from empty
  reg pk_busy_seen = 0;
  wire pkw_pend = pkq_head != pkq_tail;
  wire [15:0] pkw_addr = pkq_addr[pkq_head[1:0]];
  wire [7:0] pkw_din = pkq_din[pkq_head[1:0]];
  always @(posedge clk) begin
    pkw_s <= {pkw_s[0], pk_wr};
    if (pkw_s == 2'b01 && (pkq_tail - pkq_head) != 3'd4) begin
      pkq_addr[pkq_tail[1:0]] <= pk_addr;
      pkq_din[pkq_tail[1:0]] <= pk_dout;
      pkq_tail <= pkq_tail + 1'd1;
    end
    // taken: the controller went busy on our write (once per write: busy stays high for several clocks)
    if (pkw_pend && rb_sel && ~rb_act && save_busy && ~pk_busy_seen) begin
      pkq_head <= pkq_head + 1'd1;
      pk_busy_seen <= 1;
    end
    if (~save_busy) pk_busy_seen <= 0;
  end

  assign ch2_addr = rs_own ? rs_addr :
                    sleep_savestate ? ss_sdram_addr :
                    rb_act ? {RB_PREFIX, 2'b00, rbw_pend ? rbw_addr : rb_addr} :
                    pkw_pend ? {PK_PREFIX, pkw_addr} : {7'b0001111, save_addr};
  assign ch2_wr = rs_own ? rs_wr : sleep_savestate ? ss_sdram_wr : rb_act ? (rbw_pend && ~save_busy) :
                  pkw_pend ? ~save_busy : save_wr;
  assign ch2_rd = rs_own ? rs_rd : sleep_savestate ? ss_sdram_rd : rb_act ? (~rbw_pend && rb_rd && ~save_busy) :
                  pkw_pend ? 1'b0 : save_rd;
  assign ch2_din = rs_own ? rs_din : sleep_savestate ? ss_sdram_din : rb_act ? rbw_din : pkw_pend ? pkw_din : sd_buff_dout;

  // whose word the owner state machine is moving: the controller's (rs) or the map program's (dm)
  reg [2:0] dm_req_s = 0;
  reg own_dm = 0;
  reg [1:0] dmb_s = 0;                 // dm_block comes from clk_74a
  always @(posedge clk) dmb_s <= {dmb_s[0], dm_block};
  wire dmb = dmb_s[1];
  wire rs_pend = rs_req_s[1] != rs_done;
  wire dm_pend = dm_req_s[1] != dm_done;

  always @(posedge clk) begin
    rs_req_s <= {rs_req_s[1:0], rs_req};
    dm_req_s <= {dm_req_s[1:0], dm_req};
    case (rs_st)
      3'd0: if (rs_pend || dm_pend) begin rs_st <= 3'd1; rs_quiet <= 0; own_dm <= ~rs_pend; end
      3'd1: begin
        // (candidate, review R1: a dm word never starts while the save-state engine runs: its writes have no ack and
        // would be lost while dm holds the channel; rs is safe, the engine waits on the controller for it)
        // (review R6) rs goes first here too: a snapshot (menu, sleep) runs the engine, which waits on rs for each
        // word; a dm word waiting here for the engine would otherwise block rs for good. The dm word stays pending.
        if (own_dm && rs_pend) begin own_dm <= 0; rs_quiet <= 0; end
        else if (ss_sdram_rd || ss_sdram_wr || clearing_ram || save_busy || sd_buff_wr || sd_buff_rd || rb_wr || rb_rd || rbw_pend ||
            pk_wr || pkw_pend || (own_dm && (sleep_savestate || dmb)))
          rs_quiet <= 0;
        else if (&rs_quiet) begin rs_own <= 1; rs_j <= 0; rs_st <= 3'd2; end
        else rs_quiet <= rs_quiet + 1'd1;
      end
      3'd2: if (own_dm && (sleep_savestate || dmb)) begin
        // (candidate, R1) the engine started while a dm word was under way: give the channel back between bytes
        // (the byte in flight is done; the engine's settle time covers it) and read the word again from its start
        rs_own <= 0; rs_j <= 0; rs_quiet <= 0; rs_st <= 3'd1;
      end else begin
        rs_addr <= own_dm ? {dm_addr, rs_j} : {RB_PREFIX, 2'b00, rs_idx, rs_j};
        rs_din  <= rs_wdata[8*rs_j +: 8];
        rs_wr   <= own_dm ? 1'b0 : rs_we;
        rs_rd   <= own_dm ? 1'b1 : ~rs_we;
        rs_st   <= 3'd3;
      end
      3'd3: if (save_busy) begin rs_wr <= 0; rs_rd <= 0; rs_st <= 3'd4; end  // taken
      3'd4: if (~save_busy) begin                                            // done
        if (own_dm) dm_rdata[8*rs_j +: 8] <= save_dout;
        else if (~rs_we) rs_rdata[8*rs_j +: 8] <= save_dout;
        if (rs_j == 3'd7) begin rs_own <= 0; rs_st <= 3'd5; end
        else begin rs_j <= rs_j + 1'd1; rs_st <= 3'd2; end
      end
      default: begin
        if (own_dm) dm_done <= ~dm_done;
        else rs_done <= ~rs_done;
        rs_st <= 3'd0;
      end
    endcase
  end
endmodule
