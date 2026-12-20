# ~/nachmi environment - source this before using the toolchain.
export NACHMI=$HOME/nachmi
export NACHMI_FW=$NACHMI/original-firmware
export NACHMI_ROOTFS=$NACHMI_FW/rootfs
export NACHMI_SWL=$NACHMI_FW/swl
export NACHMI_DECRYPTED=$NACHMI_FW/decrypted
export NACHMI_TOOLS=$HOME/nacrce/tools
export NACHMI_VENV=$HOME/nacrce/venv
export JAVA_HOME=$NACHMI_TOOLS/jdk25
export GHIDRA_INSTALL_DIR=$NACHMI_TOOLS/ghidra
export PATH=$NACHMI/bin:$NACHMI_VENV/bin:$PATH
