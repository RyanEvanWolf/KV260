SUMMARY = "Out-of-tree kernel module for MPU6050 (driver only, no demo)"
SECTION = "PETALINUX/modules"
LICENSE = "GPL-3.0-only"
LIC_FILES_CHKSUM = "file://LICENSE;md5=1ebbd3e34237af26da5dc08a4e440464"

inherit module

SRC_URI = " \
    git://github.com/LitchiCheng/mpu6050-linux.git;protocol=https;branch=main \
    file://0001-peta-2023.2-kernel-and-driver-only.patch \
"

# Replace SRCREV with a pinned commit hash or ${AUTOREV} during development
SRCREV = "${AUTOREV}"


S = "${WORKDIR}/git"

# module.bbclass automatically prefixes packages with "kernel-module-"
RPROVIDES:${PN} += "kernel-module-mpu6050"