# 
# Usage: To re-create this platform project launch xsct with below options.
# xsct /home/ryan/git/KV260/MPU6050/components/VITIS/MPU6050/platform.tcl
# 
# OR launch xsct and run below command.
# source /home/ryan/git/KV260/MPU6050/components/VITIS/MPU6050/platform.tcl
# 
# To create the platform in a different location, modify the -out option of "platform create" command.
# -out option specifies the output directory of the platform project.

platform create -name {MPU6050}\
-hw {/home/ryan/git/KV260/MPU6050/components/hardware/MPU6050.xsa}\
-proc {psu_cortexa53_0} -os {standalone} -arch {64-bit} -fsbl-target {psu_cortexa53_0} -out {/home/ryan/git/KV260/MPU6050/components/VITIS}

platform write
platform generate -domains 
platform active {MPU6050}
platform generate
bsp reload
