FILESEXTRAPATHS:prepend := "${THISDIR}/${PN}:"

SRC_URI:append = " file://bsp.cfg"
KERNEL_FEATURES:append = " bsp.cfg"
SRC_URI += "file://user_2026-11-02-17-24-00.cfg \
            file://user_2026-12-15-15-26-00.cfg \
            "

