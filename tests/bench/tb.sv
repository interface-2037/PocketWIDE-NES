`timescale 1ps/1ps
// Auto-resume bench: the real save_state_controller, resume_port and the Pocket's slot loader/unloader, with
// the SDRAM access rules and a stand-in save-state engine. One run is one start of the core (a bitstream
// load clears every register; the SDRAM keeps what it had), so a scenario is a run with plusargs.
module tb;
  parameter [1:0] GAME = 2'd1;
  parameter [1:0] LAY = 2'd2;
  parameter integer N = 609;
  parameter [31:0] FP = 32'h1234ABCD;   // 3.0, game 0: this ROM's CRC-32 of all its PRG (rom_fp.sv)
  parameter [7:0] BANKS = 8'd16;         // ... and its PRG size in 16 KB banks
  parameter [31:0] FP128 = 32'h0BADF00D; // beta 2's fingerprint of its first 128 KB
  parameter bit LEGOK = 0;               // its PRG is 128 KB or less: a beta 2 file may resume
  localparam [63:0] TR = {24'h505732, BANKS, FP};
  localparam integer SBYTES = N * 8;                        // one save state
  localparam integer FBYTES = SBYTES + (GAME == 2'd0 ? 8 : 0);  // the resume file (game 0: plus the fingerprint)

  reg clk74 = 0, clkppu = 0, clk85 = 0;
  always #6734 clk74 = ~clk74;
  always #23280 clkppu = ~clkppu;
  always #5820 clk85 = ~clk85;

  // bridge
  reg bridge_wr = 0, bridge_rd = 0;
  reg [31:0] bridge_addr = 0, bridge_wr_data = 0;
  wire [31:0] ss_bridge_rd, rb_read_data;

  // host controls
  reg savestate_load = 0, savestate_start = 0;
  wire sl_ack, sl_busy, sl_ok, sl_err, ss_ack_s, ss_busy_s, ss_ok, ss_err;
  reg inmenu = 0, allcomplete = 0;
  reg fresh = 0, auto_en = 1;
  reg nes_run = 0;
  reg pk_ready = 1;   // candidate: wv_feed holds a game-0 start until its package runs or is refused

  // core
  wire ss_save, ss_load, ss_rnw, ss_req, ss_ack, ss_busy, ss_loaded;
  wire [63:0] ss_din, ss_dout;
  wire [7:0] ss_be;
  wire resume_hold;
  wire rs_req, rs_we, rs_done;
  wire [12:0] rs_idx;
  wire [63:0] rs_wdata, rs_rdata;
  wire rb_wr, rb_rd;
  wire [15:0] rb_addr_in, rb_addr_out;
  wire [15:0] rb_addr = rb_wr ? rb_addr_in : rb_addr_out;
  wire [7:0] rb_din, rb_dout;
  reg rb_loaded = 0;
  always @(posedge clkppu) if (rb_wr) rb_loaded <= 1;

  save_state_controller #(.RES_DELAY(24'd40_000)) dut (
      .clk_74a(clk74), .clk_mem_85_9(clk85), .clk_ppu_21_47(clkppu),
      .bridge_wr(bridge_wr), .bridge_rd(bridge_rd), .bridge_endian_little(1'b0), .bridge_addr(bridge_addr),
      .bridge_wr_data(bridge_wr_data), .save_state_bridge_read_data(ss_bridge_rd),
      .savestate_load(savestate_load), .savestate_load_ack_s(sl_ack), .savestate_load_busy_s(sl_busy),
      .savestate_load_ok_s(sl_ok), .savestate_load_err_s(sl_err),
      .savestate_start(savestate_start), .savestate_start_ack_s(ss_ack_s), .savestate_start_busy_s(ss_busy_s),
      .savestate_start_ok_s(ss_ok), .savestate_start_err_s(ss_err),
      .ss_save(ss_save), .ss_load(ss_load), .ss_din(ss_din), .ss_dout(ss_dout), .ss_addr(26'd0), .ss_rnw(ss_rnw),
      .ss_req(ss_req), .ss_be(8'hFF), .ss_ack(ss_ack), .ss_busy(ss_busy), .ss_loaded(ss_loaded),
      .inmenu(inmenu), .allcomplete(allcomplete), .rb_loaded(rb_loaded), .nes_run(nes_run), .fresh(fresh),
      .auto_en(auto_en), .game(GAME), .g0_lay(GAME == 2'd0 ? LAY : 2'd0), .g0_trail(TR), .g0_fp128(FP128), .g0_legacy_ok(LEGOK), .g0_tr_idx(13'(N)),
      .resume_hold(resume_hold), .pk_ready(pk_ready),
      .rs_req(rs_req), .rs_we(rs_we), .rs_idx(rs_idx), .rs_wdata(rs_wdata), .rs_rdata(rs_rdata), .rs_done(rs_done));

  wire sleep_savestate, e_rd, e_wr;
  wire [24:0] e_addr;
  wire [7:0] e_din;
  engine_model #(.GAME(GAME), .LAY(LAY), .N(N)) eng (
      .clk(clkppu), .nes_run(nes_run), .pausecore(sleep_savestate || resume_hold),
      .ss_save(ss_save), .ss_load(ss_load), .ss_din(ss_din), .ss_dout(ss_dout), .ss_rnw(ss_rnw), .ss_req(ss_req),
      .ss_ack(ss_ack), .ss_busy(ss_busy), .ss_loaded(ss_loaded), .sleep_savestate(sleep_savestate),
      .sd_addr(e_addr), .sd_rd(e_rd), .sd_wr(e_wr), .sd_din(e_din));

  wire [24:0] ch2_addr;
  wire ch2_wr, ch2_rd, save_busy;
  wire [7:0] ch2_din, save_dout;
  assign rb_din = save_dout;
  // candidate (review R6): +dm=1 runs the map program's package reads from all complete on (one 8-byte read after
  // another, a few clocks apart, as during a package check), so menu, sleep, wake and resume meet them. As in the
  // core, they never run while the Pocket writes the slots (the map program waits for all complete); for resume and
  // Start fresh they last 1.5 ms with the resume held (pk_ready low), as the core's package hold does
  reg dm_on = 0, dm_req = 0, dm_block = 0;   // dm_block: the Pocket's slot read-back request (core_top)
  reg [21:0] dm_addr = 0;
  wire dm_done;
  wire [63:0] dm_rdata;
  integer dm_reads = 0, dm_at_quit = -1;
  reg [3:0] dm_gap = 0;
  always @(posedge clkppu) if (dm_on && allcomplete) begin   // the map program reads only after all complete
    if (dm_req == dm_done) begin
      if (dm_gap == 4'd9) begin dm_reads++; dm_addr <= {7'b1111000, 15'(dm_reads)}; dm_req <= ~dm_req; dm_gap <= 0; end
      else dm_gap <= dm_gap + 1'd1;
    end
  end
  resume_port rp (
      .clk(clk85), .rs_req(rs_req), .rs_we(rs_we), .rs_idx(rs_idx), .rs_wdata(rs_wdata), .rs_rdata(rs_rdata),
      .rs_done(rs_done), .dm_req(dm_req), .dm_block(dm_block), .dm_addr(dm_addr), .dm_rdata(dm_rdata), .dm_done(dm_done),
      .pk_wr(1'b0), .pk_addr(16'd0), .pk_dout(8'd0), .sleep_savestate(sleep_savestate), .ss_sdram_addr(e_addr), .ss_sdram_rd(e_rd),
      .ss_sdram_wr(e_wr), .ss_sdram_din(e_din), .rb_wr(rb_wr), .rb_rd(rb_rd), .rb_addr(rb_addr), .rb_dout(rb_dout),
      .save_addr(18'd0), .sd_buff_wr(1'b0), .sd_buff_rd(1'b0), .sd_buff_dout(8'd0), .clearing_ram(1'b0),
      .save_busy(save_busy), .save_dout(save_dout), .ch2_addr(ch2_addr), .ch2_wr(ch2_wr), .ch2_rd(ch2_rd),
      .ch2_din(ch2_din));
  sdram_model sd (.clk(clk85), .ch2_addr(ch2_addr), .ch2_rd(ch2_rd), .ch2_wr(ch2_wr), .ch2_din(ch2_din),
      .ch2_dout(save_dout), .ch2_busy(save_busy), .noise(1'b1));

  data_unloader #(.ADDRESS_MASK_UPPER_4(4'h5), .ADDRESS_SIZE(16), .READ_MEM_CLOCK_DELAY(7)) unl (
      .clk_74a(clk74), .clk_memory(clkppu), .bridge_rd(bridge_rd), .bridge_endian_little(1'b0),
      .bridge_addr(bridge_addr), .bridge_rd_data(rb_read_data), .read_en(rb_rd), .read_addr(rb_addr_out),
      .read_data(rb_din));
  data_loader #(.ADDRESS_MASK_UPPER_4(4'h5), .ADDRESS_SIZE(16), .WRITE_MEM_CLOCK_DELAY(7),
      .WRITE_MEM_EN_CYCLE_LENGTH(3)) ldr (
      .clk_74a(clk74), .clk_memory(clkppu), .bridge_wr(bridge_wr), .bridge_endian_little(1'b0),
      .bridge_addr(bridge_addr), .bridge_wr_data(bridge_wr_data), .write_en(rb_wr), .write_addr(rb_addr_in),
      .write_data(rb_dout));

  // ---------------- host ----------------
  reg dbg_on = 0;
  integer dbg_n = 0;
  always @(posedge clk85) if (dbg_on && dbg_n < 0 && (rb_rd || save_busy)) begin dbg_n++; $display("%t rb_rd=%b rb_addr=%h ch2_rd=%b ch2_addr=%h busy=%b dout=%h", $time, rb_rd, rb_addr, ch2_rd, ch2_addr, save_busy, save_dout); end
  integer fails = 0;
  task automatic check(input bit ok, input string what);
    if (ok) $display("  PASS %s", what);
    else begin $display("  FAIL %s", what); fails++; end
  endtask
  task automatic cyc74(input integer n); repeat (n) @(posedge clk74); endtask
  task automatic ms(input real t); #(t * 1e9); endtask
  task automatic bwrite(input [31:0] a, input [31:0] d);
    @(posedge clk74); bridge_addr <= a; bridge_wr_data <= d; bridge_wr <= 1;
    @(posedge clk74); bridge_wr <= 0;
    cyc74(160);
  endtask
  task automatic bread(input [31:0] a, output [31:0] d);
    @(posedge clk74); bridge_addr <= a; bridge_rd <= 1;
    @(posedge clk74); bridge_rd <= 0;
    cyc74(320);
    d = a[31:28] == 4'h5 ? rb_read_data : ss_bridge_rd;
  endtask

  byte fin[], fout[];
  function automatic [63:0] fword(input byte f[], input integer i);
    for (int j = 0; j < 8; j++) fword[8*j +: 8] = f[8*i + j];
  endfunction
  function automatic [63:0] eword(input [31:0] g, input integer kk);
    eword = {g ^ (kk * 32'h01000193), kk[31:0] ^ 32'hA5A5A5A5};
  endfunction
  wire [31:0] hdr_mine = {4'hA, 4'd1, LAY, GAME, 20'(N * 2)};
  // is this file a state of this game, and which game moment does it hold
  function automatic bit file_ok(input byte f[], output [31:0] id);
    reg [63:0] w;
    w = fword(f, 0);
    id = w[31:0];
    if (w[63:32] != hdr_mine) return 0;
    for (int i = 1; i < N; i++) if (fword(f, i) != eword(id, i)) return 0;
    if (GAME == 2'd0 && f.size() > SBYTES && fword(f, N) != TR) return 0;  // game 0: this ROM's
    return 1;
  endfunction

  task automatic boot(input bit with_file);
    // the Pocket loads the cartridge (not modeled), the NES starts, then the data slots load and it says all complete
    ms(0.2);
    nes_run <= 1;
    if (with_file) begin
      for (int m = 0; m < FBYTES / 4; m++)
        bwrite(32'h50000000 + m * 4, {fin[4*m], fin[4*m+1], fin[4*m+2], fin[4*m+3]});
    end
    ms(0.05);
    allcomplete <= 1;
    ms(0.3);
  endtask
  task automatic quit_read();
    // menu Quit: the Pocket reads the nonvolatile slots back (core already in reset: its CPU doesn't matter)
    reg [31:0] d;
    // The bridge reads run through the real data_unloader (as the save file's do), and every byte it takes from
    // the SDRAM is checked against the buffer (unl_bad). The unloader's own way of handing 4 bytes to the
    // bridge is the save file's, proven on the Pocket, so the file is taken from the buffer itself.
    fout = new[FBYTES];
    unl_seen = 0;
    dm_block <= !$test$plusargs("noblock");   // the Pocket asks to read the slots back first (dataslot_requestread)
    dm_at_quit = dm_reads;
    ms(0.01);
    for (int m = 0; m < FBYTES / 4; m++) bread(32'h50000000 + m * 4, d);
    for (int i = 0; i < FBYTES; i++) fout[i] = sd.mem.exists(25'h1F00000 + i) ? sd.mem[25'h1F00000 + i] : 8'hEE;
    check(unl_seen == FBYTES && unl_bad == 0, $sformatf("quit: the unloader got every byte right from the SDRAM (%0d of %0d, %0d wrong)", unl_seen, FBYTES, unl_bad));
  endtask
  integer unl_seen = 0, unl_bad = 0;
  always @(posedge clkppu) if (unl.data_write_req && unl.data_read_state == 6'(2 + 7 + 1)) begin
    unl_seen++;
    if (!sd.mem.exists(25'h1F00000 + unl.read_addr) || unl.fifo_data_in != sd.mem[25'h1F00000 + unl.read_addr]) unl_bad++;
  end
  task automatic save_file(input string fn, input byte f[]);
    integer fd = $fopen(fn, "wb");
    for (int i = 0; i < f.size(); i++) $fwrite(fd, "%c", f[i]);
    $fclose(fd);
  endtask
  task automatic load_file(input string fn);
    integer fd = $fopen(fn, "rb"), c;
    fin = new[FBYTES];
    for (int i = 0; i < FBYTES; i++) begin c = $fgetc(fd); fin[i] = c[7:0]; end
    $fclose(fd);
  endtask
  task automatic menu_open(); inmenu <= 1; ms(0.2); wait (dut.state == 0 && !ss_busy); ms(0.1); endtask
  task automatic menu_close(); inmenu <= 0; ms(0.2); endtask
  integer ovf_before = 0;
  task automatic apf_load(input [31:0] id, input [31:0] hdr);
    // the Pocket's own load (a wake or a Memory): copy the stream in, then ask
    reg [63:0] w;
    ovf_before = dut.fifo_load.overflow;
    for (int i = 0; i < N; i++) begin
      w = i == 0 ? {hdr, id} : eword(id, i);
      bwrite(32'h40000000 + i * 8, {w[7:0], w[15:8], w[23:16], w[31:24]});
      bwrite(32'h40000000 + i * 8 + 4, {w[39:32], w[47:40], w[55:48], w[63:56]});
    end
    savestate_load <= 1;
    wait (sl_ack); @(posedge clk74); savestate_load <= 0;
    wait (sl_ok || sl_err);
    ms(0.1);
    $display("  [op] apf_load id %0h header %h: %s, load FIFO overflows in this operation %0d", id, hdr,
             sl_ok ? "accepted" : "refused", dut.fifo_load.overflow - ovf_before);
  endtask
  task automatic apf_save(output byte s[]);
    // the Pocket's own save (sleep or a Memory): ask, then read the stream out
    reg [31:0] d;
    savestate_start <= 1;
    wait (ss_ack_s); @(posedge clk74); savestate_start <= 0;
    wait (ss_ok || ss_err);
    s = new[SBYTES];
    for (int m = 0; m < SBYTES / 4; m++) begin
      wait (!dut.fifo_save_rd_empty);
      bread(32'h40000000 + m * 4, d);
      {s[4*m], s[4*m+1], s[4*m+2], s[4*m+3]} = d;
    end
    wait (!ss_busy);
    ms(0.1);
  endtask

  // watch the hold: how long, and whether the game moved during it
  integer hold_cycles = 0;
  reg [31:0] gen_at_hold = 0;
  integer gen_moved_in_hold = 0;
  reg prev_hold = 0;
  integer hold_age = 0;
  realtime t_ac = 0, t_rel = 0;
  always @(posedge allcomplete) t_ac = $realtime;
  always @(negedge resume_hold) t_rel = $realtime;
  function automatic bit short_hold(); return !resume_hold && t_rel >= t_ac && t_rel - t_ac < 0.3e9; endfunction
  reg [31:0] prev_gen = 0, gen_at_release = 0;
  always @(posedge clkppu) begin
    prev_hold <= resume_hold;
    if (resume_hold) hold_cycles <= hold_cycles + 1;
    if (resume_hold && !prev_hold) gen_at_hold <= eng.gen;
    // the game only moves on its own by +1 (a load sets it); the first 30 clocks are the pause settling
    hold_age <= resume_hold ? hold_age + 1 : 0;
    if (resume_hold && hold_age > 40 && eng.gen == prev_gen + 1) gen_moved_in_hold <= gen_moved_in_hold + 1;
    prev_gen <= eng.gen;
    if (prev_hold && !resume_hold) gen_at_release <= eng.gen;
  end

  string sc, fi, fo;
  reg [31:0] id_in, id_out, id2;
  byte s[];
  initial begin
    if (!$value$plusargs("sc=%s", sc)) sc = "fresh";
    if (!$value$plusargs("in=%s", fi)) fi = "";
    if (!$value$plusargs("out=%s", fo)) fo = "out.bin";
    if (fi != "") load_file(fi);
    if ($test$plusargs("dm")) dm_on = 1;
    if ($test$plusargs("dm") && (sc == "resume" || sc == "fresh_start")) fork
      begin pk_ready <= 0; wait (allcomplete); #(1.5e9); dm_on <= 0; pk_ready <= 1; end   // the check: 1.5 ms after all complete
    join_none
    $display("== game %0d, scenario %s, file in '%s' ==", GAME, sc, fi);

    if (sc == "fresh") begin
      // no resume file: the game starts at once, a snapshot is taken when the menu opens, the file has it
      boot(0);
      ms(2.0);
      check(short_hold(), "no file: held only until the slots are in");
      check(eng.gen > 32'h100, "no file: the game runs");
      menu_open();
      id2 = eng.gen;
      quit_read();
      $display("  mem0 %h%h%h%h fout0 %h", sd.mem[25'h1F00000+7], sd.mem[25'h1F00000+6], sd.mem[25'h1F00000+5], sd.mem[25'h1F00000+4], fword(fout,0));
      check(file_ok(fout, id_out), $sformatf("quit: the file is a whole state of this game (moment %0h)", id_out));
      check(id_out == id2 || id_out + 1 == id2, "quit: the file holds the moment the menu opened");
      save_file(fo, fout);
    end

    if (sc == "resume" || sc == "resume_menu") begin
      // a resume file: the game is held paused and black, then the file loads
      void'(file_ok(fin, id_in));
      boot(1);
      ms(0.2);
      check(resume_hold == 1, "file: the game is held while the resume waits");
      if (sc == "resume_menu") begin menu_open(); menu_close(); end
      wait (!resume_hold);
      ms(0.5);
      check(eng.loads_ok == 1 && eng.loads_bad == 0 && eng.refused == 0, "resume: one clean load, word by word");
      check(gen_moved_in_hold == 0, "resume: the game didn't move while held");
      check(gen_at_release == id_in, $sformatf("resume: the game is at the file's moment when it shows (%0h, file %0h)", gen_at_release, id_in));
      $display("  hold lasted %0.1f ms", hold_cycles * 46.56e-6);
      ms(3.0);
      menu_open();
      quit_read();
      check(file_ok(fout, id_out) && id_out > id_in, $sformatf("after playing on, the file has the new moment (%0h)", id_out));
      save_file(fo, fout);
    end

    if (sc == "resume_pkg") begin
      // candidate: the package hold (pk_ready low) lasts past the resume delay; the state must load only after it
      void'(file_ok(fin, id_in));
      pk_ready <= 0;
      boot(1);
      ms(3.0);
      check(resume_hold == 1 && eng.loads_ok == 0 && eng.refused == 0, "package hold: no resume load while the package is checked");
      pk_ready <= 1;
      wait (!resume_hold);
      ms(0.5);
      check(eng.loads_ok == 1 && eng.loads_bad == 0 && eng.refused == 0, "package hold, then resume: one clean load");
      check(gen_moved_in_hold == 0, "package hold, then resume: the game didn't move while held");
      check(gen_at_release == id_in, $sformatf("package hold, then resume: the game is at the file's moment (%0h, file %0h)", gen_at_release, id_in));
    end

    if (sc == "auto_off") begin
      void'(file_ok(fin, id_in));
      boot(1);
      ms(0.05);
      auto_en <= 0;   // the Pocket writes the saved menu settings after the slots
      wait (!resume_hold);
      ms(0.5);
      check(eng.loads_ok == 0 && eng.refused == 0, "auto-resume off: nothing loads");
      check(eng.gen < id_in, "auto-resume off: the game starts from the beginning");
      ms(2.0);
      menu_open();
      quit_read();
      check(file_ok(fout, id_out) && id_out != id_in, "auto-resume off: snapshots still go to the file");
    end

    if (sc == "wake") begin
      // sleep left a resume file and a sleep state; on wake the Pocket loads its own state first
      void'(file_ok(fin, id_in));
      boot(1);
      ms(0.05);
      apf_load(32'h7777, hdr_mine);
      check(sl_ok && !sl_err, "wake: the Pocket's load is accepted");
      ms(1.0);
      check(eng.loads_ok == 1 && eng.gen >= 32'h7777 && eng.gen < 32'h7790, $sformatf("wake: the game is at the wake state (%0h), no resume on top", eng.gen));
      check(resume_hold == 0, "wake: nothing held");
    end

    if (sc == "fresh_start") begin
      // Start fresh after a resume, then quit without opening the menu again
      void'(file_ok(fin, id_in));
      boot(1);
      wait (!resume_hold);
      ms(1.0);
      fresh <= 1; ms(0.1); fresh <= 0;
      ms(0.5);
      quit_read();
      check(fword(fout, 0) == 64'd0, "Start fresh: the file is marked empty until the next snapshot");
      save_file(fo, fout);
    end

    if (sc == "empty_file") begin
      // a file marked empty, or someone else's: no hold, no load
      boot(1);
      ms(2.0);
      check(short_hold() && eng.loads_ok == 0 && eng.refused == 0, "file that isn't this game's state: ignored, held only until the slots are in");
    end

    if (sc == "stale") begin
      // the SDRAM still holds an earlier buffer, but no file came in (deleted file): no resume
      for (int i = 0; i < FBYTES; i++) sd.mem[25'h1F00000 + i] = fin[i];
      boot(0);
      ms(2.0);
      check(short_hold() && eng.loads_ok == 0, "stale SDRAM, no file: no resume, held only until the slots are in");
    end

    if (sc == "sleep") begin
      // sleep: a snapshot for the resume file, then the Pocket's own save; both hold the same moment
      boot(0);
      ms(2.0);
      apf_save(s);
      check(ss_ok, "sleep: the Pocket's save finishes");
      check(file_ok(s, id2), $sformatf("sleep: the Pocket's save is a whole state (%0h)", id2));
      quit_read();
      check(file_ok(fout, id_out), "sleep: the resume file is a whole state");
      check(id_out == id2, "sleep: same moment in both");
      begin bit same = 1; for (int i = 0; i < SBYTES; i++) if (fout[i] != s[i]) same = 0;
        check(same, "sleep: the resume file is byte for byte the Pocket's own save-state file"); end
      if (GAME == 2'd0) check(fword(fout, N) == TR, "sleep: game 0: the ROM's trailer (all its PRG and size) follows the state");
      check(eng.saves == 2, "sleep: two saves (snapshot, then the Pocket's)");
      apf_load(32'h4444, {4'hA, 4'd1, LAY, ~GAME, 20'(N * 2)});
      check(sl_err && !sl_ok, "another game's state through the Pocket: refused and reported");
    end

    if (sc == "refused_then_valid") begin
      // Phase 2: a refused transfer (another game's state) followed at once, with no reset, by a correct one
      integer o1, o2, ok0, bad0;
      boot(0);
      ms(2.0);
      apf_load(32'h4444, {4'hA, 4'd1, LAY, ~GAME, 20'(N * 2)});
      o1 = dut.fifo_load.overflow - ovf_before;
      check(sl_err && !sl_ok, "another game's state: refused");
      ok0 = eng.loads_ok; bad0 = eng.loads_bad;
      apf_load(32'h5555, hdr_mine);
      o2 = dut.fifo_load.overflow - ovf_before;
      check(sl_ok && !sl_err, "then this game's state, no reset between: accepted");
      check(eng.loads_ok == ok0 + 1 && eng.loads_bad == bad0 && eng.mism == 0,
            $sformatf("every word of it reached the engine intact (loads ok %0d, bad %0d, word mismatches %0d)", eng.loads_ok - ok0, eng.loads_bad - bad0, eng.mism));
      ms(0.5);
      check(eng.gen >= 32'h5555 && eng.gen < 32'h5570, $sformatf("the game runs from the loaded state (%0h)", eng.gen));
      check(o2 == 0, $sformatf("no load FIFO overflow during the valid load (%0d)", o2));
      $display("  refused load overflowed the FIFO model %0d times (its words are never consumed)", o1);
    end

    if ($test$plusargs("dm")) begin
      integer d0;
      d0 = dm_at_quit >= 0 ? dm_at_quit : dm_reads;
      check(d0 > 50, $sformatf("package reads ran through it (%0d reads before any slot read-back)", d0));
      if (dm_at_quit < 0 && dm_on) begin d0 = dm_reads; ms(0.3); check(dm_reads > d0, "package reads go on after it"); end
    end
    $display("== %s: %0d failures (sdram reads %0d writes %0d, fifo overflows %0d) ==", sc, fails, sd.reads, sd.writes,
             dut.fifo_load.overflow);
    $finish;
  end
  initial begin #(400.0 * 1e9); $display("TIMEOUT"); $finish; end
endmodule
