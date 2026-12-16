// wv_comp: draws Blaster Master's wide map view at the beam.
// Same picture as port/fullmap.c's fm_render: the area's tile map (background), then the NES screen's
// sprite pixels where the screen sits in the world, then the HUD's sprite pixels pinned bottom left.
// Per-frame registers come from a small soft CPU (camera, rooms, NES screen and HUD offsets, palette).
// clk runs at twice the pixel rate: ce is high every other clock and moves one pixel through the
// pipeline; the clock between lets the NES frame buffer, a single block RAM, be read twice per pixel
// (sprite layer, HUD layer). Every memory is a simple-dual-port M10K block RAM (wv_ram, altsyncram on Quartus).
// Output: rgb is valid on the clock after a ce edge whose out_valid is high.
module wv_ram #(parameter DW = 8, AW = 8, DEPTH = 256) (
    input  logic          wclk, we,
    input  logic [AW-1:0] waddr,
    input  logic [DW-1:0] d,
    input  logic          rclk, re,
    input  logic [AW-1:0] raddr,
    output logic [DW-1:0] q
);
    // the read address is registered (on rclk, when re); q follows it, as in an M10K with an unregistered output
`ifdef VERILATOR
    logic [DW-1:0] mem [0:DEPTH-1];
    logic [AW-1:0] ra;
    always_ff @(posedge wclk)
        if (we) mem[waddr] <= d;
    always_ff @(posedge rclk)
        if (re) ra <= raddr;
    assign q = mem[ra];
`else
    // Quartus: an M10K block placed directly, so nothing depends on RAM inference
    altsyncram #(
        .operation_mode("DUAL_PORT"),
        .width_a(DW), .widthad_a(AW), .numwords_a(DEPTH),
        .width_b(DW), .widthad_b(AW), .numwords_b(DEPTH),
        .address_reg_b("CLOCK1"),
        .outdata_reg_b("UNREGISTERED"),
        .clock_enable_input_a("BYPASS"),
        .clock_enable_input_b("NORMAL"),
        .clock_enable_output_b("BYPASS"),
        .outdata_aclr_b("NONE"),
        .address_aclr_b("NONE"),
        .read_during_write_mode_mixed_ports("DONT_CARE"),
        .ram_block_type("M10K"),
        .power_up_uninitialized("FALSE"),
        .width_byteena_a(1),
        .intended_device_family("Cyclone V"),
        .lpm_type("altsyncram")
    ) ram (
        .clock0(wclk), .wren_a(we), .address_a(waddr), .data_a(d),
        .clock1(rclk), .clocken1(re), .address_b(raddr), .q_b(q)
    );
`endif
endmodule

module wv_comp (
    input  logic        clk,                // 2x pixel clock (reads)
    input  logic        ce,                 // pixel strobe: high every other clk, strictly alternating
    input  logic        wclk,               // bus clock: tile map, CHR and palette writes
    input  logic        fb_clk,             // NES pixel clock: NES frame writes
    // per-frame registers (latched by the caller between frames)
    input  logic signed [15:0] vx, vy,      // world position of the view's top-left pixel
    input  logic signed [15:0] cx, cy,      // the NES screen's top-left in view pixels
    input  logic signed [15:0] hx, hy,      // the HUD copy's offset in view pixels
    input  logic        hud_on,
    input  logic        show_all,           // the NES picture as it is: every pixel of the NES layer shows
    input  logic [3:0]  chr_bank,           // which 4 KB CHR bank the tile map uses (of 16)
    input  logic [63:0] region,             // rooms drawn (8x8 bit grid, row-major)
    input  logic        no_rooms,           // Metroid: no room grid, the whole tile map shows
    input  logic        solid,              // the map in one color, the background color (Metroid's short blanks)
    input  logic [95:0] col,                // 4 palettes x 4 colors, NES color numbers (6 bits each, entry 0 lowest)
    // memory write ports
    input  logic        tm_we,  input logic [15:0] tm_addr, input logic [9:0] tm_data,  // {pal, tile}
    input  logic        chr_we, input logic [15:0] chr_addr, input logic [7:0] chr_data,  // {bank, tile, plane, row}
    input  logic        fb_we,  input logic [15:0] fb_addr,  input logic [7:0] fb_data, // {tag, color}, addr {y, x}
    input  logic        pal_we, input logic [5:0] pal_addr,  input logic [23:0] pal_data, // NES palette
    // pixel stream (sampled on ce)
    input  logic        in_valid,
    input  logic [10:0] px, py,             // view pixel
    output logic        out_valid,
    output logic [23:0] rgb
);
    // ---- stage 0 (combinational): world position, room test, NES screen and HUD positions ----
    logic signed [15:0] wx, wy, rwx, rwy, sx, sy, ux, uy;
    logic signed [7:0]  rx, ry;
    logic room_ok, spr_in, hud_in;
    always_comb begin
        wx = vx + $signed({5'b0, px});
        wy = vy + $signed({5'b0, py});
        rwx = wx - 16'sd32;
        rwy = wy - 16'sd32;
        rx = rwx[15:8];                       // floor((w - 32) / 256), arithmetic
        ry = rwy[15:8];
        room_ok = no_rooms || (rx >= 0 && rx < 8 && ry >= 0 && ry < 8 && region[{ry[2:0], rx[2:0]}]);
        sx = $signed({5'b0, px}) - cx;
        sy = $signed({5'b0, py}) - cy;
        ux = $signed({5'b0, px}) - hx;
        uy = $signed({5'b0, py}) - hy;
        spr_in = sx >= 0 && sx < 256 && sy >= 0 && sy < 240;
        hud_in = hud_on && ux >= 0 && ux < 256 && uy >= 0 && uy < 240;
    end

    // ---- memories ----
    logic [9:0]  tm_q;
    logic [7:0]  fb_q, lo_q, hi_q;
    logic [23:0] pal_q;
    logic [15:0] fh_addr1;
    logic [5:0]  ci3;
    logic [2:0]  fy1;
    wv_ram #(.DW(10), .AW(16), .DEPTH(65536)) tmap (
        .wclk(wclk), .we(tm_we), .waddr(tm_addr), .d(tm_data),
        .rclk(clk), .re(ce), .raddr({wy[10:3], wx[10:3]}), .q(tm_q));
    // one read port, used twice per pixel: the sprite layer on the ce clock, the HUD layer on the next
    wv_ram #(.DW(8), .AW(16), .DEPTH(61440)) fbuf (
        .wclk(fb_clk), .we(fb_we), .waddr(fb_addr), .d(fb_data),
        .rclk(clk), .re(1'b1), .raddr(ce ? {sy[7:0], sx[7:0]} : fh_addr1), .q(fb_q));
    wv_ram #(.DW(8), .AW(15), .DEPTH(32768)) chr_lo (
        .wclk(wclk), .we(chr_we && !chr_addr[3]), .waddr({chr_addr[15:4], chr_addr[2:0]}), .d(chr_data),
        .rclk(clk), .re(ce), .raddr({chr_bank, tm_q[7:0], fy1}), .q(lo_q));
    wv_ram #(.DW(8), .AW(15), .DEPTH(32768)) chr_hi (
        .wclk(wclk), .we(chr_we && chr_addr[3]), .waddr({chr_addr[15:4], chr_addr[2:0]}), .d(chr_data),
        .rclk(clk), .re(ce), .raddr({chr_bank, tm_q[7:0], fy1}), .q(hi_q));
    wv_ram #(.DW(24), .AW(6), .DEPTH(64)) nespal (
        .wclk(wclk), .we(pal_we), .waddr(pal_addr), .d(pal_data),
        .rclk(clk), .re(ce), .raddr(ci3), .q(pal_q));

    // ---- stage 1: tile map read and the sprite-layer read are under way ----
    logic        v1, room1, spr1, hud1;
    logic [2:0]  fx1;
    logic [7:0]  fs_hold;
    always_ff @(posedge clk) begin
        if (ce) begin
            v1 <= in_valid; room1 <= room_ok; spr1 <= spr_in; hud1 <= hud_in;
            fx1 <= wx[2:0]; fy1 <= wy[2:0];
            fh_addr1 <= {uy[7:0], ux[7:0]};
        end else
            fs_hold <= fb_q;                  // the sprite-layer read; the HUD read starts now
    end

    // ---- stage 2: CHR reads under way; both NES frame reads are in ----
    logic        v2, room2;
    logic [2:0]  fx2;
    logic [1:0]  pal2;
    logic        sprhit2, hudhit2;
    logic [5:0]  sc2, hc2;
    always_ff @(posedge clk)
        if (ce) begin
            v2 <= v1; room2 <= room1; fx2 <= fx1; pal2 <= tm_q[9:8];
            sprhit2 <= spr1 && (show_all || fs_hold[7:6] == 2'd1); sc2 <= fs_hold[5:0];
            hudhit2 <= hud1 && fb_q[7:6] == 2'd2;    hc2 <= fb_q[5:0];
        end

    // ---- stage 3: color number, then which layer shows ----
    logic        v3, black3;
    logic [1:0]  c2;
    always_comb c2 = {hi_q[3'd7 - fx2], lo_q[3'd7 - fx2]};
    always_ff @(posedge clk)
        if (ce) begin
            v3 <= v2;
            if (hudhit2)       begin ci3 <= hc2; black3 <= 1'b0; end
            else if (sprhit2)  begin ci3 <= sc2; black3 <= 1'b0; end
            else if (room2)    begin ci3 <= c2 == 2'd0 || solid ? col[5:0] : col[{pal2, c2} * 6 +: 6]; black3 <= 1'b0; end
            else               begin ci3 <= 6'd0; black3 <= 1'b1; end
        end

    // ---- stage 4: NES palette read ----
    logic black4;
    always_ff @(posedge clk)
        if (ce) begin
            out_valid <= v3;
            black4 <= black3;
        end
    assign rgb = black4 ? 24'd0 : pal_q;
endmodule
