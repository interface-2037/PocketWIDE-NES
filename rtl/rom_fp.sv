// The ROM's fingerprints, taken from the loader's writes as the cartridge loads (moved out of nes_top in 3.0.1).
// The loader writes the 16 header bytes at 0-15 first, then PRG from 0 (a write to 0 starts over), then CHR from
// 0x200000.
//
// fp128 (bm_h): rotate-left-5-xor over the first 128 KB of PRG in order. It finds Blaster Master (USA,
// 0x0900E316) and Metroid (USA, 0xD3125CBF) exactly as in 2.0 and 3.0 betas 1-2: their resume files carry no
// trailer, so nothing about them changes.
//
// trail: what a game-0 resume file carries after its state (3.0.1). {"PW2", PRG size in 16 KB banks, CRC-32 of all
// the PRG followed by all the CHR ROM}. The beta 2 trailer was {"PWFP", fp128}, which covers only the first 128 KB: two ROMs with the same first
// 128 KB and different PRG after it took each other's resume. fp128 is also blind to equal changes 32 bytes apart.
// legacy_ok: the ROM's PRG is 128 KB or less, so fp128 covered all of it and a beta 2 file ({"PWFP", fp128}) may
// still resume once (the next snapshot writes the new trailer). A beta 2 file of a larger ROM is refused.
module rom_fp (
    input wire clk,
    input wire downloading,
    input wire loader_write,
    input wire [24:0] loader_addr,
    input wire [7:0] loader_write_data,
    input wire loader_done,
    input wire [63:0] loader_flags,
    output reg is_bm = 1'b0,
    output reg is_mt = 1'b0,
    output wire [31:0] fp128,
    output wire legacy_ok,
    output reg [63:0] trail = 64'd0
);
  reg [31:0] bm_h = 32'd0;
  reg [17:0] bm_n = 18'd0;
  reg [24:0] bm_last = 25'd0;
  reg bm_more = 1'b0;      // PRG past 128 KB
  always @(posedge clk) begin
    if (loader_write && loader_addr < 25'h20000) begin
      bm_last <= loader_addr;
      if (loader_addr == 25'd0) begin
        bm_h <= {24'd0, loader_write_data};
        bm_n <= 18'd1;
        bm_more <= 1'b0;
      end else if (loader_addr == bm_last + 1'd1) begin
        bm_h <= {bm_h[26:0], bm_h[31:27]} ^ {24'd0, loader_write_data};
        bm_n <= bm_n + 1'd1;
      end
    end
    if (loader_write && loader_addr >= 25'h20000 && loader_addr < 25'h200000) bm_more <= 1'b1;
    if (downloading) begin
      is_bm <= 1'b0;
      is_mt <= 1'b0;
    end else if (loader_done) begin
      is_bm <= bm_h == 32'h0900E316 && bm_n == 18'h20000 && !bm_more &&
               loader_flags[7:0] == 8'd1 && !loader_flags[15] && !loader_flags[25];
      is_mt <= bm_h == 32'hD3125CBF && bm_n == 18'h20000 && !bm_more &&
               loader_flags[7:0] == 8'd1 && loader_flags[15];
    end
  end
  assign fp128 = bm_h;
  assign legacy_ok = !bm_more;

  // CRC-32 (the zip and PNG one: reflected 0xEDB88320, start all ones, end inverted) of every PRG byte, in order
  function automatic [31:0] crc8(input [31:0] c, input [7:0] d);
    reg [31:0] x;
    x = c ^ {24'd0, d};
    for (int k = 0; k < 8; k++) x = x[0] ? (x >> 1) ^ 32'hEDB88320 : x >> 1;
    return x;
  endfunction
  reg [31:0] crc = 32'hFFFFFFFF;
  reg [21:0] prg_n = 22'd0;   // PRG bytes taken (2 MB at most)
  reg [24:0] crc_last = 25'd0;
  always @(posedge clk) begin
    if (loader_write && loader_addr < 25'h200000) begin
      crc_last <= loader_addr;
      if (loader_addr == 25'd0) begin
        crc <= crc8(32'hFFFFFFFF, loader_write_data);
        prg_n <= 22'd1;
      end else if (loader_addr == crc_last + 1'd1) begin
        crc <= crc8(crc, loader_write_data);
        prg_n <= prg_n + 1'd1;
      end
    end
    // then the CHR ROM, in order from 0x200000 (Phase 2: two ROMs with the same PRG and other graphics differ too)
    if (loader_write && loader_addr >= 25'h200000 && loader_addr < 25'h400000) begin
      crc_last <= loader_addr;
      if (loader_addr == 25'h200000 || loader_addr == crc_last + 1'd1) crc <= crc8(crc, loader_write_data);
    end
    if (downloading) trail <= 64'd0;
    else if (loader_done) trail <= {24'h505732, prg_n[21:14], ~crc};
  end
endmodule
