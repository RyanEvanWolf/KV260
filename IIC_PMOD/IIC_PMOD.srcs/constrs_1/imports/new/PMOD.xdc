# FROM https://www.hackster.io/whitney-knitter/pmod-ip-development-for-kria-kv260-using-vitis-hls-069968
# thanks !


#set_property PACKAGE_PIN H12 [get_ports {PMOD_I2C[0]}] ;# PMOD pin 1 - som240_1_a17
#set_property PACKAGE_PIN B10 [get_ports {PMOD_I2C[1]}] ;# PMOD pin 2 - som240_1_b20  
#set_property IOSTANDARD LVCMOS33 [get_ports PMOD_I2C*];
#set_property DRIVE 4 [get_ports PMOD_I2C*];
#set_property SLEW SLOW [get_ports PMOD_I2C*];
#set_property PULLUP TRUE [get_ports PMOD_I2C*];

#set_property PACKAGE_PIN E10 [get_ports pmod[0]] ;# PMOD pin 3 - som240_1_d20
#set_property PACKAGE_PIN E12 [get_ports pmod[1]] ;# PMOD pin 4 - som240_1_b21
#set_property PACKAGE_PIN D10 [get_ports pmod[2]] ;# PMOD pin 5 - som240_1_d21
#set_property PACKAGE_PIN D11 [get_ports pmod[3]] ;# PMOD pin 6 - som240_1_b22
#set_property IOSTANDARD LVCMOS33 [get_ports pmod*];
#set_property SLEW SLOW [get_ports pmod*];
#set_property DRIVE 4 [get_ports pmod*];




set_property PACKAGE_PIN D10 [get_ports {PMOD_I2C[1]}] ;# PMOD pin 4 - 
set_property PACKAGE_PIN C11 [get_ports {PMOD_I2C[0]}] ;# PMOD pin 6 - 

set_property IOSTANDARD LVCMOS33 [get_ports PMOD_I2C*];
set_property DRIVE 4 [get_ports PMOD_I2C*];
set_property SLEW SLOW [get_ports PMOD_I2C*];
set_property PULLUP TRUE [get_ports PMOD_I2C*];