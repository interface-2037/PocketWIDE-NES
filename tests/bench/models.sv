// Simulation models of the Altera FIFOs (behavioral, both clocks, LSB first across widths)
module dcfifo_mixed_widths #(
    parameter intended_device_family = "Cyclone V", lpm_numwords = 4, lpm_showahead = "OFF",
    lpm_type = "dcfifo_mixed_widths", lpm_width = 32, lpm_widthu = 2, lpm_widthu_r = 2, lpm_width_r = 32,
    overflow_checking = "ON", rdsync_delaypipe = 5, underflow_checking = "ON", use_eab = "ON",
    wrsync_delaypipe = 5, write_aclr_synch = "OFF", clocks_are_synchronized = "FALSE"
) (
    input wire [lpm_width-1:0] data,
    input wire rdclk, rdreq, wrclk, wrreq,
    input wire aclr,
    output reg [lpm_width_r-1:0] q = 0,
    output wire rdempty, wrempty
);
  localparam BITS = lpm_numwords * lpm_width;
  reg mem [0:BITS-1];
  integer wptr = 0, rptr = 0;   // in bits, never wrapped (mod BITS when indexing)
  integer wptr_r1 = 0, wptr_r2 = 0, rptr_w1 = 0, rptr_w2 = 0;
  integer overflow = 0, underflow = 0;
  always @(posedge wrclk or posedge aclr) begin
    if (aclr) begin wptr <= 0; end
    else begin
      rptr_w1 <= rptr; rptr_w2 <= rptr_w1;
      if (wrreq) begin
        if (wptr + lpm_width - rptr > BITS) overflow <= overflow + 1;
        for (int b = 0; b < lpm_width; b++) mem[(wptr + b) % BITS] <= data[b];
        wptr <= wptr + lpm_width;
      end
    end
  end
  always @(posedge rdclk or posedge aclr) begin
    if (aclr) begin rptr <= 0; wptr_r1 <= 0; wptr_r2 <= 0; end
    else begin
      wptr_r1 <= wptr; wptr_r2 <= wptr_r1;
      if (rdreq) begin
        if (wptr_r2 - rptr < lpm_width_r) underflow <= underflow + 1;
        else begin
          for (int b = 0; b < lpm_width_r; b++) q[b] <= mem[(rptr + b) % BITS];
          rptr <= rptr + lpm_width_r;
        end
      end
    end
  end
  assign rdempty = (wptr_r2 - rptr) < lpm_width_r;
  assign wrempty = (wptr - rptr_w2) < lpm_width_r;
endmodule

module dcfifo #(
    parameter clocks_are_synchronized = "FALSE", intended_device_family = "Cyclone V", lpm_numwords = 4,
    lpm_showahead = "OFF", lpm_type = "dcfifo", lpm_width = 8, lpm_widthu = 2, overflow_checking = "OFF",
    rdsync_delaypipe = 5, underflow_checking = "OFF", use_eab = "OFF", wrsync_delaypipe = 5
) (
    input wire [lpm_width-1:0] data,
    input wire rdclk, rdreq, wrclk, wrreq,
    output wire [lpm_width-1:0] q,
    output wire rdempty
);
  dcfifo_mixed_widths #(.lpm_numwords(lpm_numwords*4), .lpm_width(lpm_width), .lpm_width_r(lpm_width)) f (
      .data(data), .rdclk(rdclk), .rdreq(rdreq), .wrclk(wrclk), .wrreq(wrreq), .aclr(1'b0), .q(q),
      .rdempty(rdempty), .wrempty());
endmodule

module synch_3 #(parameter WIDTH = 1) (
   input  wire [WIDTH-1:0] i,
   output reg  [WIDTH-1:0] o,
   input  wire             clk,
   output wire             rise,
   output wire             fall
);
reg [WIDTH-1:0] stage_1, stage_2, stage_3;
assign rise = (WIDTH == 1) ? (o & ~stage_3) : 1'b0;
assign fall = (WIDTH == 1) ? (~o & stage_3) : 1'b0;
always @(posedge clk) {stage_3, o, stage_2, stage_1} <= {o, stage_2, stage_1, i};
endmodule
