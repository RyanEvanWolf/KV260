library IEEE;
use IEEE.STD_LOGIC_1164.ALL;

library UNISIM;
use UNISIM.VComponents.all;

entity I2C_IOBUF is
    generic ( DATA_WIDTH : positive := 32);
    Port (
        i  : in    STD_LOGIC_VECTOR (1 downto 0);
        t  : in    STD_LOGIC_VECTOR (1 downto 0);
        o  : out   STD_LOGIC_VECTOR (1 downto 0);
        io : inout STD_LOGIC_VECTOR (1 downto 0)
    );
end I2C_IOBUF;

architecture Behavioral of I2C_IOBUF is
begin

    gen_iobuf : for n in 0 to (DATA_WIDTH-1) generate
        iobuf_inst : IOBUF
            port map (
                I  => i(n),
                T  => t(n),
                O  => o(n),
                IO => io(n)
            );
    end generate gen_iobuf;

end Behavioral;