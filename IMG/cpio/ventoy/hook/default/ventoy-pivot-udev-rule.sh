#!/ventoy/busybox/sh

. /ventoy/hook/ventoy-hook-lib.sh

vtlog "####### $0 $* ########"

ventoy_copy_udev_auto_rules
ventoy_agama_cmdline

$BUSYBOX_PATH/true
