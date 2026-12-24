-- Runs an NROM game on the core's own CPU (rtl/upstream/t65, the 6502 core the NES core uses) in GHDL, with a
-- register-level PPU model and a scripted controller, and writes the bench event trace (tests/bench/tb5.cpp
-- format, as text) of what the game itself does: every CPU write, every PPU VRAM write, one vertical-blank mark
-- per frame. Camera and map writes come only from the game's own code.
-- generics: ROM (hex file, one byte per line, the PRG), PADS (one decimal button byte per line per frame),
-- FRAMES, OUTF (trace text: "type line addr data a10" per event), PRGSIZE (bytes), MAPPER (0 NROM, 2 UxROM: a
-- write to $8000-$FFFF picks the 16 KB bank at $8000; the last bank stays at $C000)
library IEEE; use IEEE.std_logic_1164.all; use IEEE.numeric_std.all;
use std.textio.all;
use work.T65_Pack.all;

entity tb_t65 is
  generic (ROM : string := "prg.hex"; PADS : string := "pads.txt"; FRAMES : integer := 600; OUTF : string := "trace.txt";
           PRGSIZE : integer := 32768; MAPPER : integer := 0);
end entity;

architecture sim of tb_t65 is
  signal clk : std_logic := '0';
  signal res_n, nmi_n, en : std_logic := '0';
  signal rw : std_logic;
  signal a24 : std_logic_vector(23 downto 0);
  signal di, do : std_logic_vector(7 downto 0);
  signal ssdout : std_logic_vector(63 downto 0);
  type t_mem is array(natural range <>) of std_logic_vector(7 downto 0);
  signal prg : t_mem(0 to PRGSIZE - 1) := (others => x"EA");
  signal bank : integer range 0 to 15 := 0;
  signal ram : t_mem(0 to 2047) := (others => x"00");
  signal done : boolean := false;
  -- PPU model
  signal ctrl, mask : std_logic_vector(7 downto 0) := x"00";
  signal vaddr : unsigned(14 downto 0) := (others => '0');
  signal wtog : std_logic := '0';
  signal vblank : std_logic := '0';
  signal pads_now : std_logic_vector(7 downto 0) := x"00";
  signal shreg : std_logic_vector(7 downto 0) := x"00";
  signal strobe : std_logic := '0';
  signal fc : integer := 0;              -- CPU cycles in this frame
  signal frame : integer := 0;
  signal dma_left : integer := 0;
  file tf : text;
begin
  clk <= not clk after 5 ns when not done;
  en <= '1' when dma_left = 0 else '0';

  cpu : entity work.T65 port map (
    Mode => "00", BCD_en => '0', Res_n => res_n, Pwr_n => res_n, Enable => en, Clk => clk, Rdy => '1',
    Abort_n => '1', IRQ_n => '1', NMI_n => nmi_n, SO_n => '1', R_W_n => rw, Sync => open, EF => open, MF => open,
    XF => open, ML_n => open, VP_n => open, VDA => open, VPA => open, A => a24, DI => di, DO => do,
    Regs => open, DEBUG => open, NMI_ack => open, Instrnew => open,
    SaveStateBus_Din => (others => '0'), SaveStateBus_Adr => (others => '0'), SaveStateBus_wren => '0',
    SaveStateBus_rst => '0', SaveStateBus_load => '0', SaveStateBus_Dout => ssdout);

  -- reads
  process(a24, prg, ram, vblank, shreg, bank)
    variable a : integer;
  begin
    a := to_integer(unsigned(a24(15 downto 0)));
    if a < 16#2000# then di <= ram(a mod 2048);
    elsif a >= 16#C000# and MAPPER = 2 then di <= prg(PRGSIZE - 16#4000# + a - 16#C000#);
    elsif a >= 16#8000# and MAPPER = 2 then di <= prg((bank * 16#4000# + a - 16#8000#) mod PRGSIZE);
    elsif a >= 16#8000# then di <= prg((a - 16#8000#) mod PRGSIZE);
    elsif a mod 8 = 2 and a < 16#4000# then di <= vblank & "0000000";
    elsif a = 16#4016# then di <= "0100000" & shreg(7);
    else di <= x"00";
    end if;
  end process;

  process
    file rf : text;
    file pf : text;
    variable l, ol : line;
    variable v, k : integer;
    variable a : integer;
    variable line_no : integer;
    variable ok : boolean;
    variable pad : integer;
    procedure ev(t, ln, ad, d, a10 : integer) is
    begin
      write(ol, t); write(ol, ' '); write(ol, ln); write(ol, ' '); write(ol, ad); write(ol, ' '); write(ol, d);
      write(ol, ' '); write(ol, a10); writeline(tf, ol);
    end procedure;
  begin
    file_open(rf, ROM, read_mode);
    k := 0;
    while not endfile(rf) and k < PRGSIZE loop
      readline(rf, l); read(l, v); prg(k) <= std_logic_vector(to_unsigned(v, 8)); k := k + 1;
    end loop;
    file_close(rf);
    file_open(pf, PADS, read_mode);
    file_open(tf, OUTF, write_mode);
    res_n <= '0'; nmi_n <= '1';
    for i in 0 to 20 loop wait until rising_edge(clk); end loop;
    res_n <= '1';
    while frame < FRAMES loop
      wait until rising_edge(clk);
      line_no := (fc * 3) / 341;
      if dma_left > 0 then dma_left <= dma_left - 1; end if;
      -- frame timing: 29781 CPU cycles a frame (NTSC), vertical blank from line 241 to 261
      if fc = 241 * 341 / 3 then
        vblank <= '1';
        ev(4, 241, 0, 0, 0);
        if ctrl(7) = '1' then nmi_n <= '0'; end if;
      end if;
      if fc = 241 * 341 / 3 + 10 then nmi_n <= '1'; end if;
      if fc = 261 * 341 / 3 then vblank <= '0'; end if;
      if fc = 20 * 341 / 3 then ev(3, 20, 16#2400#, 0, 1); end if;   -- the PPU fetches both nametables (vertical mirroring)
      if fc = 29780 then
        fc <= 0; frame <= frame + 1;
        if not endfile(pf) then readline(pf, l); read(l, pad); pads_now <= std_logic_vector(to_unsigned(pad, 8)); end if;
      else
        fc <= fc + 1;
      end if;
      -- the CPU's bus access this cycle
      if en = '1' and res_n = '1' then
        a := to_integer(unsigned(a24(15 downto 0)));
        if rw = '0' then
          v := to_integer(unsigned(do));
          ev(1, line_no, a, v, 0);
          if a < 16#2000# then ram(a mod 2048) <= do;
          elsif a < 16#4000# then
            case a mod 8 is
              when 0 => ctrl <= do;
              when 1 => mask <= do;
              when 5 => wtog <= not wtog;
              when 6 =>
                if wtog = '0' then vaddr(14 downto 8) <= "0" & unsigned(do(5 downto 0));
                else vaddr(7 downto 0) <= unsigned(do); end if;
                wtog <= not wtog;
              when 7 =>
                ev(2, line_no, to_integer(vaddr(13 downto 0)), v, to_integer(vaddr(10 downto 10)));
                if ctrl(2) = '1' then vaddr <= vaddr + 32; else vaddr <= vaddr + 1; end if;
              when others => null;
            end case;
          elsif a = 16#4014# then dma_left <= 513;
          elsif a >= 16#8000# and MAPPER = 2 then
            -- UxROM has bus conflicts: the bank is what both the CPU and the ROM drive (the game writes a byte that
            -- holds the same value); a write that disagrees is reported
            if di /= do then report "bus conflict at " & integer'image(a) severity warning; end if;
            bank <= to_integer(unsigned(do(3 downto 0)));
          elsif a = 16#4016# then
            strobe <= do(0);
            if do(0) = '1' then shreg <= pads_now; end if;
          end if;
        else
          if a < 16#4000# and a >= 16#2000# and a mod 8 = 2 then vblank <= '0'; wtog <= '0'; end if;
          if a = 16#4016# then
            if strobe = '1' then shreg <= pads_now; else shreg <= shreg(6 downto 0) & '1'; end if;
          end if;
        end if;
      end if;
    end loop;
    file_close(tf);
    report "frames " & integer'image(frame);
    done <= true; wait;
  end process;
end architecture;
