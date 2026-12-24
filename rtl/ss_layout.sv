// Which short save-state layout a cart's board fits (moved out of nes.v in 3.0.1). A board that fits none saves the
// full 1.3 MB state and doesn't resume. Every condition here only narrows: when the header can't settle the memory
// the core runs, the cart falls back to the full state, which keeps everything.
module ss_layout (
    input wire [63:0] mapper_flags,  // the game loader's (rtl/gameloader.sv)
    input wire ss_mt,                // Metroid: its own layout
    output wire ss_lite,
    output wire ss_short3
);
wire [7:0] ss_mapper = mapper_flags[7:0];
wire ss_lite_mapper = ss_mapper == 8'd0 || ss_mapper == 8'd1 || ss_mapper == 8'd3 || ss_mapper == 8'd4 ||
  ss_mapper == 8'd9 || ss_mapper == 8'd10 || ss_mapper == 8'd66;
// 3.0.1: and only when the header settles it: CHR ROM present and no CHR NVRAM (NES 2.0), no NES 2.0 mapper
// number past 255 (those are other boards with these low bits).
assign ss_lite = ss_lite_mapper && !mapper_flags[15] && mapper_flags[62] &&      // CHR is ROM
  mapper_flags[20:17] == 4'd0 &&
  (!mapper_flags[35] || (mapper_flags[29:26] <= 4'd9 && mapper_flags[34:31] <= 4'd9 && // NES 2.0: cart RAM <= 32 KB
                         mapper_flags[60:57] == 4'd0));
// 3.0: carts whose graphics are 8 KB of CHR RAM (iNES; the header can't say more) on mappers that keep no
// mapper RAM, with at most 8 KB of cart RAM (NES 2.0: one RAM of up to 8 KB), save Metroid's layout tagged as
// game 0: about 21 KB in place of 1.3 MB, short enough for a resume file. Metroid itself keeps ss_mt.
wire ss_short3_mapper = ss_mapper == 8'd0 || ss_mapper == 8'd1 || ss_mapper == 8'd2 || ss_mapper == 8'd4 ||
  ss_mapper == 8'd7 || ss_mapper == 8'd94 || ss_mapper == 8'd180;
// 3.0.1: only when the header settles that the core runs 8 KB of CHR RAM and at most 8 KB of cart RAM; otherwise
// the full state (no resume, nothing lost). iNES 1.0 can't describe more: the core then runs these mappers with 8 KB
// of cart RAM and 8 KB of CHR RAM (MMC1 banks RAM only on NES 2.0 SOROM/SXROM sizes; CHR is masked to its size),
// which is what this layout saves; a header whose byte 8 claims more PRG RAM keeps the full state. NES 2.0: CHR RAM
// of 8 KB or less and no CHR NVRAM, as well as the cart RAM sizes.
assign ss_short3 = ss_short3_mapper && mapper_flags[15] && !ss_mt && mapper_flags[24:17] == 8'd0 &&
  !mapper_flags[61] &&
  (!mapper_flags[35] || (mapper_flags[29:26] <= 4'd7 && mapper_flags[34:31] <= 4'd7 &&
                         (mapper_flags[29:26] == 4'd0 || mapper_flags[34:31] == 4'd0) &&
                         mapper_flags[56:53] <= 4'd7 && mapper_flags[60:57] == 4'd0));

endmodule
