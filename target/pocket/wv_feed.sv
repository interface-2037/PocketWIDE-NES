// wv_feed: feeds the wide view (wv_comp) for Blaster Master and Metroid.
// A small RISC-V CPU (picorv32, rv32i) runs the map program (wv_fw: the area map, the camera, the
// rooms shown). The hardware around it watches the NES and copies what the program needs:
//  - the game's PRG banks 0-2 and the area table in bank 7, from the ROM as it loads
//  - the game's CHR banks 8-23 (the background tiles of every area), from the ROM as it loads
//  - the nametables, from the PPU's writes
//  - a few RAM bytes (area, camera, player, scroll), snapshotted at each scroll write ($2005)
//  - mirroring, background on, the background palette, the background CHR bank in use
//
// Metroid (v2): its map data lives in banks 0-5 and 7, more than the 48 KB copy holds, so for a 128 KB PRG,
// CHR RAM, MMC1 cart (the iNES header says so, before the PRG arrives) the copy keeps only windows of the ROM
// (fw/mt_core.h): banks 1-5 $9500-$95FF and $A000-$AFFF, bank 0 $A500-$A9FF, bank 7 $CA00-$CAFF, and the rest
// of the copy (0x5B00-0xBFFF) is the map program's scratch RAM. Its CHR is RAM: the copy follows the PPU's
// writes to $0000-$1FFF (and a save-state load's). The RAM bytes copied are Metroid's ($74, $49, $4F, $50, $FF),
// and the camera for the NES picture comes from them. With game = 1 (Blaster Master) everything is as in v1.
// Everything runs on the NES master clock (clk_ppu_21_47).
//
// CPU memory map: 0x0000_0000 program RAM (24 KB), 0x1000_0000 PRG copy (bank * 0x4000 + offset,
// banks 0-2; 0x1002_0000 the bank 7 table $C9F4-$CA13), 0x2000_0000 nametables (2 KB),
// 0x3000_0000 registers (fw_hw.h), 0x4000_0000 tile map writes (ty * 256 + tx, {palette, tile}).
//
// Dec 13 fixes (the map kept switching off on the Pocket):
//  - "background on" is the value seen in the middle of the picture (line 120). Blaster Master turns
//    rendering off at the start of every vertical blank and back on after its scroll writes, so the
//    value at the time the map program reads it (just after the first scroll write) was nearly always off.
//  - mirroring is decoded from every nametable access (which CIRAM half the address went to), so it
//    follows a mirroring change at once. The old rule kept the last value seen for $2400 and $2800 and
//    went stale for whichever of the two the game stopped using.
module wv_fw_ram #(parameter INIT = "wv_fw", WORDS = 6144, AW = 13) (
    input  logic          clk,
    input  logic          en,
    input  logic [AW-1:0] addr,
    input  logic [3:0]    we,
    input  logic [31:0]   d,
    output logic [31:0]   q
);
`ifdef VERILATOR
    logic [31:0] mem [0:WORDS-1];
    logic [AW-1:0] ra;
    initial $readmemh("wv_fw.hex", mem);
    always_ff @(posedge clk)
        if (en) begin
            for (int i = 0; i < 4; i++)
                if (we[i]) mem[addr][8*i +: 8] <= d[8*i +: 8];
            ra <= addr;
        end
    assign q = mem[ra];
`else
    // two blocks, 4096 words (16 M10K) and 2048 words (8 M10K): one 6144-word block is built 8192 deep (32 M10K)
    logic [31:0] q_lo, q_hi;
    logic hi_r;
    always_ff @(posedge clk) if (en) hi_r <= addr[12];
    assign q = hi_r ? q_hi : q_lo;
    altsyncram #(
        .operation_mode("SINGLE_PORT"),
        .width_a(32), .widthad_a(12), .numwords_a(4096),
        .width_byteena_a(4),
        .outdata_reg_a("UNREGISTERED"),
        .clock_enable_input_a("NORMAL"),
        .read_during_write_mode_port_a("NEW_DATA_NO_NBE_READ"),
        .init_file({INIT, "_lo.mif"}),
        .ram_block_type("M10K"),
        .power_up_uninitialized("FALSE"),
        .intended_device_family("Cyclone V"),
        .lpm_type("altsyncram")
    ) ram_lo (
        .clock0(clk), .clocken0(en && !addr[12]), .address_a(addr[11:0]), .wren_a(|we && !addr[12]), .byteena_a(we),
        .data_a(d), .q_a(q_lo)
    );
    altsyncram #(
        .operation_mode("SINGLE_PORT"),
        .width_a(32), .widthad_a(11), .numwords_a(2048),
        .width_byteena_a(4),
        .outdata_reg_a("UNREGISTERED"),
        .clock_enable_input_a("NORMAL"),
        .read_during_write_mode_port_a("NEW_DATA_NO_NBE_READ"),
        .init_file({INIT, "_hi.mif"}),
        .ram_block_type("M10K"),
        .power_up_uninitialized("FALSE"),
        .intended_device_family("Cyclone V"),
        .lpm_type("altsyncram")
    ) ram_hi (
        .clock0(clk), .clocken0(en && addr[12]), .address_a(addr[10:0]), .wren_a(|we && addr[12]), .byteena_a(we),
        .data_a(d), .q_a(q_hi)
    );
`endif
endmodule

module wv_feed (
    input  logic        clk,
    input  logic        reset,
    input  logic [127:0] tap,               // nes.v wv_tap
    input  logic [34:0]  load,              // nes_top wv_load: {downloading, write, addr[24:0], data}
    input  logic [66:0]  ss,                // nes.v wv_ss: what a save-state load writes back
    input  logic [1:0]   game,              // nes_top: 1 Blaster Master, 2 Metroid, 0 another game
    output logic        solid,              // Metroid: the map in one color this frame
    input  logic        ss_busy,            // nes.v savestate_busy: a save or load (or a wake) is running
    // to the picture side
    input  logic        frame_start,        // one clock: the view's frame begins, new values go live
    input  logic        docked,             // the Pocket is in the Dock: the map program sizes its camera to the docked view
    output logic        show_map,
    output logic        blank,              // keep the screen black (core_top applies it from the next frame start)
    output logic signed [15:0] vx, vy, cx, cy,
    output logic [63:0] region,
    output logic [3:0]  chr_bank,           // background CHR bank in use, minus 8
    output logic [95:0] col,                // background palettes, NES color numbers
    output logic        tm_we,  output logic [15:0] tm_addr, output logic [9:0] tm_data,
    output logic        chr_we, output logic [15:0] chr_addr, output logic [7:0] chr_data,
    // 3.0: game packages (only for games without a built-in profile, game = 0)
    input  logic        slots_done,         // the Pocket has finished loading the data slots (synced, level)
    // candidate (v3-pkg-session): what data slot 13 got in this load (core_top, synced): {slot 13 written since the
    // load began, its size from the Pocket's write request}. Lets the loader tell a package of this load from one
    // left in SDRAM by an earlier load.
    input  logic        pk_fresh,
    input  logic [16:0] pk_size,
    input  logic [16:0] pk_count,           // bytes of slot 13 written in this load
    output logic        dm_req,             // DMA read of 8 SDRAM bytes: toggles with each request (resume_port)
    output logic [21:0] dm_addr,            // the SDRAM byte address / 8
    input  logic [63:0] dm_rdata,           // the 8 bytes, stable once dm_done has toggled to match dm_req
    input  logic        dm_done,            // toggles when a request is done (another clock domain)
    output logic        pkg_on,             // a package runs the wide view
    output logic signed [15:0] pkg_hx, pkg_hy,   // its HUD box
    output logic        pkg_no_rooms,       // its map has no room grid
    output logic        pk_hold             // candidate: keep this game paused until its package runs or is refused
);
    // ---- the taps ----
    wire       ppu_ce     = tap[0];
    wire       cpu_ce     = tap[8];
    wire [15:0] addr      = tap[24:9];
    wire [7:0] dbus       = tap[32:25];
    wire       mw_int     = tap[33];
    wire       nt_write   = tap[34];
    wire [13:0] ppu_addr  = tap[48:35];
    wire [7:0] ppu_wdata  = tap[56:49];
    wire       vram_a10   = tap[57];
    wire       vram_ce    = tap[58];
    wire [1:0] bgchr_we   = tap[60:59];
    wire       pal_we     = tap[80];
    wire [3:0] pal_a      = tap[84:81];
    wire [5:0] pal_d      = tap[90:85];
    wire [8:0] scanline   = tap[108:100];
    wire [4:0] chr_sel    = tap[113:109];
    wire       downloading = load[34];
    wire       ld_we      = load[33];
    wire [24:0] ld_addr   = load[32:8];
    wire [7:0] ld_data    = load[7:0];
    wire [7:0] ss_data    = ss[7:0];
    wire [10:0] ss_addr   = ss[18:8];
    wire       ss_ram     = ss[19];              // CPU RAM byte ss_addr
    wire       ss_nt      = ss[20];              // nametable byte ss_addr ({A10, address})
    wire       ss_loading = ss[21];
    wire       ss_pal     = ss[22];              // palette entries j, 4+j, 8+j, 12+j (j = ss[24:23])
    wire [1:0] ss_palj    = ss[24:23];
    wire       ss_ppu1    = ss[49];              // PPU register word: bg pattern table ss[27], bg on ss[31]
    wire       ss_map1    = ss[50];              // MMC1 word: CHR banks ss[63:54], CHR mode ss[53], mirroring ss[52:51]
    wire       ss_chr     = ss[64];              // CHR RAM byte {ss[66:65], ss_addr}
    wire       mt         = game == 2'd2;

    // ---- the ROM, copied as it loads ----
    logic rom_ok = 1'b0;
    logic dl_prev = 1'b0;
    always_ff @(posedge clk) begin
        dl_prev <= downloading;
        if (downloading) rom_ok <= 1'b0;
        else if (dl_prev) rom_ok <= 1'b1;
    end
    // The iNES header comes first (the loader writes it at 0-15, then the PRG from 0): 8 x 16 KB of PRG, no CHR ROM,
    // mapper 1 means the window layout (Metroid's). A ROM's header is read while it loads, before the copy fills.
    logic [4:0] hdr_n = 5'd0;
    logic [7:0] h_prg, h_chr, h_f6, h_f7;
    logic h_dirty;                                              // bytes 9-15 hold junk: byte 7 isn't trusted
    logic mt_win = 1'b0;
    always_ff @(posedge clk) begin
        if (!downloading) hdr_n <= 5'd0;
        if (downloading && !dl_prev) mt_win <= 1'b0;           // a new ROM: the plain copy until its header says
        if (downloading && ld_we && hdr_n != 5'd16) begin
            hdr_n <= hdr_n + 1'd1;
            case (ld_addr[3:0])
                4'd4: h_prg <= ld_data;
                4'd5: h_chr <= ld_data;
                4'd6: h_f6 <= ld_data;
                4'd7: h_f7 <= ld_data;
                4'd9: h_dirty <= ld_data[7:1] != 7'd0;
                default: if (ld_addr[3:0] > 4'd9 && ld_data != 8'd0) h_dirty <= 1'b1;
            endcase
            // the mapper number as the game loader reads it (rtl/gameloader.sv): an old-style header with junk in
            // bytes 9-15 ("DiskDude!") keeps only byte 6's half
            if (hdr_n == 5'd15)
                mt_win <= h_prg == 8'd8 && h_chr == 8'd0 && h_f6[7:4] == 4'd1 &&
                          (h_f7[7:4] == 4'd0 || (h_f7[3:2] != 2'b10 && (h_dirty || ld_data != 8'd0)));
        end
    end
    wire ld_prg = hdr_n == 5'd16 && ld_we && ld_addr < 25'h20000;      // the PRG, after the header
    // 3.0: the device fingerprint of the whole PRG (rotate left 5, xor each byte, in load order) and its length,
    // for checking that a package belongs to this ROM. Over the first 128 KB it is nes_top's game rule.
    logic [31:0] fp_all = 32'd0;
    logic [21:0] fp_n = 22'd0;
    logic [24:0] fp_last = 25'd0;
    always_ff @(posedge clk) begin
        if (downloading && !dl_prev) begin fp_all <= 32'd0; fp_n <= 22'd0; end
        else if (hdr_n == 5'd16 && ld_we && ld_addr < 25'h200000) begin
            fp_last <= ld_addr;
            if (ld_addr == 25'd0) begin fp_all <= {24'd0, ld_data}; fp_n <= 22'd1; end
            else if (ld_addr == fp_last + 1'd1) begin
                fp_all <= {fp_all[26:0], fp_all[31:27]} ^ {24'd0, ld_data};
                fp_n <= fp_n + 1'd1;
            end
        end
    end
    wire [2:0] ld_b = ld_addr[16:14];
    wire [15:0] ld_a = {ld_b == 3'd7 ? 2'b11 : 2'b10, ld_addr[13:0]}; // its CPU address
    wire [2:0] ld_b1 = ld_b - 3'd1;
    logic win_hit;
    logic [15:0] win_dst;
    always_comb begin
        win_hit = 1'b0;
        win_dst = 16'd0;
        if (ld_b >= 3'd1 && ld_b <= 3'd5 && ld_a[15:8] == 8'h95) begin
            win_hit = 1'b1; win_dst = {ld_b1, 12'h000} + {4'd0, ld_b1, 8'h00} + {8'd0, ld_a[7:0]};
        end else if (ld_b >= 3'd1 && ld_b <= 3'd5 && ld_a[15:12] == 4'hA) begin
            win_hit = 1'b1; win_dst = {ld_b1, 12'h000} + {4'd0, ld_b1, 8'h00} + 16'h0100 + {4'd0, ld_a[11:0]};
        end else if (ld_b == 3'd0 && ld_a >= 16'hA500 && ld_a < 16'hAA00) begin
            win_hit = 1'b1; win_dst = 16'h5500 + (ld_a - 16'hA500);
        end else if (ld_b == 3'd7 && ld_a[15:8] == 8'hCA) begin
            win_hit = 1'b1; win_dst = {8'h5A, ld_a[7:0]};
        end
    end
    // the copy's write port: the loader's PRG (all of 0-0xBFFF, or Metroid's windows), or the map program's
    // own writes to its scratch RAM (Metroid only, outside a load)
    wire prg_ld_we = mt_win ? ld_prg && win_hit : ld_we && ld_addr < 25'h0C000;
    wire [15:0] prg_ld_addr = mt_win ? win_dst : ld_addr[15:0];
    wire tbl_we = ld_we && ld_addr >= 25'h1C9F4 && ld_addr < 25'h1CA14;
    wire [24:0] ld_tbl = ld_addr - 25'h1C9F4;
    // CHR: Blaster Master's banks 8-23 from the ROM as it loads; Metroid's CHR RAM from the PPU's writes and a load's
    wire chr_ld_we = ld_we && ld_addr >= 25'h208000 && ld_addr < 25'h218000;
    wire [24:0] ld_chr = ld_addr - 25'h208000;
    wire chr_ppu_we = ppu_ce && nt_write && !ppu_addr[13];
    // ---- 3.0 package registers (written by the map program; only game 0 can turn them on) ----
    logic        copy_wr = 1'b0;            // the map program may write the PRG copy and the CHR copy
    logic        pkg_fault = 1'b0;          // the watchdog stopped a package: plain picture until the next ROM
    logic        wd_trip = 1'b0;            // one clock: the watchdog resets the map CPU
    logic [10:0] cap_a [0:11];              // the RAM addresses captured at each scroll write, in package mode
    logic [2:0]  cam_xsh = 3'd4, cam_ysh = 3'd4;   // camera: ({hi, lo} >> shift), 11 bits
    logic        cam_rows = 1'b0;           // camera Y in rows of 240 lines: hi * 240 + lo
    logic        cam_fw = 1'b0;             // camera from the program itself (IO_CX/IO_CY), may be a frame late
    logic        chr_ram = 1'b0;            // CHR copy follows the PPU's CHR RAM writes (else the program fills it)
    logic [4:0]  chr_base = 5'd8;           // CHR ROM: the 4 KB bank shown as copy bank 0
    logic [1:0]  dm_done_s = 2'd0;
    wire         dm_busy = dm_req != dm_done_s[1];

    // ---- the CPU ----
    logic        mem_valid, mem_instr, mem_ready;
    logic [31:0] mem_addr, mem_wdata, mem_rdata;
    logic [3:0]  mem_wstrb;
    logic [3:0]  cpu_rst = 4'hF;
    always_ff @(posedge clk) cpu_rst <= (reset || downloading || wd_trip) ? 4'hF : {cpu_rst[2:0], 1'b0};
    picorv32 #(
        .ENABLE_COUNTERS(0), .ENABLE_COUNTERS64(0), .ENABLE_REGS_DUALPORT(1),
        .TWO_STAGE_SHIFT(1), .BARREL_SHIFTER(0), .COMPRESSED_ISA(0),
        .CATCH_MISALIGN(0), .CATCH_ILLINSN(0), .ENABLE_MUL(0), .ENABLE_DIV(0), .ENABLE_IRQ(0),
        .PROGADDR_RESET(32'h0), .STACKADDR(32'h6000)
    ) cpu (
        .clk(clk), .resetn(!cpu_rst[3]), .trap(),
        .mem_valid(mem_valid), .mem_instr(mem_instr), .mem_ready(mem_ready),
        .mem_addr(mem_addr), .mem_wdata(mem_wdata), .mem_wstrb(mem_wstrb), .mem_rdata(mem_rdata),
        .mem_la_read(), .mem_la_write(), .mem_la_addr(), .mem_la_wdata(), .mem_la_wstrb(),
        .pcpi_valid(), .pcpi_insn(), .pcpi_rs1(), .pcpi_rs2(),
        .pcpi_wr(1'b0), .pcpi_rd(32'h0), .pcpi_wait(1'b0), .pcpi_ready(1'b0),
        .irq(32'h0), .eoi(), .trace_valid(), .trace_data()
    );

    // every access takes two clocks: the address goes into the block RAMs, then the answer
    logic ack = 1'b0;
    always_ff @(posedge clk) ack <= mem_valid && !ack && !cpu_rst[3];
    assign mem_ready = ack;
    wire start = mem_valid && !ack;
    wire wr = start && |mem_wstrb;
    wire [3:0] region_sel = mem_addr[31:28];
    wire capset_we = wr && region_sel == 4'h3 && mem_addr[6:2] == 5'd31;   // candidate: see the captures below
    // 3.0: a package fills the CHR copy itself (word writes to 0x5000_0000 + 4 * index, the byte in bits 7-0),
    // or follows the CHR RAM like Metroid
    wire cpu_chr_we = start && |mem_wstrb && mem_addr[31:28] == 4'h5 && game == 2'd0 && copy_wr && !downloading;
    wire chr_follow = mt || (pkg_on && chr_ram);
    always_comb begin
        if (cpu_chr_we) begin
            chr_we = 1'b1; chr_addr = mem_addr[17:2]; chr_data = mem_wdata[7:0];
        end else if (!chr_follow) begin
            chr_we = chr_ld_we && !pkg_on; chr_addr = ld_chr[15:0]; chr_data = ld_data;
        end else if (ss_chr) begin
            chr_we = 1'b1; chr_addr = {3'b0, ss[66:65], ss_addr}; chr_data = ss_data;
        end else begin
            chr_we = chr_ppu_we; chr_addr = {3'b0, ppu_addr[12:0]}; chr_data = ppu_wdata;
        end
    end


    logic [3:0] rsel;
    logic [4:0] io_idx;
    always_ff @(posedge clk) if (start) begin rsel <= region_sel; io_idx <= mem_addr[6:2]; end

    logic [31:0] fw_q;
    wv_fw_ram #(.INIT("../target/pocket/wv_fw")) fw (
        .clk(clk), .en(start && region_sel == 4'h0), .addr(mem_addr[14:2]),
        .we(wr && region_sel == 4'h0 ? mem_wstrb : 4'h0), .d(mem_wdata), .q(fw_q));

    // byte memories, read a word at a time (the CPU's addresses are word aligned): four lanes each
    logic [31:0] prg_q, tbl_q, nt_q;
    wire nt_ppu_we = ppu_ce && nt_write && vram_ce;      // nametables: the PPU's writes, at {CIRAM A10, address},
    wire nt_we = nt_ppu_we || ss_nt;                     // and what a save-state load puts back
    wire [10:0] nt_waddr = ss_nt ? ss_addr : {vram_a10, ppu_addr[9:0]};
    wire [7:0] nt_wdata = ss_nt ? ss_data : ppu_wdata;
    wire cpu_prg_we = !downloading && wr && region_sel == 4'h1 && mem_addr[17:16] == 2'b00 && mem_addr[15:14] != 2'b11 &&
                      ((mt_win && mem_addr[15:0] >= 16'h5B00) ||    // Metroid's scratch only: the ROM windows below stay as loaded
                       (game == 2'd0 && copy_wr));                   // 3.0: a package's code, windows and scratch
    // the bank 7 table: 32 bytes, in logic (a block RAM each would be 4 of the chip's few left)
    logic [7:0] tbl_mem [0:31];
    logic [2:0] tbl_ra;
    always_ff @(posedge clk) begin
        if (tbl_we) tbl_mem[ld_tbl[4:0]] <= ld_data;
        if (start) tbl_ra <= mem_addr[4:2];
    end
    assign tbl_q = {tbl_mem[{tbl_ra, 2'd3}], tbl_mem[{tbl_ra, 2'd2}], tbl_mem[{tbl_ra, 2'd1}], tbl_mem[{tbl_ra, 2'd0}]};
    genvar ln;
    generate for (ln = 0; ln < 4; ln++) begin : lane
        wv_ram #(.DW(8), .AW(14), .DEPTH(12288)) prg (
            .wclk(clk), .we(cpu_prg_we ? mem_wstrb[ln] : prg_ld_we && prg_ld_addr[1:0] == ln),
            .waddr(cpu_prg_we ? mem_addr[15:2] : prg_ld_addr[15:2]),
            .d(cpu_prg_we ? mem_wdata[8*ln +: 8] : ld_data),
            .rclk(clk), .re(start), .raddr(mem_addr[15:2]), .q(prg_q[8*ln +: 8]));
        wv_ram #(.DW(8), .AW(9), .DEPTH(512)) nt (
            .wclk(clk), .we(nt_we && nt_waddr[1:0] == ln), .waddr(nt_waddr[10:2]), .d(nt_wdata),
            .rclk(clk), .re(start), .raddr(mem_addr[10:2]), .q(nt_q[8*ln +: 8]));
    end endgenerate

    // ---- what the game does: RAM bytes, scroll writes, mirroring, palette, CHR bank ----
    logic [7:0] r14, r1c, r1d, r1e, r1f, r402, r403, r404, r405, rf1, rfc, rfd;
    logic [7:0] s14, s1c, s1d, s1e, s1f, s402, s403, s404, s405, sf1, sfc, sfd;
    logic [31:0] snapcnt;
    logic bg_on;                            // $2001 bit 3 as last written
    logic bg_frame = 1'b0;                  // ... as it stood in the middle of the last picture (line 120)
    logic [1:0] mirroring = 2'd2;           // 0/1 one screen, 2 vertical, 3 horizontal
    logic [31:0] frame;
    logic [8:0] line_prev;
    logic [3:0] fetched_bank;
    logic [31:0] loadcnt = 32'd0;            // save-state loads finished
    logic [15:0] nt_since_area = 16'd0;      // nametable writes since the game last wrote the area byte ($14)
    logic loading_prev = 1'b0;
    // A load puts the mapper and PPU registers back without any CPU write or PPU fetch, so the wide view would
    // keep the old area's CHR bank (and mirroring, background on) until the game draws again: the map showed
    // the old area's tiles for a moment. These come from the load itself and go live when it ends.
    logic ss_bgpatt = 1'b0, ss_c4 = 1'b0;
    logic [4:0] ss_b0 = 5'd0, ss_b1 = 5'd0;
    logic [1:0] ss_mir = 2'd2;
    wire [4:0] ss_chrsel = ss_c4 ? (ss_bgpatt ? ss_b1 : ss_b0) : {ss_b0[4:1], ss_bgpatt};
    // CHR ROM banks shown: 8-23 (Blaster Master), or a package's 16 from chr_base (3.0)
    wire [5:0] chr_lo = pkg_on ? {1'b0, chr_base} : 6'd8;
    wire [5:0] chr_hi = chr_lo + 6'd16;
    wire ss_chr_ok = {1'b0, ss_chrsel} >= chr_lo && {1'b0, ss_chrsel} < chr_hi;
    wire [3:0] ss_chr_idx = ss_chrsel[3:0] - chr_lo[3:0];
    wire load_end = loading_prev && !ss_loading;
    wire cpu_wr = cpu_ce && mw_int;
    wire ppu_reg = addr[15:13] == 3'b001;
    // RAM bytes: the CPU's writes, and what a save-state load puts back
    wire ram_we = (cpu_wr && addr[15:11] == 5'b00000) || ss_ram;
    wire [10:0] ram_a = ss_ram ? ss_addr : addr[10:0];
    wire [7:0] ram_d = ss_ram ? ss_data : dbus;
    // The 12 captured addresses: Blaster Master's or Metroid's (2.0.0), or in package mode the package's (3.0).
    // Slot 0 is the area byte, slots 1-4 the camera (x lo, x hi, y lo, y hi), 5-8 the player, 9-11 scroll.
    wire [10:0] ca0  = pkg_on ? cap_a[0]  : (mt ? 11'h074 : 11'h014);
    wire [10:0] ca1  = pkg_on ? cap_a[1]  : (mt ? 11'h049 : 11'h01C);
    wire [10:0] ca2  = pkg_on ? cap_a[2]  : (mt ? 11'h04F : 11'h01D);
    wire [10:0] ca3  = pkg_on ? cap_a[3]  : (mt ? 11'h050 : 11'h01E);
    wire [10:0] ca4  = pkg_on ? cap_a[4]  : (mt ? 11'h0FF : 11'h01F);
    wire [10:0] ca5  = pkg_on ? cap_a[5]  : 11'h402;
    wire [10:0] ca6  = pkg_on ? cap_a[6]  : 11'h403;
    wire [10:0] ca7  = pkg_on ? cap_a[7]  : 11'h404;
    wire [10:0] ca8  = pkg_on ? cap_a[8]  : 11'h405;
    wire [10:0] ca9  = pkg_on ? cap_a[9]  : 11'h0F1;
    wire [10:0] ca10 = pkg_on ? cap_a[10] : 11'h0FC;
    wire [10:0] ca11 = pkg_on ? cap_a[11] : 11'h0FD;
    always_ff @(posedge clk) begin
        if (ram_we) begin
            // Metroid: $74 area, $49 scroll direction, $4F room row, $50 room column, $FF PPUCTRL copy
            if (ram_a == ca0)  r14 <= ram_d;
            if (ram_a == ca1)  r1c <= ram_d;
            if (ram_a == ca2)  r1d <= ram_d;
            if (ram_a == ca3)  r1e <= ram_d;
            if (ram_a == ca4)  r1f <= ram_d;
            if (ram_a == ca5)  r402 <= ram_d;
            if (ram_a == ca6)  r403 <= ram_d;
            if (ram_a == ca7)  r404 <= ram_d;
            if (ram_a == ca8)  r405 <= ram_d;
            if (ram_a == ca9)  rf1 <= ram_d;
            if (ram_a == ca10) rfc <= ram_d;
            if (ram_a == ca11) rfd <= ram_d;
        end
        // candidate: the map program sets a captured byte itself (write 31: {slot[11:8], value[7:0]}), from the
        // NES RAM in SDRAM, so a save-state load that came before package mode doesn't leave stale values
        if (capset_we)
            case (mem_wdata[11:8])
                4'd0: r14 <= mem_wdata[7:0];  4'd1: r1c <= mem_wdata[7:0];  4'd2: r1d <= mem_wdata[7:0];
                4'd3: r1e <= mem_wdata[7:0];  4'd4: r1f <= mem_wdata[7:0];  4'd5: r402 <= mem_wdata[7:0];
                4'd6: r403 <= mem_wdata[7:0]; 4'd7: r404 <= mem_wdata[7:0]; 4'd8: r405 <= mem_wdata[7:0];
                4'd9: rf1 <= mem_wdata[7:0];  4'd10: rfc <= mem_wdata[7:0]; 4'd11: rfd <= mem_wdata[7:0];
                default: ;
            endcase
        if (cpu_wr && addr == (pkg_on ? {5'd0, cap_a[0]} : 16'h0014))
            nt_since_area <= 16'd0;
        else if (nt_ppu_we && nt_since_area != 16'hFFFF)
            nt_since_area <= nt_since_area + 1'd1;
        loading_prev <= ss_loading;
        if (loading_prev && !ss_loading)
            loadcnt <= loadcnt + 1'd1;
    end
    always_ff @(posedge clk) begin
        if (reset || downloading) begin                // a new ROM: nothing from the last game's frames
            snapcnt <= 0;
            bg_on <= 1'b0;
        end else if (ss_ppu1) begin
            bg_on <= ss[31];
        end else if (cpu_wr) begin
            if (ppu_reg && addr[2:0] == 3'd1)
                bg_on <= dbus[3];
            if (ppu_reg && addr[2:0] == 3'd5) begin
                {s14, s1c, s1d, s1e, s1f, s402, s403, s404, s405, sf1, sfc, sfd} <=
                    {r14, r1c, r1d, r1e, r1f, r402, r403, r404, r405, rf1, rfc, rfd};
                snapcnt <= snapcnt + 1'd1;
            end
        end
        // mirroring from where the mapper sent this nametable address: $2400/$2800 tell vertical from
        // horizontal; $2000/$2C00 going to the other half than their own A10 means one-screen
        if (vram_ce) begin
            if (ppu_addr[10] != ppu_addr[11])
                mirroring <= vram_a10 == ppu_addr[10] ? 2'd2 : 2'd3;
            else if (vram_a10 != ppu_addr[10])
                mirroring <= {1'b0, vram_a10};
        end
        if (pal_we)
            col[pal_a * 6 +: 6] <= pal_d;
        if (ss_pal) begin
            col[{2'd0, ss_palj} * 6 +: 6] <= ss[30:25];
            col[{2'd1, ss_palj} * 6 +: 6] <= ss[36:31];
            col[{2'd2, ss_palj} * 6 +: 6] <= ss[42:37];
            col[{2'd3, ss_palj} * 6 +: 6] <= ss[48:43];
        end
        if (mt || (pkg_on && chr_ram)) begin
            if (bgchr_we != 2'b00) fetched_bank <= {3'd0, chr_sel[0]};    // Metroid: 8 KB CHR RAM, banks 0-1
        end else if (bgchr_we != 2'b00 && {1'b0, chr_sel} >= chr_lo && {1'b0, chr_sel} < chr_hi)
            fetched_bank <= chr_sel[3:0] - chr_lo[3:0];
        if (ss_ppu1) ss_bgpatt <= ss[27];
        if (ss_map1) {ss_b1, ss_b0, ss_c4, ss_mir} <= ss[63:51];
        if (load_end) begin
            mirroring <= ss_mir;
            if (mt || (pkg_on && chr_ram)) fetched_bank <= {3'd0, ss_bgpatt};
            else if (ss_chr_ok) fetched_bank <= ss_chr_idx;
        end
        line_prev <= scanline;
        if (scanline == 9'd120 && line_prev != 9'd120)
            bg_frame <= bg_on;
        if (scanline == 9'd241 && line_prev != 9'd241)
            frame <= frame + 1'd1;
    end
    wire [8:0] line_now = scanline == 9'h1FF ? 9'd261 : scanline;

    // ---- black screen during a save or load ----
    // Black from the start of a save or load until it is done. After a load, black until the picture has
    // settled: the map program starts over from the loaded state and says, a frame at a time, whether the
    // wide view shows. Black ends once the view has shown for 3 frames (one-colour frames don't count), or once
    // the map program has said "no wide view here" for 6 frames in a row (a title screen, a menu), so a load
    // never shows the small picture before the wide view and never sits black for long where there is no
    // wide view. Another game (no map program): 4 frames. At most 60 frames (Metroid: 120, as its first load
    // after a start can wait on the map program's area table, about 70 frames).
    logic p_show, p_new, p_solid;                   // the map program's latest word (registers, below)
    logic busy_prev = 1'b0, was_load = 1'b0, hold = 1'b0;
    logic [6:0] post_frames = 7'd0;
    logic [1:0] map_frames = 2'd0;
    logic [2:0] off_frames = 3'd0;
    wire nes_frame = scanline == 9'd241 && line_prev != 9'd241;
    wire [6:0] hold_max = (mt || pkg_on) ? 7'd120 : 7'd60;
    always_ff @(posedge clk) begin
        busy_prev <= ss_busy;
        if (ss_busy && !busy_prev) begin
            was_load <= 1'b0;
            hold <= 1'b0;
        end
        if (ss_busy && ss_loading) was_load <= 1'b1;
        if (!ss_busy && busy_prev && was_load) begin
            hold <= 1'b1;
            post_frames <= 7'd0;
            map_frames <= 2'd0;
            off_frames <= 3'd0;
        end else if (hold) begin
            if (nes_frame && post_frames != 7'd127) post_frames <= post_frames + 1'd1;
            if (frame_start && p_new) begin             // the map program's word for this frame
                if (p_show && !p_solid && map_frames != 2'd3) map_frames <= map_frames + 1'd1;
                if (p_show) off_frames <= 3'd0;
                else if (off_frames != 3'd7) off_frames <= off_frames + 1'd1;
            end
            if (post_frames >= hold_max || map_frames == 2'd3 || off_frames >= 3'd6 ||
                (game == 2'd0 && !pkg_on && post_frames >= 7'd4))
                hold <= 1'b0;
        end
        if (reset) hold <= 1'b0;
    end
    assign blank = ss_busy || hold;

    // ---- registers ----
    logic signed [15:0] p_vx, p_vy, p_cx, p_cy;
    logic [63:0] p_region;
    // Where the NES picture sits in the view, worked out here at every frame start from the game's camera
    // as of this frame's scroll write (the snapshot) and the view position in use, so the sprites always
    // line up with the map. The map program sends a new view when it can (some frames it finishes too late
    // for the frame start); with a late or missing one the view stays a frame longer, but the sprites
    // still land on the right spot of the map instead of using the last frame's camera.
    wire signed [15:0] vx_next = p_new ? p_vx : vx;
    wire signed [15:0] vy_next = p_new ? p_vy : vy;
    // Blaster Master: ($1C | $1D << 8) & 0x7FFF, in pixels.
    // Metroid (fw/mt_core.c mt_cam): rooms are 256 x 240; scrolling across ($49 bit 1), the room column $50 and
    // the scroll $FD, less a room going left in mid-scroll; scrolling up and down, the row $4F * 240 plus $FC, less a room
    // going up in mid-scroll. All of it around the 2048-pixel world.
    wire [7:0] mt_dir = s1c, mt_row = s1d, mt_col = s1e;
    wire [7:0] mt_colx = mt_col - {7'd0, mt_dir == 8'd3 && sfd != 8'd0};
    wire [7:0] mt_rowy = mt_row - {7'd0, !mt_dir[1] && mt_dir == 8'd1 && sfc != 8'd0};
    wire [10:0] mt_cx = {mt_dir[1] ? mt_colx[2:0] : mt_col[2:0], sfd};
    wire [10:0] mt_cy = {mt_rowy[2:0], 8'd0} - {mt_rowy[6:0], 4'd0} + {3'd0, sfc};
    // 3.0, a package: x = ({slot 2, slot 1} >> xsh), y = ({slot 4, slot 3} >> ysh) or slot 4 * 240 + slot 3,
    // or the program's own camera (IO_CX, IO_CY: it can be a frame late, so sprites may wiggle)
    wire [15:0] pk_x16 = {s1d, s1c} >> cam_xsh;
    wire [15:0] pk_y16 = {s1f, s1e} >> cam_ysh;
    wire [15:0] pk_yr  = {s1f, 8'd0} - {4'd0, s1f, 4'd0} + {8'd0, s1e};
    wire [10:0] pk_px = cam_fw ? p_cx[10:0] : pk_x16[10:0];
    wire [10:0] pk_py = cam_fw ? p_cy[10:0] : cam_rows ? pk_yr[10:0] : pk_y16[10:0];
    wire [10:0] cam_px = pkg_on ? pk_px : mt ? mt_cx : {s1d[6:0], s1c[7:4]};
    wire [10:0] cam_py = pkg_on ? pk_py : mt ? mt_cy : {s1f[6:0], s1e[7:4]};
    wire [10:0] dcx = cam_px - vx_next[10:0];         // around the 2048-pixel world
    wire [10:0] dcy = cam_py - vy_next[10:0];
    always_ff @(posedge clk) begin
        if (wr && region_sel == 4'h3)
            case (mem_addr[6:2])
                5'd16: p_vx <= mem_wdata[15:0];
                5'd17: p_vy <= mem_wdata[15:0];
                5'd18: p_cx <= mem_wdata[15:0];
                5'd19: p_cy <= mem_wdata[15:0];
                5'd20: p_region[31:0] <= mem_wdata;
                5'd21: p_region[63:32] <= mem_wdata;
                default: ;
            endcase
        if (frame_start) begin
            p_new <= 1'b0;
            chr_bank <= fetched_bank;
            if (p_new) begin
                show_map <= p_show;
                solid <= p_solid;
                vx <= p_vx; vy <= p_vy; region <= p_region;
            end
            cx <= {{5{dcx[10]}}, dcx};
            cy <= {{5{dcy[10]}}, dcy};
        end
        if (load_end && (mt || (pkg_on && chr_ram)))  // a load: the loaded bank, from this frame on
            chr_bank <= {3'd0, ss_bgpatt};
        else if (load_end && ss_chr_ok)
            chr_bank <= ss_chr_idx;
        if (wr && region_sel == 4'h3 && mem_addr[6:2] == 5'd22) begin
            p_show <= mem_wdata[0];
            p_solid <= mem_wdata[1];
            p_new <= 1'b1;
        end
        if (!rom_ok || cpu_rst[3] || load_end) begin   // a load: no view from before it, only what the
            show_map <= 1'b0;                           // map program says from the loaded state
            solid <= 1'b0;
            p_new <= 1'b0;
        end
    end

    // ---- candidate (start order): hold a game without a built-in profile from the end of its download until the map
    // program says its package runs (after setting the captures, CHR mode and the copies) or that there is none
    // (PKG_CTL bit 3), so the game's first writes (an area byte, its CHR RAM) are seen. Bounded: HOLD_MAX clocks
    // (5 s at 21.47 MHz) from the end of the download, should the Pocket or the program never answer. Never for
    // Blaster Master or Metroid (game 1, 2: known before the NES leaves reset). Timed in clocks, not NES frames: the
    // NES is paused meanwhile.
    localparam [26:0] HOLD_MAX = 27'd107_350_000;
    logic pkh_armed = 1'b0, pkh_rel = 1'b0, pkh_dl = 1'b0;
    logic [26:0] pkh_t = 27'd0;
    wire fw_release = wr && region_sel == 4'h3 && mem_addr[6:2] == 5'd23 && mem_wdata[3];
    always_ff @(posedge clk) begin
        pkh_dl <= downloading;
        if (reset || downloading) begin
            pkh_armed <= 1'b0; pkh_rel <= 1'b0; pkh_t <= 27'd0;
        end else begin
            if (pkh_dl) pkh_armed <= 1'b1;               // the download just ended
            if (pkh_armed && !pkh_rel) begin
                if (game != 2'd0 || fw_release || pkh_t == HOLD_MAX) pkh_rel <= 1'b1;
                else pkh_t <= pkh_t + 1'd1;
            end
        end
    end
    assign pk_hold = pkh_armed && !pkh_rel && game == 2'd0;

    // ---- 3.0: package control, DMA and the watchdog ----
    // Writes: 23 control (bit 0 copy writable, bit 1 package mode, bit 3 let a held game go (candidate)); 24 capture address
    // ({slot[15:12], address[10:0]}); 25 camera (xsh[2:0], ysh[6:4], rows[8], program camera[9]); 26 CHR (base[4:0],
    // CHR RAM[8]); 27 HUD box (x[15:0], y[31:16]); 28 DMA source (SDRAM byte address); 29 start the DMA;
    // 30 flags (bit 0 no room grid). Only game 0 (no built-in profile) can turn package mode on.
    logic [7:0] wd_frames = 8'd0;
    always_ff @(posedge clk) begin
        dm_done_s <= {dm_done_s[0], dm_done};
        wd_trip <= 1'b0;
        if (wr && region_sel == 4'h3)
            case (mem_addr[6:2])
                5'd23: begin
                    copy_wr <= mem_wdata[0] && game == 2'd0 && !pkg_fault;
                    pkg_on <= mem_wdata[1] && game == 2'd0 && !pkg_fault;
                end
                5'd24: cap_a[mem_wdata[15:12] < 4'd12 ? mem_wdata[15:12] : 4'd0] <= mem_wdata[10:0];
                5'd25: begin cam_xsh <= mem_wdata[2:0]; cam_ysh <= mem_wdata[6:4]; cam_rows <= mem_wdata[8]; cam_fw <= mem_wdata[9]; end
                5'd26: begin chr_base <= mem_wdata[4:0]; chr_ram <= mem_wdata[8]; end
                5'd27: begin pkg_hx <= mem_wdata[15:0]; pkg_hy <= mem_wdata[31:16]; end
                5'd28: dm_addr <= mem_wdata[24:3];
                5'd29: if (!dm_busy) dm_req <= ~dm_req;
                5'd30: pkg_no_rooms <= mem_wdata[0];
                default: ;
            endcase
        // the watchdog: a package that stops committing frames for 180 NES frames is switched off
        if (wr && region_sel == 4'h3 && mem_addr[6:2] == 5'd22)
            wd_frames <= 8'd0;
        else if (pkg_on && nes_frame) begin
            if (wd_frames == 8'd179) begin
                wd_trip <= 1'b1;
                pkg_fault <= 1'b1;
                pkg_on <= 1'b0;
                copy_wr <= 1'b0;
                wd_frames <= 8'd0;
            end else
                wd_frames <= wd_frames + 1'd1;
        end
        if (reset || downloading || game != 2'd0) begin   // a new ROM, or a built-in game: no package
            copy_wr <= 1'b0;
            pkg_on <= 1'b0;
            pkg_no_rooms <= 1'b0;
            cam_fw <= 1'b0;
            cam_rows <= 1'b0;
            chr_ram <= 1'b0;
            wd_frames <= 8'd0;
        end
        if (reset || downloading)
            pkg_fault <= 1'b0;
    end

    logic [31:0] io_q;
    always_comb
        case (io_idx)
            5'd0: io_q = snapcnt;
            5'd1: io_q = {24'd0, s14};
            5'd2: io_q = {16'd0, s1d, s1c};
            5'd3: io_q = {16'd0, s1f, s1e};
            5'd4: io_q = {16'd0, s403, s402};
            5'd5: io_q = {16'd0, s405, s404};
            5'd6: io_q = {8'd0, sf1, sfc, sfd};
            5'd7: io_q = {27'd0, docked, rom_ok, bg_frame, mirroring};
            5'd8: io_q = frame;
            5'd9: io_q = {23'd0, line_now};
            5'd10: io_q = loadcnt;
            5'd11: io_q = {16'd0, nt_since_area};
            5'd12: io_q = {30'd0, game};
            // 3.0
            5'd13: io_q = fp_all;                                   // device fingerprint of the whole PRG
            5'd14: io_q = {h_f7, h_f6, h_chr, h_prg};               // iNES header bytes 7, 6, 5, 4
            5'd15: io_q = {10'd0, fp_n};                            // PRG bytes in the fingerprint
            5'd24: io_q = {21'd0, ss_busy, 1'b1, pk_hold, pk_fresh, 1'b1, slots_done, pkg_fault, pkg_on, copy_wr, dm_busy, 1'b1};   // candidate: bit 8 the game is held, bit 9 this core holds games   // bit 0: this core has packages; bit 6: it reports slot 13 per load (bit 7)
            5'd16: io_q = {15'd0, pk_size};                         // candidate: slot 13's size in this load
            5'd17: io_q = {15'd0, pk_count};                        // candidate: its bytes written so far
            5'd25: io_q = dm_rdata[31:0];
            5'd26: io_q = dm_rdata[63:32];
            default: io_q = 32'd0;
        endcase

    // PRG reads: banks 0-2 at 0x1000_0000, the table at 0x1002_0000
    logic tbl_sel;
    always_ff @(posedge clk) if (start) tbl_sel <= mem_addr[17];
    always_comb
        case (rsel)
            4'h0: mem_rdata = fw_q;
            4'h1: mem_rdata = tbl_sel ? tbl_q : prg_q;
            4'h2: mem_rdata = nt_q;
            4'h3: mem_rdata = io_q;
            default: mem_rdata = 32'd0;
        endcase

    // tile map writes
    always_ff @(posedge clk) begin
        tm_we <= wr && region_sel == 4'h4;
        tm_addr <= mem_addr[17:2];
        tm_data <= mem_wdata[9:0];
    end
endmodule
