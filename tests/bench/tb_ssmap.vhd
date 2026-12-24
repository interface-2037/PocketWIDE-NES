library IEEE; use IEEE.std_logic_1164.all; use IEEE.numeric_std.all;
use work.pBus_savestates.all;
entity tb_ssmap is generic (SM : integer := 0; LM : integer := 0; FORGE : integer := 0); end entity;
architecture sim of tb_ssmap is
  signal clk : std_logic := '0';
  signal LITE_s, NORAM_s, MT_s, SHORT3_s : std_logic;
  signal save, load : std_logic := '0';
  signal busy : std_logic;
  signal BUS_Din, BUS_Dout : std_logic_vector(BUS_buswidth-1 downto 0) := (others => '0');
  signal BUS_Adr : std_logic_vector(BUS_busadr-1 downto 0);
  signal BUS_wren, BUS_rst, loading, saving, sleeping, reset_ss, reset_delay, load_done : std_logic;
  signal RAMAddr : std_logic_vector(24 downto 0);
  signal RdEn, WrEn : std_logic;
  signal WrData, RdData : std_logic_vector(7 downto 0) := (others => '0');
  signal RAMType : unsigned(2 downto 0);
  signal oDin, oDout : std_logic_vector(63 downto 0) := (others => '0');
  signal oAdr : std_logic_vector(25 downto 0);
  signal ornw, oena, odone : std_logic := '0';
  signal obe : std_logic_vector(7 downto 0);
  type t_mem is array(0 to 200000) of std_logic_vector(63 downto 0);
  shared variable stream : t_mem;
  shared variable nwr, nrd : integer := 0;
  type t_cnt is array(0 to 7) of integer;
  shared variable wrcnt : t_cnt := (others => 0);
  signal done : boolean := false;
  signal phase : integer := 0;
  shared variable baddata, nloaddone : integer := 0;
  type t_mm is array(0 to 7) of integer;
  shared variable rmin : t_mm := (others => 16#7FFFFFF#);
  shared variable rmax, rcnt, wmin_dummy : t_mm := (others => -1);
  type t_w is array(0 to 4) of integer;
  constant LW : t_w := (331776, 10240, 2048, 6144, 6144);
begin
  LITE_s  <= '1' when (phase = 0 and (SM = 1 or SM = 2)) or (phase = 1 and (LM = 1 or LM = 2)) else '0';
  NORAM_s <= '1' when (phase = 0 and SM = 2) or (phase = 1 and LM = 2) else '0';
  MT_s    <= '1' when (phase = 0 and SM = 3) or (phase = 1 and LM = 3) else '0';
  -- mode 4 (3.0): another game on a CHR-RAM board, Metroid's layout tagged game 0
  SHORT3_s <= '1' when (phase = 0 and SM = 4) or (phase = 1 and LM = 4) else '0';
  clk <= not clk after 5 ns when not done;
  dut : entity work.savestates port map (
    clk => clk, reset_in => '0', reset_ss => reset_ss, reset_delay => reset_delay, load_done => load_done,
    increaseSSHeaderCount => '1', save => save, load => load, savestate_address => 0, savestate_busy => busy,
    paused => '1', ss_lite => LITE_s, ss_noram => NORAM_s, ss_mt => MT_s, ss_short3 => SHORT3_s,
    BUS_Din => BUS_Din, BUS_Adr => BUS_Adr, BUS_wren => BUS_wren, BUS_rst => BUS_rst, BUS_Dout => BUS_Dout,
    loading_savestate => loading, saving_savestate => saving, sleep_savestate => sleeping,
    Save_RAMAddr => RAMAddr, Save_RAMRdEn => RdEn, Save_RAMWrEn => WrEn, Save_RAMWriteData => WrData,
    Save_RAMReadData => RdData, Save_RAMType => RAMType,
    bus_out_Din => oDin, bus_out_Dout => oDout, bus_out_Adr => oAdr, bus_out_rnw => ornw, bus_out_ena => oena,
    bus_out_be => obe, bus_out_done => odone);
  RdData <= RAMAddr(7 downto 0) xor std_logic_vector(resize(RAMType, 8));
  process(clk) begin
    if rising_edge(clk) then
      odone <= '0';
      if oena = '1' then
        if ornw = '0' then stream(nwr) := oDin; nwr := nwr + 1;
        else oDout <= stream(nrd); nrd := nrd + 1; end if;
        odone <= '1';
      end if;
      if load_done = '1' then nloaddone := nloaddone + 1; end if;
      if WrEn = '1' and WrData /= (RAMAddr(7 downto 0) xor std_logic_vector(resize(RAMType, 8))) then baddata := baddata + 1; end if;
      if WrEn = '1' then wrcnt(to_integer(RAMType)) := wrcnt(to_integer(RAMType)) + 1; end if;
      if RdEn = '1' and saving = '1' then
        if to_integer(unsigned(RAMAddr)) < rmin(to_integer(RAMType)) then rmin(to_integer(RAMType)) := to_integer(unsigned(RAMAddr)); end if;
        if to_integer(unsigned(RAMAddr)) > rmax(to_integer(RAMType)) then rmax(to_integer(RAMType)) := to_integer(unsigned(RAMAddr)); end if;
        rcnt(to_integer(RAMType)) := rcnt(to_integer(RAMType)) + 1;
      end if;
    end if;
  end process;
  process
    variable bad : integer := 0;
  begin
    wait for 100 ns; wait until rising_edge(clk);
    save <= '1'; wait until rising_edge(clk); save <= '0';
    wait until rising_edge(clk) and busy = '0';
    report "SAVE mode " & integer'image(SM) & " words written " & integer'image(nwr) & " bytes " & integer'image(nwr*8)
      & " header " & to_hstring(stream(0)(63 downto 32));
    if FORGE = 1 then stream(0)(59 downto 56) := x"2"; end if;              -- newer format version
    if FORGE = 2 then stream(0)(53 downto 52) := "11"; end if;              -- unknown game
    if FORGE = 3 then stream(0)(63 downto 32) := x"12345678"; end if;      -- garbage
    if FORGE = 4 then stream(0)(63 downto 32) := std_logic_vector(to_unsigned(LW(SM), 32)); end if; -- old untagged header
    phase <= 1;
    wait for 100 ns; wait until rising_edge(clk);
    load <= '1'; wait until rising_edge(clk); load <= '0';
    wait until rising_edge(clk) and busy = '0';
    wait for 50 ns;
    report "LOAD mode " & integer'image(LM) & " forge " & integer'image(FORGE) & " load_done " & integer'image(nloaddone) & " bad " & integer'image(baddata) & " read " & integer'image(nrd) & " words; RAM writes per type 0..5: " & integer'image(wrcnt(0)) & " "
      & integer'image(wrcnt(1)) & " " & integer'image(wrcnt(2)) & " " & integer'image(wrcnt(3)) & " "
      & integer'image(wrcnt(4)) & " " & integer'image(wrcnt(5));
    for ty in 2 to 5 loop
      report "SAVED type " & integer'image(ty) & " reads " & integer'image(rcnt(ty) + 1) & " from " & to_hstring(to_unsigned(rmin(ty), 28)) & " to " & to_hstring(to_unsigned(rmax(ty), 28));
    end loop;
    done <= true; wait;
  end process;
end architecture;
