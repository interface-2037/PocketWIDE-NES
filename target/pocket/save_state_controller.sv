module save_state_controller #(
    parameter [23:0] RES_DELAY = 24'd10_737_000  // half a second of the NES out of reset
) (
    input wire clk_74a,
    input wire clk_mem_85_9,
    input wire clk_ppu_21_47,

    // APF
    input wire bridge_wr,
    input wire bridge_rd,
    input wire bridge_endian_little,
    input wire [31:0] bridge_addr,
    input wire [31:0] bridge_wr_data,
    output wire [31:0] save_state_bridge_read_data,

    // APF Save States
    input  wire savestate_load,
    output wire savestate_load_ack_s,
    output wire savestate_load_busy_s,
    output wire savestate_load_ok_s,
    output wire savestate_load_err_s,

    input  wire savestate_start,
    output wire savestate_start_ack_s,
    output wire savestate_start_busy_s,
    output wire savestate_start_ok_s,
    output wire savestate_start_err_s,

    // Save States
    output reg ss_save,
    output reg ss_load,

    input wire [63:0] ss_din,
    output wire [63:0] ss_dout,
    input wire [25:0] ss_addr,
    input wire ss_rnw,
    input wire ss_req,
    input wire [7:0] ss_be,
    output reg ss_ack,

    input wire ss_busy,
    input wire ss_loaded,    // pulse: the core accepted and loaded the state

    // Auto-resume (2.0.0-beta4). Blaster Master and Metroid; from 3.0 also other games whose state is short.
    // Snapshot: when the Pocket's menu opens (before Quit or a cartridge swap) and before every save the Pocket
    //   asks for (sleep, Memories), the state is also written to the resume buffer (nes_top, SDRAM), which the
    //   Pocket keeps on the SD card as the game's resume file when the core closes.
    // Resume: when a resume file came in at start-up, the game is held paused (and the screen black) until
    //   half a second after it starts, then the file loads like any save state (the engine checks it the same
    //   way). A wake (the Pocket's own load) or a save first, or Start fresh, cancels it; so does the menu
    //   switch being off. No snapshot is taken while a resume waits, so the file isn't overwritten first.
    input wire inmenu,       // clk_74a: the Pocket's menu is open
    input wire allcomplete,  // clk_74a: the Pocket finished loading the data slots
    input wire rb_loaded,    // a resume file came in since the core started
    input wire nes_run,      // the NES is out of reset
    input wire fresh,        // Start fresh (the core's reset from the menu)
    input wire auto_en,      // Auto-resume is on
    input wire [1:0] game,   // 1 Blaster Master, 2 Metroid, 0 another game
    // 3.0: another game resumes too when its state is short: g0_lay is its layout (3 Metroid's on a CHR-RAM
    // board, 1 lite; 0 none), g0_tr_idx the word after its state, where its file keeps the ROM's fingerprint
    // g0_trail (game-0 states all carry the same game tag, so the trailer tells one game's file from another's).
    // 3.0.1: g0_trail covers all the PRG and its size (rom_fp.sv). A beta 2 file ({"PWFP", the first 128 KB's
    // fingerprint g0_fp128}) is still taken when g0_legacy_ok (PRG of 128 KB or less, all of it covered).
    input wire [1:0] g0_lay,
    input wire [63:0] g0_trail,
    input wire [31:0] g0_fp128,
    input wire g0_legacy_ok,
    input wire [12:0] g0_tr_idx,
    output reg resume_hold = 0,
    input wire pk_ready,     // candidate (clk_ppu_21_47): no package hold (wv_feed): a resume may start its wait

    // the resume buffer, one 64-bit word at a time (nes_top, clk_85_9; req and done toggle)
    output reg rs_req = 0,
    output reg rs_we = 0,
    output reg [12:0] rs_idx = 0,
    output reg [63:0] rs_wdata = 0,
    input wire [63:0] rs_rdata,
    input wire rs_done
);
  wire savestate_load_s;
  wire savestate_start_s;

  // Syncing
  synch_3 #(
      .WIDTH(2)
  ) savestate_in (
      {savestate_load, savestate_start},
      {savestate_load_s, savestate_start_s},
      clk_ppu_21_47
  );

  wire inmenu_s, allcomplete_s, rb_loaded_s, nes_run_s, rs_done_s;
  synch_3 #(
      .WIDTH(5)
  ) resume_in (
      {inmenu, allcomplete, rb_loaded, nes_run, rs_done},
      {inmenu_s, allcomplete_s, rb_loaded_s, nes_run_s, rs_done_s},
      clk_ppu_21_47
  );

  reg savestate_load_ack;
  reg savestate_load_busy;
  reg savestate_load_ok;
  reg savestate_load_err;

  reg savestate_start_ack;
  reg savestate_start_busy;
  reg savestate_start_ok;
  reg savestate_start_err;

  synch_3 #(
      .WIDTH(8)
  ) savestate_out (
      {
        savestate_load_ack,
        savestate_load_busy,
        savestate_load_ok,
        savestate_load_err,
        savestate_start_ack,
        savestate_start_busy,
        savestate_start_ok,
        savestate_start_err
      },
      {
        savestate_load_ack_s,
        savestate_load_busy_s,
        savestate_load_ok_s,
        savestate_load_err_s,
        savestate_start_ack_s,
        savestate_start_busy_s,
        savestate_start_ok_s,
        savestate_start_err_s
      },
      clk_74a
  );

  wire save_state_loader_write;
  wire [22:0] save_state_loader_addr;
  wire [15:0] save_state_loader_data;

  wire save_state_unloader_read;
  wire [22:0] save_state_unloader_addr;

  wire fifo_load_empty;
  reg fifo_load_read_req = 0;
  wire [63:0] fifo_load_dout;
  reg fifo_load_clr = 0;

  // TODO: Add endianness
  // assign ss_dout = {fifo_load_dout[47:32], fifo_load_dout[63:48], fifo_load_dout[15:0], fifo_load_dout[31:16]};
  reg res_active = 0;     // a resume is loading: the engine reads the resume buffer
  reg [63:0] res_word = 0;
  wire [63:0] fifo_ss_dout = {
    fifo_load_dout[39:32],
    fifo_load_dout[47:40],
    fifo_load_dout[55:48],
    fifo_load_dout[63:56],
    fifo_load_dout[7:0],
    fifo_load_dout[15:8],
    fifo_load_dout[23:16],
    fifo_load_dout[31:24]
  };
  assign ss_dout = res_active ? res_word : fifo_ss_dout;

  dcfifo_mixed_widths fifo_load (
      .data(bridge_wr_data),
      .rdclk(clk_ppu_21_47),
      .rdreq(fifo_load_read_req),
      .wrclk(clk_74a),
      .wrreq(bridge_wr && bridge_addr[31:28] == 4'h4),
      .q(fifo_load_dout),
      .rdempty(fifo_load_empty),
      .aclr(fifo_load_clr)
      // .eccstatus(),
      // .rdfull(),
      // .rdusedw(),
      // .wrempty(),
      // .wrfull(),
      // .wrusedw()
  );
  defparam fifo_load.intended_device_family = "Cyclone V", fifo_load.lpm_numwords = 4096,
      fifo_load.lpm_showahead = "OFF", fifo_load.lpm_type = "dcfifo_mixed_widths",
      fifo_load.lpm_width = 32, fifo_load.lpm_widthu = 12,
      fifo_load.lpm_widthu_r = 11, fifo_load.lpm_width_r = 64, fifo_load.overflow_checking = "OFF",
      fifo_load.rdsync_delaypipe = 5, fifo_load.underflow_checking = "ON", fifo_load.use_eab = "ON",
      fifo_load.wrsync_delaypipe = 5, fifo_load.write_aclr_synch = "ON";

  reg  fifo_save_write_req;
  reg  fifo_save_read_req;

  wire fifo_save_rd_empty;
  wire fifo_save_wr_empty;

  dcfifo_mixed_widths fifo_save (
      .data(ss_din),
      .rdclk(clk_74a),
      .rdreq(fifo_save_read_req),
      .wrclk(clk_ppu_21_47),
      .wrreq(fifo_save_write_req),
      .q({
        save_state_bridge_read_data[7:0],
        save_state_bridge_read_data[15:8],
        save_state_bridge_read_data[23:16],
        save_state_bridge_read_data[31:24]
      }),
      .rdempty(fifo_save_rd_empty),
      .wrempty(fifo_save_wr_empty),
      .aclr(1'b0)
      // .eccstatus(),
      // .rdfull(),
      // .rdusedw(),
      // .wrfull(),
      // .wrusedw()
  );
  defparam fifo_save.intended_device_family = "Cyclone V", fifo_save.lpm_numwords = 4,
      fifo_save.lpm_showahead = "OFF", fifo_save.lpm_type = "dcfifo_mixed_widths",
      fifo_save.lpm_width = 64, fifo_save.lpm_widthu = 2, fifo_save.lpm_widthu_r = 3,
      fifo_save.lpm_width_r = 32, fifo_save.overflow_checking = "ON",
      fifo_save.rdsync_delaypipe = 5, fifo_save.underflow_checking = "ON", fifo_save.use_eab = "ON",
      fifo_save.wrsync_delaypipe = 5;


  reg prev_bridge_rd;
  reg [1:0] save_read_state = NONE;

  wire [27:0] bridge_save_addr = bridge_addr[27:0];
  wire bridge_save_rd = bridge_rd && bridge_addr[31:28] == 4'h4;

  localparam SAVE_READ_REQ = 1;

  always @(posedge clk_74a) begin
    prev_bridge_rd <= bridge_rd;

    if (bridge_rd && ~prev_bridge_rd && bridge_addr[31:28] == 4'h4) begin
      if (~fifo_save_rd_empty && bridge_save_addr[22:2] != last_unloader_addr) begin
        save_read_state <= SAVE_READ_REQ;

        fifo_save_read_req <= 1;

        last_unloader_addr <= bridge_save_addr[22:2];
      end
    end

    case (save_read_state)
      SAVE_READ_REQ: begin
        save_read_state <= NONE;

        fifo_save_read_req <= 0;
      end
    endcase
  end

  reg  [20:0] last_unloader_addr = 21'hFFFF;
  wire [15:0] save_state_unloader_data;

  localparam NONE = 0;

  localparam SAVE_BUSY = 1;
  localparam SAVE_WAIT_REQ = SAVE_BUSY + 1;
  localparam SAVE_WAIT_REQ_DELAY = SAVE_WAIT_REQ + 1;
  localparam SAVE_WAIT_ACK = SAVE_WAIT_REQ_DELAY + 1;
  localparam SAVE_SHIFT = SAVE_WAIT_ACK + 1;

  localparam LOAD_WAIT_REQ = 20;
  localparam LOAD_READ_REQ = LOAD_WAIT_REQ + 1;
  localparam LOAD_WAIT_APF_START = LOAD_READ_REQ + 1;

  localparam LOAD_APF_COMPLETE = LOAD_WAIT_APF_START + 1;

  // auto-resume
  localparam SNAP_WAIT_REQ = 40;  // snapshot: the engine saves into the resume buffer
  localparam SNAP_WRITE = 41;
  localparam RES_CHECK = 42;      // resume: read the buffer's header first
  localparam RES_WAIT_REQ = 43;   // then the engine loads from the buffer
  localparam RES_READ = 44;
  localparam INV_WRITE = 45;      // Start fresh: mark the buffer empty
  localparam CHECK_READ = 46;     // at start-up: is the file that came in this game's state?
  localparam TRAIL_WRITE = 47;    // 3.0, game 0: after a snapshot, the ROM's fingerprint after the state
  localparam CHECK_TRAIL = 48;    // 3.0, game 0: the file's fingerprint

  reg [7:0] state = NONE;

  reg save_state_saving_req = 0;
  reg save_state_loading = 0;
  reg [63:0] ss_buffer = 0;
  // Used for duplicate reads
  reg [63:0] last_ss_buffer = 0;
  reg [1:0] save_shift_count = 0;

  reg did_req = 0;
  reg is_dup_read = 0;

  reg prev_savestate_start = 0;
  reg prev_savestate_load = 0;
  reg prev_ss_busy = 0;
  reg ss_load_good = 0;   // the core took this state (a refused one leaves it 0, and the Pocket is told)
  reg prev_bridge_save_rd = 0;
  reg apf_snap_then_save = 0;  // the snapshot running is the one before a save the Pocket asked for

  // auto-resume
  reg prev_inmenu = 0, prev_allcomplete = 0, prev_fresh = 0, prev_rs_done = 0;
  reg snap_req = 0;       // the menu opened: take a snapshot when the engine is free
  reg apf_start_req = 0;  // the Pocket asked for a save: snapshot first, then the save
  reg inv_req = 0;        // Start fresh: mark the buffer empty
  reg check_req = 0;      // a resume file came in: check it
  reg checked = 0;        // checked once since the core started
  reg armed = 0;          // a resume waits to load (the game is held paused)
  // Until the Pocket has finished loading the slots, the core can't know whether a resume follows, but the
  // game is already running (the cartridge loads first). So Blaster Master and Metroid are held paused and
  // black from the start until that is settled: no title screen flashes up before the resume.
  reg decided = 0;
  reg [25:0] dec_timer = 0;  // three seconds of the NES out of reset at most, should the Pocket never finish
  reg [23:0] res_timer = 0;
  reg [12:0] op_idx = 0;
  wire op_active = state >= SNAP_WAIT_REQ;
  wire rs_back = rs_done_s != prev_rs_done;
  wire g0 = game == 2'd0;
  wire game_ok = !g0 || g0_lay != 2'd0;
  // a resume file's header: tagged format 1, this game, this game's layout (Blaster Master 2, Metroid 3,
  // another game its own: g0_lay)
  wire [31:0] rs_hdr = rs_rdata[63:32];
  wire hdr_ok = rs_hdr[31:28] == 4'hA && rs_hdr[27:24] == 4'd1 && rs_hdr[21:20] == game &&
                rs_hdr[23:22] == (game == 2'd2 ? 2'd3 : game == 2'd1 ? 2'd2 : g0_lay) && game_ok;
  localparam [31:0] TRAIL_TAG = 32'h50574650;  // "PWFP": beta 2's trailer
  wire trail_ok = g0_trail[63:40] == 24'h505732 && (rs_rdata == g0_trail ||
                  (g0_legacy_ok && rs_rdata == {TRAIL_TAG, g0_fp128}));
  // RES_DELAY (a parameter): half a second of the NES out of reset before the resume loads

  always @(posedge clk_ppu_21_47) begin
    prev_ss_busy <= ss_busy;
    prev_savestate_start <= savestate_start_s;
    prev_savestate_load <= savestate_load_s;
    prev_bridge_save_rd <= bridge_save_rd;
    prev_inmenu <= inmenu_s;
    prev_allcomplete <= allcomplete_s;
    prev_fresh <= fresh;
    prev_rs_done <= rs_done_s;

    ss_load <= 0;
    ss_save <= 0;
    ss_ack <= 0;
    fifo_save_write_req <= 0;

    // the Pocket drops its start once it has seen the ack
    if (~savestate_start_s) savestate_start_ack <= 0;

    // ---- auto-resume requests ----
    if (inmenu_s && ~prev_inmenu) snap_req <= 1;
    if (allcomplete_s && ~prev_allcomplete) begin
      if (rb_loaded_s && ~checked) begin
        check_req <= 1;  // decided once the file is read
        checked   <= 1;
      end else if (~check_req && state != CHECK_READ && state != CHECK_TRAIL) decided <= 1;  // no file came in: nothing to resume
    end
    if (~decided && nes_run_s) begin
      if (dec_timer == 26'd64_431_000) decided <= 1;
      else dec_timer <= dec_timer + 1'd1;
    end
    if (fresh && ~prev_fresh) begin
      // Start fresh: no resume now, and the file the Pocket keeps is marked empty until the next snapshot
      armed     <= 0;
      check_req <= 0;
      snap_req  <= 0;
      inv_req   <= game_ok;
      decided   <= 1;
    end
    // the Pocket loads or saves a state of its own first (a wake): no resume
    if (armed && state < RES_CHECK &&
        (~fifo_load_empty || (savestate_load_s && ~prev_savestate_load) || (savestate_start_s && ~prev_savestate_start))) begin
      armed <= 0;
    end
    if (~fifo_load_empty || (savestate_load_s && ~prev_savestate_load) || (savestate_start_s && ~prev_savestate_start))
      decided <= 1;
    if (armed && nes_run_s && pk_ready && res_timer != RES_DELAY) res_timer <= res_timer + 1'd1;   // candidate: after the package
    resume_hold <= armed || (~decided && game_ok);

    if (~fifo_load_empty && ~save_state_loading && ~op_active) begin
      // Begin save stating
      state <= LOAD_WAIT_REQ;

      save_state_loading <= 1;
      ss_load_good <= 0;

      ss_load <= 1;
    end else if (state == NONE && ~save_state_loading && ~ss_busy && fifo_load_empty) begin
      // free: start the next piece of work
      if (apf_start_req) begin
        apf_start_req <= 0;
        if (game_ok && ~armed && decided && nes_run_s) begin
          // snapshot first; the Pocket's save follows (SNAP_WAIT_REQ)
          state <= SNAP_WAIT_REQ;
          op_idx <= 0;
          ss_save <= 1;
        end else begin
          state <= SAVE_BUSY;
          ss_save <= 1;
        end
      end else if (inv_req) begin
        inv_req <= 0;
        state <= INV_WRITE;
        rs_we <= 1;
        rs_idx <= 0;
        rs_wdata <= 0;
        rs_req <= ~rs_req;
      end else if (check_req) begin
        check_req <= 0;
        state <= CHECK_READ;
        rs_we <= 0;
        rs_idx <= 0;
        rs_req <= ~rs_req;
      end else if (armed && res_timer == RES_DELAY) begin
        if (auto_en && game_ok) begin
          state <= RES_CHECK;
          rs_we <= 0;
          rs_idx <= 0;
          rs_req <= ~rs_req;
          savestate_load_busy <= 1;
        end else begin
          armed <= 0;
        end
      end else if (snap_req) begin
        snap_req <= 0;
        if (game_ok && ~armed && decided && nes_run_s) begin
          state <= SNAP_WAIT_REQ;
          op_idx <= 0;
          apf_snap_then_save <= 0;
          ss_save <= 1;
          savestate_start_busy <= 1;
        end
      end
    end

    if (savestate_start_s && ~prev_savestate_start) begin
      // The Pocket asks for a save: answer now, save when free (after a snapshot for the resume file)
      apf_start_req <= 1;
      apf_snap_then_save <= 1;

      savestate_start_ack <= 1;
      savestate_start_busy <= 1;
      savestate_start_ok <= 0;
      savestate_start_err <= 0;

      savestate_load_ok <= 0;
      savestate_load_err <= 0;
    end else if (savestate_load_s && ~prev_savestate_load) begin
      // Begin APF savestate load (data is already copied into ss manager)
      save_state_saving_req <= 1;

      savestate_load_ack <= 1;
      savestate_load_ok <= 0;
      savestate_load_err <= 0;

      savestate_start_ok <= 0;
      savestate_start_err <= 0;
    end

    case (state)
      // Saving
      SAVE_BUSY: begin
        savestate_start_ack  <= 0;
        savestate_start_busy <= 1;

        if (ss_req) begin
          // First req, end busy, start loading out
          // Duplicate of SAVE_WAIT_REQ
          state <= SAVE_WAIT_REQ_DELAY;

          // Latch data
          fifo_save_write_req <= 1;

          savestate_start_busy <= 0;
          savestate_start_ok <= 1;
        end
      end
      SAVE_WAIT_REQ: begin
        // Wait for SS manager to send us more data
        if (ss_req) begin
          state <= SAVE_WAIT_REQ_DELAY;

          // Latch data
          fifo_save_write_req <= 1;
        end else if (prev_ss_busy && ~ss_busy) begin
          // Left busy, SS manager is done
          state <= NONE;
        end
      end
      SAVE_WAIT_REQ_DELAY: begin
        // Delay for empty to go low
        state <= SAVE_WAIT_ACK;
      end
      SAVE_WAIT_ACK: begin
        // Wait for bridge to read word
        if (fifo_save_wr_empty) begin
          state  <= SAVE_WAIT_REQ;

          ss_ack <= 1;
        end
      end

      // Loading
      LOAD_WAIT_REQ: begin
        if (ss_loaded) ss_load_good <= 1;
        if (prev_ss_busy && ~ss_busy) begin
          // Finished load. Wait for APF ack
          state <= LOAD_WAIT_APF_START;
        end else if (~fifo_load_empty) begin
          if (did_req || ss_req) begin
            // Request and FIFO has data
            state <= LOAD_READ_REQ;
            fifo_load_read_req <= 1;
            did_req <= 0;
          end
        end else if (ss_req) begin
          // Request. Wait for data to arrive
          did_req <= 1;
        end
      end
      LOAD_READ_REQ: begin
        // Data should be available from FIFO read
        state <= LOAD_WAIT_REQ;

        fifo_load_read_req <= 0;
        ss_ack <= 1;
      end
      LOAD_WAIT_APF_START: begin
        if (save_state_saving_req) begin
          // Begin APF savestate load (data is already copied into ss manager)
          state <= LOAD_APF_COMPLETE;

          fifo_load_clr <= 1;

          savestate_load_ack <= 0;
          savestate_load_busy <= 1;

          save_state_saving_req <= 0;
        end
      end
      LOAD_APF_COMPLETE: begin
        state <= NONE;

        fifo_load_clr <= 0;

        savestate_load_busy <= 0;
        savestate_load_ok <= ss_load_good;
        savestate_load_err <= ~ss_load_good;

        save_state_loading <= 0;
      end

      // ---- auto-resume ----
      SNAP_WAIT_REQ: begin
        savestate_start_ack <= 0;
        if (ss_req) begin
          state <= SNAP_WRITE;
          rs_we <= 1;
          rs_idx <= op_idx;
          rs_wdata <= ss_din;
          rs_req <= ~rs_req;
        end else if (prev_ss_busy && ~ss_busy && g0) begin
          // 3.0, game 0: the fingerprint after the state, then as below
          state <= TRAIL_WRITE;
          rs_we <= 1;
          rs_idx <= g0_tr_idx;
          rs_wdata <= g0_trail;
          rs_req <= ~rs_req;
        end else if (prev_ss_busy && ~ss_busy) begin
          // snapshot done; the Pocket's own save next, if it asked for one
          if (apf_snap_then_save) begin
            apf_snap_then_save <= 0;
            apf_start_req <= 0;
            state <= SAVE_BUSY;
            ss_save <= 1;
          end else begin
            state <= NONE;
            savestate_start_busy <= 0;
          end
        end
      end
      SNAP_WRITE: begin
        if (rs_back) begin
          state <= SNAP_WAIT_REQ;
          op_idx <= op_idx + 1'd1;
          ss_ack <= 1;
        end
      end
      TRAIL_WRITE: begin
        if (rs_back) begin
          if (apf_snap_then_save) begin
            apf_snap_then_save <= 0;
            apf_start_req <= 0;
            state <= SAVE_BUSY;
            ss_save <= 1;
          end else begin
            state <= NONE;
            savestate_start_busy <= 0;
          end
        end
      end
      INV_WRITE: begin
        if (rs_back) state <= NONE;
      end
      CHECK_READ: begin
        if (rs_back) begin
          if (hdr_ok && g0) begin
            // 3.0, game 0: the header fits; is it this ROM's file?
            state <= CHECK_TRAIL;
            rs_we <= 0;
            rs_idx <= g0_tr_idx;
            rs_req <= ~rs_req;
          end else begin
            state <= NONE;
            armed <= hdr_ok;
            res_timer <= 0;
            decided <= 1;
          end
        end
      end
      CHECK_TRAIL: begin
        if (rs_back) begin
          state <= NONE;
          armed <= trail_ok;
          res_timer <= 0;
          decided <= 1;
        end
      end
      RES_CHECK: begin
        if (rs_back) begin
          if (hdr_ok) begin
            state <= RES_WAIT_REQ;
            res_active <= 1;
            op_idx <= 0;
            ss_load <= 1;
          end else begin
            state <= NONE;
            armed <= 0;
            savestate_load_busy <= 0;
          end
        end
      end
      RES_WAIT_REQ: begin
        if (ss_req) begin
          state <= RES_READ;
          rs_we <= 0;
          rs_idx <= op_idx;
          rs_req <= ~rs_req;
        end else if (prev_ss_busy && ~ss_busy) begin
          // loaded (or refused); the map program's own hold keeps the screen black until the view is ready
          state <= NONE;
          res_active <= 0;
          armed <= 0;
          savestate_load_busy <= 0;
        end
      end
      RES_READ: begin
        if (rs_back) begin
          state <= RES_WAIT_REQ;
          op_idx <= op_idx + 1'd1;
          res_word <= rs_rdata;
          ss_ack <= 1;
        end
      end
    endcase
  end
endmodule
