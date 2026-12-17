#
# This file is the mpu6050 recipe.
#

SUMMARY = "Simple mpu6050 to use fpgamanager class"
SECTION = "PETALINUX/apps"
LICENSE = "MIT"
LIC_FILES_CHKSUM = "file://${COMMON_LICENSE_DIR}/MIT;md5=0835ade698e0bcf8506ecda2f7b4f302"

inherit fpgamanager_dtg

COMPATIBLE_MACHINE:zynq = ".*"
COMPATIBLE_MACHINE:zynqmp = ".*"
COMPATIBLE_MACHINE:versal = ".*"

SRC_URI = "file://mpu6050.xsa \
	file://system-user.dtsi \
	file://shell.json"




do_add_overlay() {
	for dtsi in "${B}"/*.dtsi "${WORKDIR}"/*.dtsi; do
		if [ -f "$dtsi" ] && [ "$(basename "$dtsi")" != "system-user.dtsi" ]; then
			cat "${WORKDIR}/system-user.dtsi" >> "$dtsi"
		fi
	done
}

addtask add_overlay before do_compile after do_configure