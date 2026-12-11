# Get the directory where this script is located
set script_dir [file dirname [info script]]
set proj_root [file normalize "$script_dir/.."]

platform create -name {IIC_PMOD}\
-hw "$proj_root/IIC_PMOD.xsa"\
-proc {psu_cortexa53_0} -os {standalone} -arch {64-bit} -fsbl-target {psu_cortexa53_0}\
-out "$script_dir"

platform write
platform generate -domains 
platform active {IIC_PMOD}
platform generate
bsp reload


#make system

