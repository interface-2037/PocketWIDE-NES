//
// User core top-level
//
// Instantiated by the real top-level: apf_top
//

`default_nettype none

module core_top (

    //
    // physical connections
    //

    ///////////////////////////////////////////////////
    // clock inputs 74.25mhz. not phase aligned, so treat these domains as asynchronous

    input wire clk_74a,  // mainclk1
    input wire clk_74b,  // mainclk1

    ///////////////////////////////////////////////////
    // cartridge interface
    // switches between 3.3v and 5v mechanically
    // output enable for multibit translators controlled by pic32

    // GBA AD[15:8]
    inout  wire [7:0] cart_tran_bank2,
    output wire       cart_tran_bank2_dir,

    // GBA AD[7:0]
    inout  wire [7:0] cart_tran_bank3,
    output wire       cart_tran_bank3_dir,

    // GBA A[23:16]
    inout  wire [7:0] cart_tran_bank1,
    output wire       cart_tran_bank1_dir,

    // GBA [7] PHI#
    // GBA [6] WR#
    // GBA [5] RD#
    // GBA [4] CS1#/CS#
    //     [3:0] unwired
    inout  wire [7:4] cart_tran_bank0,
    output wire       cart_tran_bank0_dir,

    // GBA CS2#/RES#
    inout  wire cart_tran_pin30,
    output wire cart_tran_pin30_dir,
    // when GBC cart is inserted, this signal when low or weak will pull GBC /RES low with a special circuit
    // the goal is that when unconfigured, the FPGA weak pullups won't interfere.
    // thus, if GBC cart is inserted, FPGA must drive this high in order to let the level translators
    // and general IO drive this pin.
    output wire cart_pin30_pwroff_reset,

    // GBA IRQ/DRQ
    inout  wire cart_tran_pin31,
    output wire cart_tran_pin31_dir,

    // infrared
    input  wire port_ir_rx,
    output wire port_ir_tx,
    output wire port_ir_rx_disable,

    // GBA link port
    inout  wire port_tran_si,
    output wire port_tran_si_dir,
    inout  wire port_tran_so,
    output wire port_tran_so_dir,
    inout  wire port_tran_sck,
    output wire port_tran_sck_dir,
    inout  wire port_tran_sd,
    output wire port_tran_sd_dir,

    ///////////////////////////////////////////////////
    // cellular psram 0 and 1, two chips (64mbit x2 dual die per chip)

    output wire [21:16] cram0_a,
    inout  wire [ 15:0] cram0_dq,
    input  wire         cram0_wait,
    output wire         cram0_clk,
    output wire         cram0_adv_n,
    output wire         cram0_cre,
    output wire         cram0_ce0_n,
    output wire         cram0_ce1_n,
    output wire         cram0_oe_n,
    output wire         cram0_we_n,
    output wire         cram0_ub_n,
    output wire         cram0_lb_n,

    output wire [21:16] cram1_a,
    inout  wire [ 15:0] cram1_dq,
    input  wire         cram1_wait,
    output wire         cram1_clk,
    output wire         cram1_adv_n,
    output wire         cram1_cre,
    output wire         cram1_ce0_n,
    output wire         cram1_ce1_n,
    output wire         cram1_oe_n,
    output wire         cram1_we_n,
    output wire         cram1_ub_n,
    output wire         cram1_lb_n,

    ///////////////////////////////////////////////////
    // sdram, 512mbit 16bit

    output wire [12:0] dram_a,
    output wire [ 1:0] dram_ba,
    inout  wire [15:0] dram_dq,
    output wire [ 1:0] dram_dqm,
    output wire        dram_clk,
    output wire        dram_cke,
    output wire        dram_ras_n,
    output wire        dram_cas_n,
    output wire        dram_we_n,

    ///////////////////////////////////////////////////
    // sram, 1mbit 16bit

    output wire [16:0] sram_a,
    inout  wire [15:0] sram_dq,
    output wire        sram_oe_n,
    output wire        sram_we_n,
    output wire        sram_ub_n,
    output wire        sram_lb_n,

    ///////////////////////////////////////////////////
    // vblank driven by dock for sync in a certain mode

    input wire vblank,

    ///////////////////////////////////////////////////
    // i/o to 6515D breakout usb uart

    output wire dbg_tx,
    input  wire dbg_rx,

    ///////////////////////////////////////////////////
    // i/o pads near jtag connector user can solder to

    output wire user1,
    input  wire user2,

    ///////////////////////////////////////////////////
    // RFU internal i2c bus

    inout  wire aux_sda,
    output wire aux_scl,

    ///////////////////////////////////////////////////
    // RFU, do not use
    output wire vpll_feed,


    //
    // logical connections
    //

    ///////////////////////////////////////////////////
    // video, audio output to scaler
    output wire [23:0] video_rgb,
    output wire        video_rgb_clock,
    output wire        video_rgb_clock_90,
    output wire        video_de,
    output wire        video_skip,
    output wire        video_vs,
    output wire        video_hs,

    output wire audio_mclk,
    input  wire audio_adc,
    output wire audio_dac,
    output wire audio_lrck,

    ///////////////////////////////////////////////////
    // bridge bus connection
    // synchronous to clk_74a
    output wire        bridge_endian_little,
    input  wire [31:0] bridge_addr,
    input  wire        bridge_rd,
    output reg  [31:0] bridge_rd_data,
    input  wire        bridge_wr,
    input  wire [31:0] bridge_wr_data,

    ///////////////////////////////////////////////////
    // controller data
    //
    // key bitmap:
    //   [0]    dpad_up
    //   [1]    dpad_down
    //   [2]    dpad_left
    //   [3]    dpad_right
    //   [4]    face_a
    //   [5]    face_b
    //   [6]    face_x
    //   [7]    face_y
    //   [8]    trig_l1
    //   [9]    trig_r1
    //   [10]   trig_l2
    //   [11]   trig_r2
    //   [12]   trig_l3
    //   [13]   trig_r3
    //   [14]   face_select
    //   [15]   face_start
    // joy values - unsigned
    //   [ 7: 0] lstick_x
    //   [15: 8] lstick_y
    //   [23:16] rstick_x
    //   [31:24] rstick_y
    // trigger values - unsigned
    //   [ 7: 0] ltrig
    //   [15: 8] rtrig
    //
    input wire [15:0] cont1_key,
    input wire [15:0] cont2_key,
    input wire [15:0] cont3_key,
    input wire [15:0] cont4_key,
    input wire [31:0] cont1_joy,
    input wire [31:0] cont2_joy,
    input wire [31:0] cont3_joy,
    input wire [31:0] cont4_joy,
    input wire [15:0] cont1_trig,
    input wire [15:0] cont2_trig,
    input wire [15:0] cont3_trig,
    input wire [15:0] cont4_trig

);

  // not using the IR port, so turn off both the LED, and
  // disable the receive circuit to save power
  assign port_ir_tx              = 0;
  assign port_ir_rx_disable      = 1;

  // bridge endianness
  assign bridge_endian_little    = 0;

  // cart is unused, so set all level translators accordingly
  // directions are 0:IN, 1:OUT
  assign cart_tran_bank3         = 8'hzz;
  assign cart_tran_bank3_dir     = 1'b0;
  assign cart_tran_bank2         = 8'hzz;
  assign cart_tran_bank2_dir     = 1'b0;
  assign cart_tran_bank1         = 8'hzz;
  assign cart_tran_bank1_dir     = 1'b0;
  assign cart_tran_bank0         = 4'hf;
  assign cart_tran_bank0_dir     = 1'b1;
  assign cart_tran_pin30         = 1'b0;  // reset or cs2, we let the hw control it by itself
  assign cart_tran_pin30_dir     = 1'bz;
  assign cart_pin30_pwroff_reset = 1'b0;  // hardware can control this
  assign cart_tran_pin31         = 1'bz;  // input
  assign cart_tran_pin31_dir     = 1'b0;  // input

  // link port is input only
  assign port_tran_so            = 1'bz;
  assign port_tran_so_dir        = 1'b0;  // SO is output only
  assign port_tran_si            = 1'bz;
  assign port_tran_si_dir        = 1'b0;  // SI is input only
  assign port_tran_sck           = 1'bz;
  assign port_tran_sck_dir       = 1'b0;  // clock direction can change
  assign port_tran_sd            = 1'bz;
  assign port_tran_sd_dir        = 1'b0;  // SD is input and not used

  // tie off the rest of the pins we are not using
  assign cram0_a                 = 'h0;
  assign cram0_dq                = {16{1'bZ}};
  assign cram0_clk               = 0;
  assign cram0_adv_n             = 1;
  assign cram0_cre               = 0;
  assign cram0_ce0_n             = 1;
  assign cram0_ce1_n             = 1;
  assign cram0_oe_n              = 1;
  assign cram0_we_n              = 1;
  assign cram0_ub_n              = 1;
  assign cram0_lb_n              = 1;

  assign cram1_a                 = 'h0;
  assign cram1_dq                = {16{1'bZ}};
  assign cram1_clk               = 0;
  assign cram1_adv_n             = 1;
  assign cram1_cre               = 0;
  assign cram1_ce0_n             = 1;
  assign cram1_ce1_n             = 1;
  assign cram1_oe_n              = 1;
  assign cram1_we_n              = 1;
  assign cram1_ub_n              = 1;
  assign cram1_lb_n              = 1;

  assign sram_a                  = 'h0;
  assign sram_dq                 = {16{1'bZ}};
  assign sram_oe_n               = 1;
  assign sram_we_n               = 1;
  assign sram_ub_n               = 1;
  assign sram_lb_n               = 1;

  assign dbg_tx                  = 1'bZ;
  assign user1                   = 1'bZ;
  assign aux_scl                 = 1'bZ;
  assign vpll_feed               = 1'bZ;

  // for bridge write data, we just broadcast it to all bus devices
  // for bridge read data, we have to mux it
  // add your own devices here
  always @(*) begin
    casex (bridge_addr)
      default: begin
        bridge_rd_data <= 0;
      end
      32'hF8xxxxxx: begin
        bridge_rd_data <= cmd_bridge_rd_data;
      end
    endcase

    if (bridge_addr[31:28] == 4'h2) begin
      bridge_rd_data <= sd_read_data;
    end else if (bridge_addr[31:28] == 4'h4) begin
      bridge_rd_data <= save_state_bridge_read_data;
    end else if (bridge_addr[31:28] == 4'h5) begin
      bridge_rd_data <= rb_read_data;
    end
  end

  always @(posedge clk_74a) begin
    if (reset_delay > 0) begin
      reset_delay <= reset_delay - 1;
    end

    if (bridge_wr) begin
      casex (bridge_addr)
        32'h050: begin
          reset_delay <= 32'h100000;
        end
        // 32'h054: begin
        //   region <= bridge_wr_data[1:0];
        // end
        32'h200: begin
          hide_overscan <= bridge_wr_data[0];
        end
        32'h204: begin
          mask_vid_edges <= bridge_wr_data[1:0];
        end
        32'h208: begin
          allow_extra_sprites <= bridge_wr_data[0];
        end
        32'h20C: begin
          selected_palette <= bridge_wr_data[2:0];
        end
        32'h210: begin
          square_pixels <= bridge_wr_data[0];
        end
        32'h300: begin
          multitap_enabled <= bridge_wr_data[0];
        end
        32'h304: begin
          lightgun_enabled <= bridge_wr_data[0];
        end
        32'h308: begin
          lightgun_dpad_aim_speed <= bridge_wr_data[7:0];
        end
        32'h30C: begin
          swap_controllers <= bridge_wr_data[0];
        end
        32'h310: begin
          turbo_speed <= bridge_wr_data[2:0];
        end
        32'h314: begin
          auto_resume <= bridge_wr_data[0];
        end
      endcase
    end
  end

  //
  // host/target command handler
  //
  wire reset_n;  // driven by host commands, can be used as core-wide reset
  wire [31:0] cmd_bridge_rd_data;

  // bridge host commands
  // synchronous to clk_74a
  wire status_boot_done = pll_core_locked;
  wire status_setup_done = pll_core_locked;  // rising edge triggers a target command
  wire status_running = reset_n;  // we are running as soon as reset_n goes high

  wire dataslot_requestread;
  wire [15:0] dataslot_requestread_id;
  wire dataslot_requestread_ack = 1;
  wire dataslot_requestread_ok = 1;

  wire dataslot_requestwrite;
  wire [15:0] dataslot_requestwrite_id;
  wire [31:0] dataslot_requestwrite_size;   // candidate: slot 13's size for pk_session
  wire dataslot_requestwrite_ack = 1;
  wire dataslot_requestwrite_ok = 1;

  wire dataslot_allcomplete;
  wire osnotify_inmenu;  // the Pocket's menu is open (host command 00B0)

  // TODO: Use mapper_has_savestate (and sync it)
  wire savestate_supported = 1;
  wire [31:0] savestate_addr = 32'h40000000;
  // A cart that saves a short state (nes.v ss_lite: no CHR, 32 KB cart RAM) reports its smaller size, so the
  // Pocket copies about 48 KB in place of 1.3 MB. The stream plus the same 0xD00 slack the stock size has.
  // ss_lite is fixed once a ROM has loaded; brought into clk_74a for the bridge.
  wire ss_lite;
  reg [1:0] ss_lite_74 = 2'b00;
  always @(posedge clk_74a) ss_lite_74 <= {ss_lite_74[0], ss_lite};
  // Blaster Master leaves cart RAM out as well (nes_top ss_noram): 4,872 bytes, reported 0x2008.
  wire ss_noram;
  reg [1:0] ss_noram_74 = 2'b00;
  always @(posedge clk_74a) ss_noram_74 <= {ss_noram_74[0], ss_noram};
  // Metroid saves its 8 KB of CHR RAM and 8 KB of cart RAM (nes_top ss_mt): 21,256 bytes, reported 0x6008.
  wire ss_mt;
  reg [1:0] ss_mt_74 = 2'b00;
  always @(posedge clk_74a) ss_mt_74 <= {ss_mt_74[0], ss_mt};
  // 3.0: other carts on a board that fits Metroid's layout (nes.v ss_short3) save the same 21 KB state
  wire ss_short3;
  reg [1:0] ss_short3_74 = 2'b00;
  always @(posedge clk_74a) ss_short3_74 <= {ss_short3_74[0], ss_short3};
  wire [31:0] savestate_size = (ss_mt_74[1] || ss_short3_74[1]) ? 32'h006008 :
                               !ss_lite_74[1] ? 32'h144008 : ss_noram_74[1] ? 32'h002008 : 32'h00A008;
  // Loads take any size up to a full state plus 0x1000 of slack: each state's header says which layout it
  // holds (savestates.vhd), so a full state from 1.0.x still loads after this cart moved to a short layout.
  wire [31:0] savestate_maxloadsize = 32'h145008;

  wire savestate_start;
  wire savestate_start_ack;
  wire savestate_start_busy;
  wire savestate_start_ok;
  wire savestate_start_err;

  wire savestate_load;
  wire savestate_load_ack;
  wire savestate_load_busy;
  wire savestate_load_ok;
  wire savestate_load_err;

  wire wv_docked_74;  // wide view: in the Dock (clk_74a domain)
  core_bridge_cmd icb (

      .clk    (clk_74a),
      .reset_n(reset_n),

      .bridge_endian_little(bridge_endian_little),
      .bridge_addr         (bridge_addr),
      .bridge_rd           (bridge_rd),
      .bridge_rd_data      (cmd_bridge_rd_data),
      .bridge_wr           (bridge_wr),
      .bridge_wr_data      (bridge_wr_data),

      .status_boot_done (status_boot_done),
      .status_setup_done(status_setup_done),
      .status_running   (status_running),

      .dataslot_requestread    (dataslot_requestread),
      .dataslot_requestread_id (dataslot_requestread_id),
      .dataslot_requestread_ack(dataslot_requestread_ack),
      .dataslot_requestread_ok (dataslot_requestread_ok),

      .dataslot_requestwrite    (dataslot_requestwrite),
      .dataslot_requestwrite_id (dataslot_requestwrite_id),
      .dataslot_requestwrite_size(dataslot_requestwrite_size),
      .dataslot_requestwrite_ack(dataslot_requestwrite_ack),
      .dataslot_requestwrite_ok (dataslot_requestwrite_ok),

      .dataslot_allcomplete(dataslot_allcomplete),

      .savestate_supported  (savestate_supported),
      .savestate_addr       (savestate_addr),
      .savestate_size       (savestate_size),
      .savestate_maxloadsize(savestate_maxloadsize),

      .savestate_start     (savestate_start),
      .savestate_start_ack (savestate_start_ack),
      .savestate_start_busy(savestate_start_busy),
      .savestate_start_ok  (savestate_start_ok),
      .savestate_start_err (savestate_start_err),

      .savestate_load     (savestate_load),
      .savestate_load_ack (savestate_load_ack),
      .savestate_load_busy(savestate_load_busy),
      .savestate_load_ok  (savestate_load_ok),
      .savestate_load_err (savestate_load_err),

      .osnotify_docked(wv_docked_74),
      .osnotify_inmenu(osnotify_inmenu),

      .datatable_addr(datatable_addr),
      .datatable_wren(datatable_wren),
      .datatable_data(datatable_data),
      .datatable_q   (datatable_q)
  );

  // bridge data slot access

  reg [9:0] datatable_addr;
  reg datatable_wren;
  reg [31:0] datatable_data;
  wire [31:0] datatable_q;

  reg is_downloading = 0;

  wire ioctl_download = is_downloading && dataslot_requestwrite_id == 0;
  wire palette_download = is_downloading && dataslot_requestwrite_id == 11;

  wire has_save;

  wire [1:0] wv_game;    // 1 Blaster Master, 2 Metroid, 0 another game (nes_top, by the ROM's fingerprint)
  wire external_reset_s;
  reg auto_resume = 1;  // Auto-resume (menu check, on unless switched off)
  wire auto_resume_s;

  // Auto-resume: the resume file is one save state, as long as the game's (save_state_controller)
  localparam [31:0] RESUME_SIZE_BM = 32'd4872, RESUME_SIZE_MT = 32'd21256;
  // 3.0: another game (game 0) resumes too when its state is short: Metroid's layout on a CHR-RAM board
  // (2,657 words) or the lite layout on a CHR-ROM board (4,705 words, 32 KB of cart RAM). Its file holds one
  // more word after the state, the ROM's fingerprint, because every game-0 state carries the same game tag.
  localparam [31:0] RESUME_SIZE_G0_L3 = 32'd21264, RESUME_SIZE_G0_L1 = 32'd37648;
  wire [63:0] game_trail;
  wire [31:0] game_fp128;
  wire game_legacy_ok;
  wire [1:0] g0_lay = wv_game != 2'd0 ? 2'd0 : ss_short3 ? 2'd3 : (ss_lite && !ss_noram) ? 2'd1 : 2'd0;
  wire [12:0] g0_tr_idx = g0_lay == 2'd3 ? 13'd2657 : 13'd4705;
  wire [31:0] resume_size_g0 = ss_short3_74[1] ? RESUME_SIZE_G0_L3 :
                               (ss_lite_74[1] && !ss_noram_74[1]) ? RESUME_SIZE_G0_L1 : 32'h0;
  reg dt_turn = 0;
  reg [1:0] wv_game_74a = 2'd0, wv_game_74 = 2'd0;
  always @(posedge clk_74a) begin
    wv_game_74a <= wv_game;
    wv_game_74  <= wv_game_74a;
  end

  always @(posedge clk_74a) begin
    if (dataslot_requestwrite) is_downloading <= 1;
    else if (dataslot_allcomplete) is_downloading <= 0;
  end

  // candidate: from the Pocket's first slot read-back request (Quit, Load Cartridge) until it starts writing slots
  // again, the map program's SDRAM reads wait (resume_port): the Pocket's reads of the save and resume files have
  // no ack, so a package read on channel 2 could hand it wrong bytes
  reg wv_dm_block = 0;
  always @(posedge clk_74a) begin
    if (dataslot_requestread) wv_dm_block <= 1;
    else if (dataslot_requestwrite) wv_dm_block <= 0;
  end

  always @(posedge clk_74a or negedge pll_core_locked) begin
    if (~pll_core_locked) begin
      datatable_addr <= 0;
      datatable_data <= 0;
      datatable_wren <= 0;
    end else begin
      // Sizes the Pocket writes back to the SD card, by data slot index (not id), taking turns:
      // index 1 the save file, index 2 the resume file (as long as this game's state; none for other games)
      datatable_wren <= 1;
      dt_turn <= ~dt_turn;
      if (dt_turn) begin
        datatable_data <= wv_game_74 == 2'd1 ? RESUME_SIZE_BM : wv_game_74 == 2'd2 ? RESUME_SIZE_MT : resume_size_g0;
        datatable_addr <= 2 * 2 + 1;
      end else begin
        datatable_data <= has_save ? 32'h40_000 : 32'h0;
        datatable_addr <= 1 * 2 + 1;
      end
    end
  end

  // Data Loader 8
  wire ioctl_wr;
  wire [7:0] ioctl_dout;
  wire [27:0] ioctl_addr;

  data_loader #(
      .ADDRESS_MASK_UPPER_4(4'h1)
  ) data_loader (
      .clk_74a(clk_74a),
      .clk_memory(clk_ppu_21_47),

      .bridge_wr(bridge_wr),
      .bridge_endian_little(bridge_endian_little),
      .bridge_addr(bridge_addr),
      .bridge_wr_data(bridge_wr_data),

      .write_en  (ioctl_wr),
      .write_addr(ioctl_addr),  // Unused
      .write_data(ioctl_dout)
  );

  wire [31:0] sd_read_data;

  wire sd_buff_wr;
  wire sd_buff_rd;

  wire [17:0] sd_buff_addr_in;
  wire [17:0] sd_buff_addr_out;

  wire [17:0] sd_buff_addr = sd_buff_wr ? sd_buff_addr_in : sd_buff_addr_out;

  wire [7:0] sd_buff_din;
  wire [7:0] sd_buff_dout;

  data_unloader #(
      .ADDRESS_MASK_UPPER_4(4'h2),
      .ADDRESS_SIZE(18),
      .READ_MEM_CLOCK_DELAY(7)
  ) save_data_unloader (
      .clk_74a(clk_74a),
      .clk_memory(clk_ppu_21_47),

      .bridge_rd(bridge_rd),
      .bridge_endian_little(bridge_endian_little),
      .bridge_addr(bridge_addr),
      .bridge_rd_data(sd_read_data),

      .read_en  (sd_buff_rd),
      .read_addr(sd_buff_addr_out),
      .read_data(sd_buff_din)
  );

  data_loader #(
      .ADDRESS_MASK_UPPER_4(4'h2),
      .ADDRESS_SIZE(18),
      .WRITE_MEM_CLOCK_DELAY(7),
      .WRITE_MEM_EN_CYCLE_LENGTH(3)
  ) save_data_loader (
      .clk_74a(clk_74a),
      .clk_memory(clk_ppu_21_47),

      .bridge_wr(bridge_wr),
      .bridge_endian_little(bridge_endian_little),
      .bridge_addr(bridge_addr),
      .bridge_wr_data(bridge_wr_data),

      .write_en  (sd_buff_wr),
      .write_addr(sd_buff_addr_in),
      .write_data(sd_buff_dout)
  );

  // Auto-resume (2.0.0-beta4): the resume file, data slot 12 at 0x50000000, 64 KB at most (3.0), kept in SDRAM by nes_top.
  // The Pocket loads it before the game starts and writes it back to the SD card when the core closes
  // (Quit, a cartridge swap, sleep), with the snapshot save_state_controller took when the menu opened.
  wire [31:0] rb_read_data;
  wire rb_wr, rb_rd;
  wire [15:0] rb_addr_in, rb_addr_out;
  wire [15:0] rb_addr = rb_wr ? rb_addr_in : rb_addr_out;
  wire [7:0] rb_din, rb_dout;

  data_unloader #(
      .ADDRESS_MASK_UPPER_4(4'h5),
      .ADDRESS_SIZE(16),
      .READ_MEM_CLOCK_DELAY(7)
  ) resume_data_unloader (
      .clk_74a(clk_74a),
      .clk_memory(clk_ppu_21_47),

      .bridge_rd(bridge_rd),
      .bridge_endian_little(bridge_endian_little),
      .bridge_addr(bridge_addr),
      .bridge_rd_data(rb_read_data),

      .read_en  (rb_rd),
      .read_addr(rb_addr_out),
      .read_data(rb_din)
  );

  data_loader #(
      .ADDRESS_MASK_UPPER_4(4'h5),
      .ADDRESS_SIZE(16),
      .WRITE_MEM_CLOCK_DELAY(7),
      .WRITE_MEM_EN_CYCLE_LENGTH(3)
  ) resume_data_loader (
      .clk_74a(clk_74a),
      .clk_memory(clk_ppu_21_47),

      .bridge_wr(bridge_wr),
      .bridge_endian_little(bridge_endian_little),
      .bridge_addr(bridge_addr),
      .bridge_wr_data(bridge_wr_data),

      .write_en  (rb_wr),
      .write_addr(rb_addr_in),
      .write_data(rb_dout)
  );

  // 3.0: the game package, data slot 13 at 0x60000000, 64 KB at most, kept in SDRAM at 0x1E00000 by nes_top.
  // The map program reads it there (wv_feed DMA) once the ROM has loaded; nothing else depends on its timing.
  wire pk_wr;
  wire [15:0] pk_addr;
  wire [7:0] pk_dout;
  data_loader #(
      .ADDRESS_MASK_UPPER_4(4'h6),
      .ADDRESS_SIZE(16),
      .WRITE_MEM_CLOCK_DELAY(7),
      .WRITE_MEM_EN_CYCLE_LENGTH(3)
  ) package_data_loader (
      .clk_74a(clk_74a),
      .clk_memory(clk_ppu_21_47),

      .bridge_wr(bridge_wr),
      .bridge_endian_little(bridge_endian_little),
      .bridge_addr(bridge_addr),
      .bridge_wr_data(bridge_wr_data),

      .write_en  (pk_wr),
      .write_addr(pk_addr),
      .write_data(pk_dout)
  );
  wire wv_dm_req, wv_dm_done;
  wire [21:0] wv_dm_addr;
  wire [63:0] wv_dm_rdata;
  wire wv_pkg_on, wv_pkg_no_rooms;
  // candidate (start order): wv_feed holds a game without a built-in profile until its package runs or is refused;
  // the NES stays paused and black meanwhile, and a resume waits until after it (wv_feed, save_state_controller)
  wire wv_pk_hold;
  wire signed [15:0] wv_pkg_hx, wv_pkg_hy;
  reg [1:0] wv_slots_done_s = 2'd0;
  always @(posedge clk_ppu_21_47) wv_slots_done_s <= {wv_slots_done_s[0], dataslot_allcomplete};

  // candidate (v3-pkg-session): what slot 13 got in this load (pk_session.sv)
  wire pk_fresh_s;
  wire [16:0] pk_size_s, pk_count_s;
  pk_session pk_sess (
      .clk_74a(clk_74a), .requestwrite(dataslot_requestwrite), .requestwrite_id(dataslot_requestwrite_id),
      .requestwrite_size(dataslot_requestwrite_size), .allcomplete(dataslot_allcomplete),
      .bridge_wr(bridge_wr), .bridge_addr(bridge_addr),
      .clk(clk_ppu_21_47), .fresh(pk_fresh_s), .size(pk_size_s), .count(pk_count_s));

  // a resume file came in since the core started (a fresh bitstream clears this; the SDRAM keeps the last one)
  reg rb_loaded = 0;
  always @(posedge clk_ppu_21_47) if (rb_wr) rb_loaded <= 1;

  wire rs_req, rs_we, rs_done;
  wire [12:0] rs_idx;
  wire [63:0] rs_wdata, rs_rdata;
  wire resume_hold;
  wire nes_run;
  // (gated with nes_run: Blaster Master and Metroid are known from the end of the loader, 255 clocks before the NES
  // leaves reset, so for them the hold never reaches the NES, its picture or the resume)
  wire pk_hold_run = wv_pk_hold && nes_run;
  wire nes_hold = resume_hold || pk_hold_run;

  // Save states
  // Save state unloader
  wire ss_busy;
  wire ss_loaded;
  wire [63:0] ss_din;
  wire [63:0] ss_dout;
  wire [25:0] ss_addr;
  wire ss_rnw;
  wire ss_req;
  wire [7:0] ss_be;
  wire ss_ack;

  wire ss_save;
  wire ss_load;

  wire mapper_has_savestate;
  wire [31:0] save_state_bridge_read_data;

  save_state_controller save_state_controller (
      .clk_74a(clk_74a),
      .clk_mem_85_9(clk_85_9),
      .clk_ppu_21_47(clk_ppu_21_47),

      // APF
      .bridge_wr(bridge_wr),
      .bridge_rd(bridge_rd),
      .bridge_endian_little(bridge_endian_little),
      .bridge_addr(bridge_addr),
      .bridge_wr_data(bridge_wr_data),
      .save_state_bridge_read_data(save_state_bridge_read_data),

      // APF Save States
      .savestate_load(savestate_load),
      .savestate_load_ack_s(savestate_load_ack),
      .savestate_load_busy_s(savestate_load_busy),
      .savestate_load_ok_s(savestate_load_ok),
      .savestate_load_err_s(savestate_load_err),

      .savestate_start(savestate_start),
      .savestate_start_ack_s(savestate_start_ack),
      .savestate_start_busy_s(savestate_start_busy),
      .savestate_start_ok_s(savestate_start_ok),
      .savestate_start_err_s(savestate_start_err),

      // Save States Manager
      .ss_save(ss_save),
      .ss_load(ss_load),

      .ss_din (ss_din),
      .ss_dout(ss_dout),
      .ss_addr(ss_addr),
      .ss_rnw (ss_rnw),
      .ss_req (ss_req),
      .ss_be  (ss_be),
      .ss_ack (ss_ack),

      .ss_busy(ss_busy),
      .ss_loaded(ss_loaded),

      // Auto-resume
      .inmenu(osnotify_inmenu),
      .allcomplete(dataslot_allcomplete),
      .rb_loaded(rb_loaded),
      .nes_run(nes_run),
      .fresh(external_reset_s),
      .auto_en(auto_resume_s),
      .game(wv_game),
      .g0_lay(g0_lay),
      .g0_trail(game_trail),
      .g0_fp128(game_fp128),
      .g0_legacy_ok(game_legacy_ok),
      .g0_tr_idx(g0_tr_idx),
      .resume_hold(resume_hold),
      .pk_ready(~pk_hold_run),
      .rs_req(rs_req),
      .rs_we(rs_we),
      .rs_idx(rs_idx),
      .rs_wdata(rs_wdata),
      .rs_rdata(rs_rdata),
      .rs_done(rs_done)
  );

  // Core

  wire [15:0] cont1_key_s;
  wire [15:0] cont2_key_s;
  wire [15:0] cont3_key_s;
  wire [15:0] cont4_key_s;
  wire [31:0] cont1_joy_s;

  synch_3 #(
      .WIDTH(32)
  ) cont1_s (
      cont1_key,
      cont1_key_s,
      clk_ppu_21_47
  );

  synch_3 #(
      .WIDTH(32)
  ) cont2_s (
      cont2_key,
      cont2_key_s,
      clk_ppu_21_47
  );

  synch_3 #(
      .WIDTH(32)
  ) cont3_s (
      cont3_key,
      cont3_key_s,
      clk_ppu_21_47
  );

  synch_3 #(
      .WIDTH(32)
  ) cont4_s (
      cont4_key,
      cont4_key_s,
      clk_ppu_21_47
  );

  synch_3 #(
      .WIDTH(32)
  ) joy1_s (
      cont1_joy,
      cont1_joy_s,
      clk_ppu_21_47
  );

  // Settings
  reg [1:0] region = 0;

  reg hide_overscan = 0;
  reg [1:0] mask_vid_edges = 0;
  reg square_pixels = 0;
  reg allow_extra_sprites = 0;
  reg [2:0] selected_palette = 0;
  wire external_reset = reset_delay > 0;

  reg multitap_enabled = 0;
  reg lightgun_enabled = 0;
  reg [7:0] lightgun_dpad_aim_speed = 0;

  reg [2:0] turbo_speed = 0;
  reg swap_controllers = 0;

  wire [1:0] region_s;

  wire hide_overscan_s;
  wire [1:0] mask_vid_edges_s;
  wire square_pixels_s;
  wire allow_extra_sprites_s;
  wire [2:0] selected_palette_s;

  wire multitap_enabled_s;
  wire lightgun_enabled_s;
  wire [7:0] lightgun_dpad_aim_speed_s;

  wire [2:0] turbo_speed_s;
  wire swap_controllers_s;

  synch_3 #(
      .WIDTH(1)
  ) auto_resume_sync (
      auto_resume,
      auto_resume_s,
      clk_ppu_21_47
  );

  synch_3 #(
      .WIDTH(24)
  ) settings_s (
      {
        region,
        hide_overscan,
        mask_vid_edges,
        square_pixels,
        allow_extra_sprites,
        selected_palette,
        external_reset,
        multitap_enabled,
        lightgun_enabled,
        lightgun_dpad_aim_speed,
        turbo_speed,
        swap_controllers
      },
      {
        region_s,
        hide_overscan_s,
        mask_vid_edges_s,
        square_pixels_s,
        allow_extra_sprites_s,
        selected_palette_s,
        external_reset_s,
        multitap_enabled_s,
        lightgun_enabled_s,
        lightgun_dpad_aim_speed_s,
        turbo_speed_s,
        swap_controllers_s
      },
      clk_ppu_21_47
  );

  reg [1:0] prev_region = 0;

  always @(posedge clk_ppu_21_47) begin
    prev_region <= region_s;
  end

  reg [31:0] reset_delay = 0;

  wire hide_overscan_with_region = hide_overscan_s && region_s == 2'b0;

  wire [127:0] wv_tap;   // wide view: NES taps and the ROM loader's writes (read only)
  wire [34:0] wv_load;
  wire [66:0] wv_ss;
  wire wv_ssbusy;        // a save or load is running (the screen goes black)
  wire wv_blank;         // wv_feed: keep the screen black

  nes_top nes (
      .wv_tap(wv_tap),
      .wv_load(wv_load),
      .wv_ss(wv_ss),
      .ss_lite(ss_lite),
      .ss_noram(ss_noram),
      .ss_mt(ss_mt),
      .ss_short3(ss_short3),
      .game_trail(game_trail),
      .game_fp128(game_fp128),
      .game_legacy_ok(game_legacy_ok),
      .wv_game(wv_game),
      .wv_ssbusy(wv_ssbusy),
      .clk_74a(clk_74a),
      .clk_ppu_21_47(clk_ppu_21_47),
      .clk_85_9(clk_85_9),
      .clock_locked(pll_core_locked),

      .sys_type(region_s),

      // Control
      // Region changed, reset
      .external_reset(external_reset_s || prev_region != region_s || pll_reset),

      // Input
      .p1_button_a(cont1_key_s[4]),
      .p1_button_b(cont1_key_s[5]),
      .p1_button_a_turbo(cont1_key_s[6]),
      .p1_button_b_turbo(cont1_key_s[7]),
      .p1_button_start(cont1_key_s[15]),
      .p1_button_select(cont1_key_s[14]),
      .p1_dpad_up(cont1_key_s[0]),
      .p1_dpad_down(cont1_key_s[1]),
      .p1_dpad_left(cont1_key_s[2]),
      .p1_dpad_right(cont1_key_s[3]),

      .p1_lstick_x(cont1_joy_s[7:0]),
      .p1_lstick_y(cont1_joy_s[15:8]),

      .p2_button_a(cont2_key_s[4]),
      .p2_button_b(cont2_key_s[5]),
      .p2_button_a_turbo(cont2_key_s[6]),
      .p2_button_b_turbo(cont2_key_s[7]),
      .p2_button_start(cont2_key_s[15]),
      .p2_button_select(cont2_key_s[14]),
      .p2_dpad_up(cont2_key_s[0]),
      .p2_dpad_down(cont2_key_s[1]),
      .p2_dpad_left(cont2_key_s[2]),
      .p2_dpad_right(cont2_key_s[3]),

      .p3_button_a(cont3_key_s[4]),
      .p3_button_b(cont3_key_s[5]),
      .p3_button_a_turbo(cont3_key_s[6]),
      .p3_button_b_turbo(cont3_key_s[7]),
      .p3_button_start(cont3_key_s[15]),
      .p3_button_select(cont3_key_s[14]),
      .p3_dpad_up(cont3_key_s[0]),
      .p3_dpad_down(cont3_key_s[1]),
      .p3_dpad_left(cont3_key_s[2]),
      .p3_dpad_right(cont3_key_s[3]),

      .p4_button_a(cont4_key_s[4]),
      .p4_button_b(cont4_key_s[5]),
      .p4_button_a_turbo(cont4_key_s[6]),
      .p4_button_b_turbo(cont4_key_s[7]),
      .p4_button_start(cont4_key_s[15]),
      .p4_button_select(cont4_key_s[14]),
      .p4_dpad_up(cont4_key_s[0]),
      .p4_dpad_down(cont4_key_s[1]),
      .p4_dpad_left(cont4_key_s[2]),
      .p4_dpad_right(cont4_key_s[3]),

      // Settings
      .hide_overscan(hide_overscan_with_region),
      .mask_vid_edges(mask_vid_edges_s),
      .allow_extra_sprites(allow_extra_sprites_s),
      .selected_palette(selected_palette_s),

      .multitap_enabled(multitap_enabled_s),
      .lightgun_enabled(lightgun_enabled_s),
      .lightgun_dpad_aim_speed(lightgun_dpad_aim_speed_s),

      .turbo_speed(turbo_speed_s),
      .swap_controllers(swap_controllers_s),

      // APF
      .ioctl_wr(ioctl_wr),
      .ioctl_addr(ioctl_addr),
      .ioctl_dout(ioctl_dout),
      .ioctl_download(ioctl_download),

      .palette_download(palette_download),
      .is_downloading  (is_downloading),

      // Save data
      .has_save(has_save),
      .sd_buff_wr(sd_buff_wr),
      .sd_buff_rd(sd_buff_rd),
      .sd_buff_addr(sd_buff_addr),
      .sd_buff_din(sd_buff_din),
      .sd_buff_dout(sd_buff_dout),

      // Save states
      .mapper_has_savestate(mapper_has_savestate),
      .ss_save(ss_save),
      .ss_load(ss_load),

      .ss_busy(ss_busy),
      .ss_loaded(ss_loaded),

      .rb_wr(rb_wr),
      .rb_rd(rb_rd),
      .rb_addr(rb_addr),
      .rb_dout(rb_dout),
      .rb_din(rb_din),
      .rs_req(rs_req),
      .rs_we(rs_we),
      .rs_idx(rs_idx),
      .rs_wdata(rs_wdata),
      .rs_rdata(rs_rdata),
      .rs_done(rs_done),
      .dm_req(wv_dm_req),
      .dm_block(wv_dm_block),
      .dm_addr(wv_dm_addr),
      .dm_rdata(wv_dm_rdata),
      .dm_done(wv_dm_done),
      .pk_wr(pk_wr),
      .pk_addr(pk_addr),
      .pk_dout(pk_dout),
      .resume_hold(nes_hold),
      .nes_run(nes_run),

      .ss_din (ss_din),
      .ss_dout(ss_dout),
      .ss_addr(ss_addr),
      .ss_rnw (ss_rnw),
      .ss_req (ss_req),
      .ss_be  (ss_be),
      .ss_ack (ss_ack),

      // SDRAM
      .dram_a(dram_a),
      .dram_ba(dram_ba),
      .dram_dq(dram_dq),
      .dram_dqm(dram_dqm),
      .dram_clk(dram_clk),
      .dram_cke(dram_cke),
      .dram_ras_n(dram_ras_n),
      .dram_cas_n(dram_cas_n),
      .dram_we_n(dram_we_n),

      // Video
      .HBlank (h_blank),
      .VBlank (v_blank),
      .HSync  (video_hs_nes),
      .VSync  (video_vs_nes),
      .video_r(video_rgb_nes[23:16]),
      .video_g(video_rgb_nes[15:8]),
      .video_b(video_rgb_nes[7:0]),

      .audio(audio)
  );

  // Video

  wire h_blank;
  wire v_blank;
  wire video_hs_nes;
  wire video_vs_nes;
  wire [23:0] video_rgb_nes;

  // ---- Video: the wide view at 21.477 MHz (four pixels per NES dot), four scaler slots (video.json) ----
  //   slot 0: docked map view   640x360, 16:9 (3x on a 1080p screen)
  //   slot 1: handheld map view 400x360, 10:9 (4x on the Pocket's screen)
  //   slot 2: docked plain NES   256x240 at the NES's own pixel shape (128:105, as the stock core), not stretched
  //   slot 3: handheld plain NES 256x240, the same
  // The plain slots are used only until the map program (wv_feed) first shows the map after the ROM loads
  // (title and story screens). From then on the map slot stays, so the picture never changes size during
  // play: while the map is off (area loads, deaths, menus) the NES picture is drawn 1:1, centered over black.
  // Dock state comes from the Pocket (host command 00B2); the slot changes only between frames.
  // Output frame: 524 lines of 682 pixels (two output lines per NES line), locked to the NES frame. Line 0
  // starts at NES line WV_SYNC_LINE, late enough that every NES row a frame reads was already drawn in the
  // same NES frame, and early enough that the next NES frame has not drawn over it yet, for any place the
  // map program puts the NES screen in the view (its top between about 40 rows above and 140 below the view top).
  // The beam counters and wv_comp run on clk_wv_42_95 (twice the pixel clock, same PLL as clk_ppu_21_47).
  localparam [9:0] WV_H_TOTAL = 10'd682, WV_HDE0 = 10'd30, WV_HS = 10'd2;
  localparam [9:0] WV_V_TOTAL = 10'd524, WV_VDE0 = 10'd10;
  localparam [8:0] WV_SYNC_LINE = 9'd160;
  localparam signed [15:0] WV_HUD_Y = 16'sd120;  // the HUD copy: NES rows 0-239 shown at view rows 120-359
  localparam signed [15:0] WV_MT_HUD_X = -16'sd16, WV_MT_HUD_Y = 16'sd300;  // Metroid: NES (24, 34) at view (8, 334)

  wire [8:0] wv_scanline = wv_tap[108:100];
  wire [8:0] wv_cycle = wv_tap[99:91];

  // NES pixels into the frame buffer: the color at dot c is the pixel at x = c - 2.
  // Tag in bits 7:6: 0 background, 1 sprite, 2 HUD sprite (x 16-23, rows 96-215: the tank's HOV/POW meter at
  // rows 129-208, and on foot the GUN meter from row 97 down to the POW meter),
  // which wv_comp pins to the view's bottom-left corner instead of drawing it where the NES screen is.
  wire [8:0] wv_fx = wv_cycle - 9'd2;
  wire wv_fb_we = wv_tap[0] && wv_fx < 9'd256 && wv_scanline < 9'd240;
  // Metroid's HUD (energy and missiles, sprites at Y $21 and $2B, x $18-$3F): rows 34-51, x 24-63, pinned 8 pixels
  // in from the view's bottom-left corner.
  wire wv_mt = wv_game == 2'd2;
  wire wv_hud_px = wv_tap[7] && (wv_mt ?
      wv_fx >= 9'd24 && wv_fx < 9'd64 && wv_scanline >= 9'd34 && wv_scanline < 9'd52 :
      wv_fx >= 9'd16 && wv_fx < 9'd24 && wv_scanline >= 9'd96 && wv_scanline < 9'd216);

  // from the map program (wv_feed, below)
  wire wv_show_map;
  wire signed [15:0] wv_vx, wv_vy, wv_cx, wv_cy;

  // dock state into this clock domain
  reg [2:0] wv_dock_s = 3'd0;
  always @(posedge clk_wv_42_95) wv_dock_s <= {wv_dock_s[1:0], wv_docked_74};
  wire wv_docked = wv_dock_s[2];
  // and for the map program (clk_ppu_21_47), which sizes its camera to the view
  reg [2:0] wv_dock_p = 3'd0;
  always @(posedge clk_ppu_21_47) wv_dock_p <= {wv_dock_p[1:0], wv_docked_74};

  // beam position, 2x pixel clock domain (ce every other clock)
  reg wv_ce = 1'b0;
  reg [9:0] wv_h = 0;
  reg [9:0] wv_v = 0;
  reg [8:0] wv_line_prev = 0;
  reg wv_resync = 1'b0;
  reg wv_in_valid = 1'b0;
  reg [10:0] wv_px = 0, wv_py = 0;
  reg [3:0] wv_hs_d = 0, wv_vs_d = 0;
  reg wv_hs_now = 1'b0, wv_vs_now = 1'b0;
  reg [1:0] wv_slot = 2'd3;          // scaler slot for this frame
  reg wv_map_seen = 1'b0;            // the map has shown since the ROM loaded: stay in the map slot
  reg wv_black = 1'b0;               // this frame is black: a save or load is running (wv_feed blank)
  wire wv_frame_start = wv_ce && wv_h == 10'd0 && wv_v == 10'd0;
  // for wv_feed (clk_ppu_21_47): high for both clocks of the frame's first pixel, one clk_ppu_21_47 edge
  wire wv_frame_start_ppu = wv_h == 10'd0 && wv_v == 10'd0;

  // this frame's active window
  reg [9:0] wv_w, wv_hgt;
  always @* begin
    case (wv_slot)
      2'd0:    begin wv_w = 10'd640; wv_hgt = 10'd360; end
      2'd1:    begin wv_w = 10'd400; wv_hgt = 10'd360; end
      default: begin wv_w = 10'd256; wv_hgt = 10'd240; end
    endcase
  end

  always @(posedge clk_wv_42_95) begin
    wv_ce <= ~wv_ce;
    wv_line_prev <= wv_scanline;
    if (wv_scanline == WV_SYNC_LINE && wv_line_prev != WV_SYNC_LINE) wv_resync <= 1'b1;
    if (wv_frame_start) begin
      wv_black <= wv_blank || nes_hold;    // whole frames only (and while a resume waits to load)
      if (wv_show_map) wv_map_seen <= 1'b1;
      wv_slot <= {!(wv_map_seen || wv_show_map), !wv_docked};
    end
    if (!pll_core_locked || wv_load[34]) wv_map_seen <= 1'b0;   // a new ROM: back to the plain slot
    if (wv_ce) begin
      if (wv_resync) begin
        wv_resync <= 1'b0;
        if (wv_v != 10'd0 || wv_h > 10'd2) begin
          wv_h <= 10'd1;
          wv_v <= 10'd0;
        end else wv_h <= wv_h + 10'd1;
      end else if (wv_h == WV_H_TOTAL - 1'd1) begin
        wv_h <= 10'd0;
        wv_v <= wv_v == WV_V_TOTAL - 1'd1 ? 10'd0 : wv_v + 10'd1;
      end else wv_h <= wv_h + 10'd1;
      // the pixel for this position goes into the pipeline; sync goes through the same 4 steps
      wv_in_valid <= wv_h >= WV_HDE0 && wv_h < WV_HDE0 + wv_w && wv_v >= WV_VDE0 && wv_v < WV_VDE0 + wv_hgt;
      wv_px <= {1'b0, wv_h - WV_HDE0};
      wv_py <= {1'b0, wv_v - WV_VDE0};
      wv_hs_now <= wv_h == WV_HS;
      wv_vs_now <= wv_v == 10'd0 && wv_h == 10'd4;
      wv_hs_d <= {wv_hs_d[2:0], wv_hs_now};
      wv_vs_d <= {wv_vs_d[2:0], wv_vs_now};
    end
  end

  // what wv_comp draws this frame: the map (the map program sizes its camera to the docked or handheld view,
  // so the view never runs past the rooms' edges in either), or the NES picture
  // as it is, centered in a map slot or filling a plain slot
  wire wv_map_on = wv_show_map && !wv_slot[1];
  reg signed [15:0] wv_vx_o, wv_vy_o, wv_cx_o, wv_cy_o;
  always @* begin
    if (wv_map_on) begin
      wv_vx_o = wv_vx;
      wv_vy_o = wv_vy;
      wv_cx_o = wv_cx;
      wv_cy_o = wv_cy;
    end else begin
      wv_vx_o = 16'sd0;
      wv_vy_o = 16'sd0;
      case (wv_slot)
        2'd0:    begin wv_cx_o = 16'sd192; wv_cy_o = 16'sd60; end
        2'd1:    begin wv_cx_o = 16'sd72;  wv_cy_o = 16'sd60; end
        default: begin wv_cx_o = 16'sd0;   wv_cy_o = 16'sd0;  end
      endcase
    end
  end

  // the NES palette (Kitrinx, the core's default) into wv_comp's palette memory after power-up
  function [23:0] wv_kitrinx(input [5:0] i);
    case (i)
        6'd0: wv_kitrinx = 24'h666666;
        6'd1: wv_kitrinx = 24'h01247B;
        6'd2: wv_kitrinx = 24'h1B1489;
        6'd3: wv_kitrinx = 24'h39087C;
        6'd4: wv_kitrinx = 24'h520257;
        6'd5: wv_kitrinx = 24'h5C0725;
        6'd6: wv_kitrinx = 24'h571300;
        6'd7: wv_kitrinx = 24'h472300;
        6'd8: wv_kitrinx = 24'h2D3300;
        6'd9: wv_kitrinx = 24'h0E4000;
        6'd10: wv_kitrinx = 24'h004500;
        6'd11: wv_kitrinx = 24'h004124;
        6'd12: wv_kitrinx = 24'h003456;
        6'd13: wv_kitrinx = 24'h000000;
        6'd14: wv_kitrinx = 24'h000000;
        6'd15: wv_kitrinx = 24'h000000;
        6'd16: wv_kitrinx = 24'hADADAD;
        6'd17: wv_kitrinx = 24'h2759C9;
        6'd18: wv_kitrinx = 24'h4845DB;
        6'd19: wv_kitrinx = 24'h6F34CA;
        6'd20: wv_kitrinx = 24'h922B9B;
        6'd21: wv_kitrinx = 24'hA1305A;
        6'd22: wv_kitrinx = 24'h9B4018;
        6'd23: wv_kitrinx = 24'h885400;
        6'd24: wv_kitrinx = 24'h686700;
        6'd25: wv_kitrinx = 24'h3E7A00;
        6'd26: wv_kitrinx = 24'h1B8213;
        6'd27: wv_kitrinx = 24'h0D7C57;
        6'd28: wv_kitrinx = 24'h136C99;
        6'd29: wv_kitrinx = 24'h000000;
        6'd30: wv_kitrinx = 24'h000000;
        6'd31: wv_kitrinx = 24'h000000;
        6'd32: wv_kitrinx = 24'hFFFFFF;
        6'd33: wv_kitrinx = 24'h78ABFF;
        6'd34: wv_kitrinx = 24'h9897FF;
        6'd35: wv_kitrinx = 24'hC086FF;
        6'd36: wv_kitrinx = 24'hE27DEF;
        6'd37: wv_kitrinx = 24'hF281AF;
        6'd38: wv_kitrinx = 24'hED916D;
        6'd39: wv_kitrinx = 24'hDBA43B;
        6'd40: wv_kitrinx = 24'hBDB825;
        6'd41: wv_kitrinx = 24'h92CB33;
        6'd42: wv_kitrinx = 24'h6DD463;
        6'd43: wv_kitrinx = 24'h5ECEA8;
        6'd44: wv_kitrinx = 24'h65BEEA;
        6'd45: wv_kitrinx = 24'h525252;
        6'd46: wv_kitrinx = 24'h000000;
        6'd47: wv_kitrinx = 24'h000000;
        6'd48: wv_kitrinx = 24'hFFFFFF;
        6'd49: wv_kitrinx = 24'hCADBFF;
        6'd50: wv_kitrinx = 24'hD8D2FF;
        6'd51: wv_kitrinx = 24'hE7CCFF;
        6'd52: wv_kitrinx = 24'hF4C9F9;
        6'd53: wv_kitrinx = 24'hFACBDF;
        6'd54: wv_kitrinx = 24'hF7D2C4;
        6'd55: wv_kitrinx = 24'hEEDAAF;
        6'd56: wv_kitrinx = 24'hE1E3A5;
        6'd57: wv_kitrinx = 24'hD0EBAB;
        6'd58: wv_kitrinx = 24'hC2EEBF;
        6'd59: wv_kitrinx = 24'hBDEBDB;
        6'd60: wv_kitrinx = 24'hC0E4F7;
        6'd61: wv_kitrinx = 24'hB8B8B8;
        6'd62: wv_kitrinx = 24'h000000;
        6'd63: wv_kitrinx = 24'h000000;
    endcase
  endfunction
  reg [6:0] wv_pal_i = 0;
  always @(posedge clk_ppu_21_47) if (!wv_pal_i[6]) wv_pal_i <= wv_pal_i + 1'd1;

  // the map program and its hardware
  wire [63:0] wv_region;
  wire wv_solid;         // the map in one color: Metroid's short blanks between rooms
  wire [3:0] wv_chr_bank;
  wire [95:0] wv_col;
  wire wv_tm_we, wv_chr_we;
  wire [15:0] wv_tm_addr, wv_chr_addr;
  wire [9:0] wv_tm_data;
  wire [7:0] wv_chr_data;
  wv_feed feed (
      .clk(clk_ppu_21_47), .reset(~pll_core_locked), .tap(wv_tap), .load(wv_load), .ss(wv_ss), .ss_busy(wv_ssbusy),
      .game(wv_game), .solid(wv_solid),
      .frame_start(wv_frame_start_ppu), .docked(wv_dock_p[2]), .show_map(wv_show_map), .blank(wv_blank),
      .vx(wv_vx), .vy(wv_vy), .cx(wv_cx), .cy(wv_cy), .region(wv_region), .chr_bank(wv_chr_bank), .col(wv_col),
      .tm_we(wv_tm_we), .tm_addr(wv_tm_addr), .tm_data(wv_tm_data),
      .chr_we(wv_chr_we), .chr_addr(wv_chr_addr), .chr_data(wv_chr_data),
      .slots_done(wv_slots_done_s[1]),
      .pk_fresh(pk_fresh_s), .pk_size(pk_size_s), .pk_count(pk_count_s),
      .dm_req(wv_dm_req), .dm_addr(wv_dm_addr), .dm_rdata(wv_dm_rdata), .dm_done(wv_dm_done),
      .pkg_on(wv_pkg_on), .pkg_hx(wv_pkg_hx), .pkg_hy(wv_pkg_hy), .pkg_no_rooms(wv_pkg_no_rooms),
      .pk_hold(wv_pk_hold)
  );

  wire wv_valid;
  wire [23:0] wv_rgb;
  wv_comp wv (
      .clk(clk_wv_42_95), .ce(wv_ce), .wclk(clk_ppu_21_47), .fb_clk(clk_ppu_21_47),
      .vx(wv_vx_o), .vy(wv_vy_o), .cx(wv_cx_o), .cy(wv_cy_o),
      .hx(wv_pkg_on ? wv_pkg_hx : wv_mt ? WV_MT_HUD_X : 16'sd0), .hy(wv_pkg_on ? wv_pkg_hy : wv_mt ? WV_MT_HUD_Y : WV_HUD_Y),
      .hud_on(wv_map_on), .show_all(~wv_map_on),
      .chr_bank(wv_chr_bank),
      .region(wv_map_on ? wv_region : 64'd0), .no_rooms(wv_map_on && (wv_pkg_on ? wv_pkg_no_rooms : wv_mt)),
      .solid(wv_map_on && wv_solid), .col(wv_col),
      .tm_we(wv_tm_we), .tm_addr(wv_tm_addr), .tm_data(wv_tm_data),
      .chr_we(wv_chr_we), .chr_addr(wv_chr_addr), .chr_data(wv_chr_data),
      .fb_we(wv_fb_we), .fb_addr({wv_scanline[7:0], wv_fx[7:0]}), .fb_data({wv_hud_px, wv_tap[7] && !wv_hud_px, wv_tap[6:1]}),
      .pal_we(!wv_pal_i[6]), .pal_addr(wv_pal_i[5:0]), .pal_data(wv_kitrinx(wv_pal_i[5:0])),
      .in_valid(wv_in_valid), .px(wv_px), .py(wv_py),
      .out_valid(wv_valid), .rgb(wv_rgb)
  );

  // to the scaler, at the pixel clock (21.477 MHz, one clock per NES master clock, same PLL)
  reg video_de_reg = 1'b0;
  reg video_hs_reg = 1'b0;
  reg video_vs_reg = 1'b0;
  reg [23:0] video_rgb_reg = 24'h0;
  reg wv_de_prev = 1'b0;
  always @(posedge clk_video_21_47) begin
    video_de_reg  <= wv_valid;
    wv_de_prev    <= wv_valid;
    // pixels while DE; on the first clock after each line, the scaler slot (video.json) in bits 15:13
    // (black frames keep the slot, so the scaler never changes size)
    video_rgb_reg <= wv_valid ? (wv_black ? 24'h0 : wv_rgb) : (wv_de_prev ? {8'd0, 1'b0, wv_slot, 13'd0} : 24'h0);
    video_hs_reg  <= wv_hs_d[3];
    video_vs_reg  <= wv_vs_d[3];
  end

  assign video_rgb_clock = clk_video_21_47;
  assign video_rgb_clock_90 = clk_video_21_47_90deg;
  assign video_de = video_de_reg;
  assign video_hs = video_hs_reg;
  assign video_vs = video_vs_reg;
  assign video_rgb = video_rgb_reg;

  // Sound

  wire [15:0] audio;

  reg  [15:0] audio_buffer = 0;

  // Buffer audio to have better fitting on audio route
  always @(posedge clk_ppu_21_47) begin
    audio_buffer <= audio;
  end

  audio_mixer #(
      .DW(16),
      .STEREO(0)
  ) audio_mixer (
      .clk_74b  (clk_74b),
      .clk_audio(clk_ppu_21_47),

      // .reset()

      .vol_att(0),
      .mix(0),

      .is_signed(0),
      .core_l(audio_buffer),
      .core_r(audio_buffer),

      .audio_mclk(audio_mclk),
      .audio_lrck(audio_lrck),
      .audio_dac (audio_dac)
  );

  ///////////////////////////////////////////////

  wire clk_85_9;
  wire clk_ppu_21_47;
  wire clk_video_5_37;
  wire clk_video_5_37_90deg;
  wire clk_video_21_47;
  wire clk_video_21_47_90deg;
  wire clk_wv_42_95;

  // wire [63:0] reconfig_to_pll;
  // wire [63:0] reconfig_from_pll;

  wire pll_core_locked;

  reg  pll_reset = 0;

  mf_pllbase mp1 (
      .refclk(clk_74a),
      .rst   (pll_reset),
      // .rst(0),

      .outclk_0(clk_85_9),
      .outclk_1(clk_ppu_21_47),
      .outclk_2(clk_video_5_37),
      .outclk_3(clk_video_5_37_90deg),
      .outclk_4(clk_video_21_47),
      .outclk_5(clk_video_21_47_90deg),
      .outclk_6(clk_wv_42_95),

      // .reconfig_to_pll  (reconfig_to_pll),
      // .reconfig_from_pll(reconfig_from_pll),

      .locked(pll_core_locked)
  );

  // See https://github.com/agg23/openfpga-NES/issues/26

  // wire        cfg_waitrequest;
  // reg         cfg_write;
  // reg  [ 5:0] cfg_address;
  // reg  [31:0] cfg_data;

  // pll_reconfig pll_reconfig (
  //     .mgmt_clk(clk_74a),
  //     .mgmt_reset(0),
  //     .mgmt_waitrequest(cfg_waitrequest),
  //     .mgmt_read(0),
  //     .mgmt_readdata(),
  //     .mgmt_write(cfg_write),
  //     .mgmt_address(cfg_address),
  //     .mgmt_writedata(cfg_data),
  //     .reconfig_to_pll(reconfig_to_pll),
  //     .reconfig_from_pll(reconfig_from_pll)
  // );

  // wire pal = region != 0;

  // reg prev_pal = 0;
  // reg write_pal = 0;

  // reg [3:0] state = 0;

  // reg prev_pll_core_locked = 0;
  // reg [19:0] pll_reset_delay = 0;

  // always @(posedge clk_74a) begin
  //   prev_pal <= pal;
  //   prev_pll_core_locked <= pll_core_locked;

  //   cfg_write <= 0;
  //   if (prev_pal != pal) begin
  //     state <= 1;
  //     write_pal <= pal;
  //   end

  //   if (~pll_core_locked && prev_pll_core_locked) begin
  //     pll_reset_delay <= 20'hF_FFFF;
  //   end

  //   if (pll_reset_delay == 20'hFFFF) begin
  //     pll_reset <= 1;
  //   end else if (pll_reset_delay == 20'h0) begin
  //     pll_reset <= 0;
  //   end

  //   if (pll_reset_delay > 20'h0) begin
  //     pll_reset_delay <= pll_reset_delay - 20'h1;
  //   end

  //   if (!cfg_waitrequest) begin
  //     if (state) state <= state + 1'd1;
  //     case (state)
  //       1: begin
  //         cfg_address <= 0;
  //         cfg_data <= 0;
  //         cfg_write <= 1;
  //       end
  //       3: begin
  //         // Set fractional division
  //         // Config addresses come from https://www.intel.com/content/www/us/en/docs/programmable/683640/current/fractional-pll-dynamic-reconfiguration.html
  //         cfg_address <= 7;
  //         // NTSC: 425907062
  //         //   Mem: 85.908992 MHz
  //         //   Main: 21.477248 MHz
  //         //   Vid: 5.369312 MHz
  //         // PAL: 737738000
  //         //   Mem: 85.125472 MHz
  //         //   Main: 21.281368 MHz
  //         //   Vid: 5.320342 MHz
  //         cfg_data <= write_pal ? 737738000 : 425907062;
  //         cfg_write <= 1;
  //       end
  //       5: begin
  //         // Set counter C0
  //         cfg_address <= 'h5;
  //         cfg_data <= write_pal ? 32'h000404 : 32'h020403;
  //         cfg_write <= 1;
  //       end
  //       7: begin
  //         // Set counter C1
  //         cfg_address <= 'h5;
  //         cfg_data <= write_pal ? 32'h041010 : 32'h040E0E;
  //         cfg_write <= 1;
  //       end
  //       9: begin
  //         // Set counter C2
  //         cfg_address <= 'h5;
  //         cfg_data <= write_pal ? 32'h084040 : 32'h083838;
  //         cfg_write <= 1;
  //       end
  //       11: begin
  //         // Set counter C3
  //         cfg_address <= 'h5;
  //         cfg_data <= write_pal ? 32'h0C4040 : 32'h0C3838;
  //         cfg_write <= 1;
  //       end
  //       13: begin
  //         // Set counter M
  //         cfg_address <= 'h4;
  //         cfg_data <= write_pal ? 32'h20504 : 32'h00404;
  //         cfg_write <= 1;
  //       end
  //       15: begin
  //         // Begin fractional PLL reconfig
  //         cfg_address <= 2;
  //         cfg_data <= 0;
  //         cfg_write <= 1;
  //       end
  //     endcase
  //   end
  // end

endmodule
