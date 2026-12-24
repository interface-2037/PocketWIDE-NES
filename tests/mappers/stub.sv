// stand-in for the VHDL savestate register (bus_savestates.vhd): holds its default, ignores the bus
module eReg_SavestateV #(parameter [9:0] Adr = 0, parameter [63:0] def = 0) (
  input clk, input [63:0] BUS_Din, input [9:0] BUS_Adr, input BUS_wren, input BUS_rst,
  output [63:0] BUS_Dout, input [63:0] Din, output [63:0] Dout);
  assign BUS_Dout = 64'd0; assign Dout = def;
endmodule
