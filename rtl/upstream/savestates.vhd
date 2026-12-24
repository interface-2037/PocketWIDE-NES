library IEEE;
use IEEE.std_logic_1164.all;  
use IEEE.numeric_std.all;     

use work.pBus_savestates.all;

entity savestates is
   port 
   (
      clk                     : in     std_logic;  
      reset_in                : in     std_logic;
      reset_ss                : out    std_logic := '0';
      reset_delay             : out    std_logic := '0';
            
      load_done               : out    std_logic := '0';
            
      increaseSSHeaderCount   : in     std_logic;
      save                    : in     std_logic;  
      load                    : in     std_logic;
      savestate_address       : in     integer;
      savestate_busy          : out    std_logic;
      
      paused                  : in     std_logic;
      -- Pocket: a cart whose graphics are ROM and whose cart RAM fits in 32 KB (see nes_top) saves a short
      -- state: no CHR (it never changes) and 32 KB of cart RAM, about 45 KB in place of 1.3 MB
      ss_lite                 : in     std_logic := '0';
      -- and with no cart RAM at all (Blaster Master: its board has none; nes_top): about 5 KB
      ss_noram                : in     std_logic := '0';
      ss_mt                   : in     std_logic := '0';   -- Metroid: 8 KB of CHR RAM and 8 KB of cart RAM, no mapper RAM
      -- 3.0: another game (game 0) whose board fits the same layout: 8 KB of CHR RAM, at most 8 KB of cart RAM,
      -- no mapper RAM (nes.v ss_short3). It saves layout 3 tagged as game 0, so Metroid never takes its states.
      ss_short3               : in     std_logic := '0';
            
      BUS_Din                 : out    std_logic_vector(BUS_buswidth-1 downto 0) := (others => '0');
      BUS_Adr                 : buffer std_logic_vector(BUS_busadr-1 downto 0) := (others => '0');
      BUS_wren                : out    std_logic := '0';
      BUS_rst                 : out    std_logic := '0';
      BUS_Dout                : in     std_logic_vector(BUS_buswidth-1 downto 0) := (others => '0');
            
      loading_savestate       : out    std_logic := '0';
      saving_savestate        : out    std_logic := '0';
      sleep_savestate         : out    std_logic := '0';
            
      Save_RAMAddr            : buffer std_logic_vector(24 downto 0) := (others => '0');
      Save_RAMRdEn            : out    std_logic := '0';
      Save_RAMWrEn            : out    std_logic := '0';
      Save_RAMWriteData       : out    std_logic_vector(7 downto 0) := (others => '0');
      Save_RAMReadData        : in     std_logic_vector(7 downto 0);
      Save_RAMType            : out    unsigned(2 downto 0);
      
      bus_out_Din             : out    std_logic_vector(63 downto 0) := (others => '0');
      bus_out_Dout            : in     std_logic_vector(63 downto 0);
      bus_out_Adr             : buffer std_logic_vector(25 downto 0) := (others => '0');
      bus_out_rnw             : out    std_logic := '0';
      bus_out_ena             : out    std_logic := '0';
      bus_out_be              : out    std_logic_vector(7 downto 0) := (others => '0');
      bus_out_done            : in     std_logic
   );
end entity;

architecture arch of savestates is

   constant STATESIZE      : integer := 331776; -- * 4 = 1,3Mbyte
   constant MAXSIZEMEM     : integer := 1048576;
   
   constant SETTLECOUNT    : integer := 100;
   constant HEADERCOUNT    : integer := 2;
   constant INTERNALSCOUNT : integer := 64; -- not all used, room for some more
   
   constant SAVETYPESCOUNT : integer := 6;
   signal savetype_counter : integer range 0 to SAVETYPESCOUNT;
   signal type_size        : integer range 0 to MAXSIZEMEM;   -- this type's size, 0: not in this state
   signal state_size       : integer range 0 to STATESIZE;    -- header word: tells a short state from a full one
   
   type save_type is record
      OFFSET     : integer range 0 to 16#FFFFFF#;
      SIZE       : integer range 0 to MAXSIZEMEM;
   end record; 
   
   type t_savetypes is array(0 to SAVETYPESCOUNT - 1) of save_type;
   constant savetypes : t_savetypes := 
   (
      (16#000000#,     256),  -- OAM      -> internal
      (16#000000#,    8192),  -- MAPPER   -> internal
      (16#200000#, 1048576),  -- CHR      -> sdram
      (16#3A0000#,    2048),  -- CHR-VRAM -> sdram
      (16#380000#,    2048),  -- CPU-RAM  -> sdram
      (16#3C0000#,  262144)   -- CARTRAM  -> sdram 
   );

   type tstate is
   (
      IDLE,
      SAVE_WAITSETTLE,
      SAVEINTERNALS_WAIT,
      SAVEINTERNALS_WRITE,
      SAVEMEMORY_NEXT,
      SAVEMEMORY_READ,
      SAVEMEMORY_WRITE,
      SAVESIZEAMOUNT,
      LOAD_WAITSETTLE,
      LOAD_HEADERAMOUNTCHECK,
      LOADINTERNALS_READ,
      LOADINTERNALS_WRITE,
      LOADMEMORY_RESET,
      LOADMEMORY_NEXT,
      LOADMEMORY_READ,
      LOADMEMORY_WRITE
   );
   signal state : tstate := IDLE;
   
   signal count               : integer range 0 to MAXSIZEMEM := 0;
   signal maxcount            : integer range 0 to MAXSIZEMEM;
               
   signal settle              : integer range 0 to SETTLECOUNT := 0;
   
   signal bytecounter         : integer range 0 to 7 := 0;
   signal RAMAddrNext         : std_logic_vector(24 downto 0) := (others => '0');
   signal memory_slow         : unsigned(2 downto 0) := (others => '0');
   
   signal header_amount       : unsigned(31 downto 0) := to_unsigned(1, 32);

   -- Save-state layouts (PocketWIDE NES). A layout says which memories a state holds and how big each is:
   --   0 full:   everything (1.3 MB), any cart
   --   1 lite:   no mapper RAM, no CHR, 32 KB of cart RAM (carts whose graphics are ROM)
   --   2 noram:  as lite with no cart RAM (Blaster Master: its board has none)
   --   3 mt:     no mapper RAM, 8 KB of CHR RAM, 8 KB of cart RAM (Metroid; from 3.0 also other games on such a
   --             board, tagged game 0)
   -- The header's first word tells a load what it holds. From 2.0.0 on it is tagged:
   --   [31:28] x"A", [27:24] format version (1), [23:22] layout, [21:20] game (0 other, 1 Blaster Master,
   --   2 Metroid), [19:0] the state's length in 32-bit words.
   -- Older states (1.0.x and the 2.0.0 betas) hold only the length, which names the layout. A load reads the
   -- header and loads with the layout the state was saved in, whatever this cart saves now, so states from
   -- older versions keep working; it refuses (and the game keeps running) a state from a newer format, from
   -- another game, or with a layout this cart can't take. Room for later: internal slots 53-63 are unused
   -- (INTERNALSCOUNT), and a later format version adds after the memories. Rule for later versions: keep
   -- reading every older format.
   constant SS_TAG         : std_logic_vector(3 downto 0) := x"A";
   constant SS_VERSION     : integer := 1;
   type t_lay_words is array(0 to 3) of integer range 0 to STATESIZE;
   constant LAY_WORDS      : t_lay_words := (STATESIZE,
                                             STATESIZE - (8192 + 1048576 + 262144 - 32768) / 4,
                                             STATESIZE - (8192 + 1048576 + 262144) / 4,
                                             STATESIZE - (8192 + 1048576 - 8192 + 262144 - 8192) / 4);
   signal lay_cur          : integer range 0 to 3;          -- what this cart saves
   signal lay_ld           : integer range 0 to 3 := 0;     -- what the state being loaded holds
   signal lay_use          : integer range 0 to 3;
   signal loading_lay      : std_logic := '0';
   signal game_cur         : std_logic_vector(1 downto 0);
   signal hdr_word         : std_logic_vector(31 downto 0);
   signal hdr_ok           : std_logic;
   signal hdr_lay          : integer range 0 to 3;
   signal hdr_tagged_ok    : std_logic;
   signal hdr_legacy_ok    : std_logic;
   signal hdr_legacy_lay   : integer range 0 to 3;
   signal lay_fits         : std_logic;

   function lay_size(lay : integer range 0 to 3; t : integer range 0 to SAVETYPESCOUNT) return integer is
   begin
      if (t >= SAVETYPESCOUNT) then return 0; end if;
      if (lay = 0) then return savetypes(t).SIZE; end if;
      if (t = 1) then return 0; end if;                              -- mapper RAM: full states only
      if (t = 2) then
         if (lay = 3) then return 8192; else return 0; end if;       -- CHR: Metroid's 8 KB of CHR RAM
      end if;
      if (t = 5) then
         if (lay = 1) then return 32768; elsif (lay = 3) then return 8192; else return 0; end if;
      end if;
      return savetypes(t).SIZE;                                      -- OAM, nametables, CPU RAM
   end function;

begin 

   savestate_busy <= '0' when state = IDLE else '1';

   lay_cur  <= 3 when ss_mt = '1' or ss_short3 = '1' else 2 when ss_lite = '1' and ss_noram = '1' else 1 when ss_lite = '1' else 0;
   game_cur <= "10" when ss_mt = '1' else "01" when ss_noram = '1' else "00";
   lay_use  <= lay_ld when loading_lay = '1' else lay_cur;
   type_size  <= lay_size(lay_use, savetype_counter);
   state_size <= LAY_WORDS(lay_cur);

   -- reading a header
   hdr_word <= bus_out_Dout(63 downto 32);
   hdr_lay  <= to_integer(unsigned(hdr_word(23 downto 22)));
   hdr_legacy_lay <= 0 when unsigned(hdr_word) = LAY_WORDS(0) else
                     1 when unsigned(hdr_word) = LAY_WORDS(1) else
                     2 when unsigned(hdr_word) = LAY_WORDS(2) else 3;
   hdr_legacy_ok  <= '1' when unsigned(hdr_word) = LAY_WORDS(0) or unsigned(hdr_word) = LAY_WORDS(1) or
                              unsigned(hdr_word) = LAY_WORDS(2) or unsigned(hdr_word) = LAY_WORDS(3) else '0';
   hdr_tagged_ok  <= '1' when hdr_word(31 downto 28) = SS_TAG and unsigned(hdr_word(27 downto 24)) = SS_VERSION and
                              unsigned(hdr_word(19 downto 0)) = LAY_WORDS(hdr_lay) and
                              hdr_word(21 downto 20) = game_cur else '0';
   -- which layouts this cart can take: a full state always; a lite one on a cart whose graphics are ROM;
   -- Blaster Master's and Metroid's only on that game
   lay_fits <= '1' when (hdr_tagged_ok = '1' and hdr_lay = 0) or (hdr_tagged_ok = '0' and hdr_legacy_lay = 0) else
               '1' when ((hdr_tagged_ok = '1' and hdr_lay = 1) or (hdr_tagged_ok = '0' and hdr_legacy_lay = 1)) and
                        ss_lite = '1' and ss_mt = '0' else
               '1' when ((hdr_tagged_ok = '1' and hdr_lay = 2) or (hdr_tagged_ok = '0' and hdr_legacy_lay = 2)) and
                        game_cur = "01" else
               '1' when ((hdr_tagged_ok = '1' and hdr_lay = 3) or (hdr_tagged_ok = '0' and hdr_legacy_lay = 3)) and
                        game_cur = "10" else
               -- 3.0: a game-0 cart on a layout-3 board takes tagged layout-3 states of game 0 (never untagged ones,
               -- which only Metroid's betas wrote)
               '1' when hdr_tagged_ok = '1' and hdr_lay = 3 and game_cur = "00" and ss_short3 = '1' else '0';
   hdr_ok <= '1' when (hdr_tagged_ok = '1' or (hdr_word(31 downto 28) /= SS_TAG and hdr_legacy_ok = '1')) and
                      lay_fits = '1' else '0';

   process (clk)
   begin
      if rising_edge(clk) then
   
         bus_out_ena   <= '0';
         BUS_wren      <= '0';
         BUS_rst       <= '0';
         reset_ss      <= '0';
         reset_delay   <= '0';
         load_done     <= '0';
         if (state = IDLE) then loading_lay <= '0'; end if;

         bus_out_be    <= x"FF";
         
         memory_slow <= memory_slow + 1;
         if (memory_slow = 6) then
            Save_RAMRdEn  <= '0';
            Save_RAMWrEn  <= '0';
         end if;
   
         case state is
         
            when IDLE =>
               savetype_counter <= 0;
               if (reset_in = '1') then
                  reset_delay <= '1';
                  reset_ss    <= '1';
                  BUS_rst     <= '1';
               elsif (save = '1') then
                  state                <= SAVE_WAITSETTLE;
                  sleep_savestate      <= '1';
                  header_amount        <= header_amount + 1;
               elsif (load = '1') then
                  state                <= LOAD_WAITSETTLE;
                  settle               <= 0;
                  sleep_savestate      <= '1';
               end if;
               
            -- #################
            -- SAVE
            -- #################
            
            when SAVE_WAITSETTLE =>
               if (paused = '0') then
                  settle <= 0;
               elsif (settle < SETTLECOUNT) then
                  settle <= settle + 1;
               else
                  -- Pocket: the save state leaves the core as one stream that the Pocket reads in order,
                  -- so the header goes out first (MiSTer writes it last, at address 0, in random-access memory).
                  state          <= SAVESIZEAMOUNT;
                  bus_out_Adr    <= std_logic_vector(to_unsigned(savestate_address, 26));
                  bus_out_rnw    <= '0';
                  bus_out_Din    <= SS_TAG & std_logic_vector(to_unsigned(SS_VERSION, 4)) &
                                    std_logic_vector(to_unsigned(lay_cur, 2)) & game_cur &
                                    std_logic_vector(to_unsigned(state_size, 20)) & std_logic_vector(header_amount);
                  bus_out_ena    <= '1';
                  if (increaseSSHeaderCount = '0') then
                     bus_out_be  <= x"F0";
                  end if;
               end if;

            when SAVESIZEAMOUNT =>
               if (bus_out_done = '1') then
                  state            <= SAVEINTERNALS_WAIT;
                  bus_out_Adr      <= std_logic_vector(to_unsigned(savestate_address + HEADERCOUNT, 26));
                  BUS_adr          <= (others => '0');
                  count            <= 1;
                  saving_savestate <= '1';
               end if;
            
            when SAVEINTERNALS_WAIT =>
               bus_out_Din    <= BUS_Dout;
               bus_out_ena    <= '1';
               state          <= SAVEINTERNALS_WRITE;
            
            when SAVEINTERNALS_WRITE => 
               if (bus_out_done = '1') then
                  bus_out_Adr <= std_logic_vector(unsigned(bus_out_Adr) + 2);
                  if (count < INTERNALSCOUNT) then
                     state       <= SAVEINTERNALS_WAIT;
                     count       <= count + 1;
                     BUS_adr     <= std_logic_vector(unsigned(BUS_adr) + 1);
                  else 
                     state       <= SAVEMEMORY_NEXT;
                     count       <= 8;
                  end if;
               end if;
            
            when SAVEMEMORY_NEXT =>
               if (savetype_counter < SAVETYPESCOUNT and type_size = 0) then
                  savetype_counter <= savetype_counter + 1;   -- not in this state
               elsif (savetype_counter < SAVETYPESCOUNT) then
                  state          <= SAVEMEMORY_READ;
                  bytecounter    <= 0;
                  count          <= 8;
                  maxcount       <= type_size;
                  Save_RAMAddr   <= std_logic_vector(to_unsigned(savetypes(savetype_counter).OFFSET, Save_RAMAddr'length));
                  Save_RAMRdEn   <= '1';
                  memory_slow    <= (others => '0');
                  Save_RAMType   <= to_unsigned(savetype_counter, 3);
               else
                  state            <= IDLE;
                  saving_savestate <= '0';
                  sleep_savestate  <= '0';
               end if;
            
            when SAVEMEMORY_READ =>
               if (memory_slow = 7) then
                  bus_out_Din(bytecounter * 8 + 7 downto bytecounter * 8) <= Save_RAMReadData;
                  if (bytecounter < 7) then
                     bytecounter    <= bytecounter + 1;
                     Save_RAMAddr   <= std_logic_vector(unsigned(Save_RAMAddr) + 1);
                     Save_RAMRdEn   <= '1';
                  else
                     state          <= SAVEMEMORY_WRITE;
                     bus_out_ena    <= '1';
                  end if;
               end if;
               
            when SAVEMEMORY_WRITE =>
               if (bus_out_done = '1') then
                  bus_out_Adr <= std_logic_vector(unsigned(bus_out_Adr) + 2);
                  if (count < maxcount) then
                     state        <= SAVEMEMORY_READ;
                     bytecounter  <= 0;
                     count        <= count + 8;
                     Save_RAMAddr <= std_logic_vector(unsigned(Save_RAMAddr) + 1);
                     Save_RAMRdEn <= '1';
                     memory_slow  <= (others => '0');
                  else 
                     savetype_counter <= savetype_counter + 1;
                     state            <= SAVEMEMORY_NEXT;
                  end if;
               end if;
            

            -- #################
            -- LOAD
            -- #################
            
            when LOAD_WAITSETTLE =>
               if (paused = '0') then
                  settle <= 0;
               elsif (settle < SETTLECOUNT) then
                  settle <= settle + 1;
               else
                  state                <= LOAD_HEADERAMOUNTCHECK;
                  bus_out_Adr          <= std_logic_vector(to_unsigned(savestate_address, 26));
                  bus_out_rnw          <= '1';
                  bus_out_ena          <= '1';
               end if;
               
            when LOAD_HEADERAMOUNTCHECK =>
               if (bus_out_done = '1') then
                  if (hdr_ok = '1') then
                     if (hdr_tagged_ok = '1') then lay_ld <= hdr_lay; else lay_ld <= hdr_legacy_lay; end if;
                     loading_lay          <= '1';
                     header_amount        <= unsigned(bus_out_Dout(31 downto 0));
                     state                <= LOADINTERNALS_READ;
                     bus_out_Adr          <= std_logic_vector(to_unsigned(savestate_address + HEADERCOUNT, 26));
                     bus_out_ena          <= '1';
                     BUS_adr              <= (others => '0');
                     count                <= 1;
                     loading_savestate    <= '1';
                  else
                     state                <= IDLE;
                     sleep_savestate      <= '0';
                  end if;
               end if;
            
            when LOADINTERNALS_READ =>
               if (bus_out_done = '1') then
                  state           <= LOADINTERNALS_WRITE;
                  BUS_Din         <= bus_out_Dout;
                  BUS_wren        <= '1';
               end if;
            
            when LOADINTERNALS_WRITE => 
               bus_out_Adr <= std_logic_vector(unsigned(bus_out_Adr) + 2);
               if (count < INTERNALSCOUNT) then
                  state          <= LOADINTERNALS_READ;
                  count          <= count + 1;
                  bus_out_ena    <= '1';
                  BUS_adr        <= std_logic_vector(unsigned(BUS_adr) + 1);
               else 
                  state          <= LOADMEMORY_RESET;
               end if;

            when LOADMEMORY_RESET =>
               reset_ss  <= '1';
               state     <= LOADMEMORY_NEXT;
               count     <= 8;
            
            when LOADMEMORY_NEXT =>
               if (memory_slow = 7) then
                  if (savetype_counter < SAVETYPESCOUNT and type_size = 0) then
                     savetype_counter <= savetype_counter + 1;   -- not in this state
                  elsif (savetype_counter < SAVETYPESCOUNT) then
                     state          <= LOADMEMORY_READ;
                     count          <= 8;
                     maxcount       <= type_size;
                     RAMAddrNext    <= std_logic_vector(to_unsigned(savetypes(savetype_counter).OFFSET, Save_RAMAddr'length));
                     bytecounter    <= 0;
                     bus_out_ena    <= '1';
                     Save_RAMType   <= to_unsigned(savetype_counter, 3);
                  else
                     state             <= IDLE;
                     loading_savestate <= '0';
                     sleep_savestate   <= '0';
                     loading_lay       <= '0';
                     load_done         <= '1';
                  end if;
               end if;
            
            when LOADMEMORY_READ =>
               if (bus_out_done = '1') then
                  state             <= LOADMEMORY_WRITE;
               end if;
               
            when LOADMEMORY_WRITE =>
               if (memory_slow = 7) then
                  RAMAddrNext                    <= std_logic_vector(unsigned(RAMAddrNext) + 1);
                  Save_RAMAddr                   <= RAMAddrNext;
                  Save_RAMWrEn                   <= '1';
                  Save_RAMWriteData              <= bus_out_Dout(bytecounter * 8 + 7 downto bytecounter * 8);
                  memory_slow                    <= (others => '0');
                  if (bytecounter < 7) then
                     bytecounter       <= bytecounter + 1;
                  else
                     bus_out_Adr  <= std_logic_vector(unsigned(bus_out_Adr) + 2);
                     if (count < maxcount) then
                        state          <= LOADMEMORY_READ;
                        count          <= count + 8;
                        bytecounter    <= 0;
                        bus_out_ena    <= '1';
                     else 
                        savetype_counter <= savetype_counter + 1;
                        state            <= LOADMEMORY_NEXT;
                     end if;
                  end if;
               end if;
         
         end case;
         
      end if;
   end process;
   

end architecture;





