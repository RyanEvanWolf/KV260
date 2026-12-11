# Usage with Vitis IDE:
# In Vitis IDE create a Single Application Debug launch configuration,
# change the debug type to 'Attach to running target' and provide this 
# tcl script in 'Execute Script' option.
# Path of this script: /home/ryan/git/KV260/MPU6050/components/VITIS/xiic_eeprom_example_1_system/_ide/scripts/debugger_xiic_eeprom_example_1-default.tcl
# 
# 
# Usage with xsct:
# In an external shell use the below command and launch symbol server.
# symbol_server -S -s tcp::1534
# To debug using xsct, launch xsct and run below command
# source /home/ryan/git/KV260/MPU6050/components/VITIS/xiic_eeprom_example_1_system/_ide/scripts/debugger_xiic_eeprom_example_1-default.tcl
# 
connect -path [list tcp::1534 tcp:127.0.0.1:3121]
source /home/ryan/tools/Vitis/2023.1/scripts/vitis/util/zynqmp_utils.tcl
targets -set -nocase -filter {name =~"APU*"}
rst -system
after 3000
targets -set -filter {jtag_cable_name =~ "Xilinx X-MLCC-01 XFL1DEOP5RT3A" && level==0 && jtag_device_ctx=="jsn-X-MLCC-01-XFL1DEOP5RT3A-04724093-0"}
fpga -file /home/ryan/git/KV260/MPU6050/components/VITIS/xiic_eeprom_example_1/_ide/bitstream/MPU6050.bit
targets -set -nocase -filter {name =~"APU*"}
loadhw -hw /home/ryan/git/KV260/MPU6050/components/VITIS/MPU6050/export/MPU6050/hw/MPU6050.xsa -mem-ranges [list {0x80000000 0xbfffffff} {0x400000000 0x5ffffffff} {0x1000000000 0x7fffffffff}] -regs
configparams force-mem-access 1
targets -set -nocase -filter {name =~"APU*"}
set mode [expr [mrd -value 0xFF5E0200] & 0xf]
targets -set -nocase -filter {name =~ "*A53*#0"}
rst -processor
dow /home/ryan/git/KV260/MPU6050/components/VITIS/MPU6050/export/MPU6050/sw/MPU6050/boot/fsbl.elf
set bp_12_53_fsbl_bp [bpadd -addr &XFsbl_Exit]
con -block -timeout 60
bpremove $bp_12_53_fsbl_bp
targets -set -nocase -filter {name =~ "*A53*#0"}
rst -processor
dow /home/ryan/git/KV260/MPU6050/components/VITIS/xiic_eeprom_example_1/Debug/xiic_eeprom_example_1.elf
configparams force-mem-access 0
bpadd -addr &main
