#
# This file is the bmp180 recipe.
#

SUMMARY = "Simple bmp180 to use fpgamanager class"
SECTION = "PETALINUX/apps"
LICENSE = "MIT"
LIC_FILES_CHKSUM = "file://${COMMON_LICENSE_DIR}/MIT;md5=0835ade698e0bcf8506ecda2f7b4f302"

inherit fpgamanager_dtg

COMPATIBLE_MACHINE:zynq = ".*"
COMPATIBLE_MACHINE:zynqmp = ".*"
COMPATIBLE_MACHINE:versal = ".*"

SRC_URI = "file://bmp180.xsa \
	file://iic-master.dtsi \
	file://shell.json"

do_add_iic_master() {
	for dtsi in "${B}"/*.dtsi "${WORKDIR}"/*.dtsi; do
		if [ -f "$dtsi" ] && [ "$(basename "$dtsi")" != "iic-master.dtsi" ]; then
			cat "${WORKDIR}/iic-master.dtsi" >> "$dtsi"
		fi
	done
}

addtask add_iic_master before do_compile after do_configure