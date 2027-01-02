#!/bin/bash
# Starts encrypting a PC that was installed without encryption. Only in the
# start-up image between asking for it in Settings and the first start after
# that; encrypt.py builds the images again without it.

state=/boot/vergos-encrypt

check() {
    [[ -e $state/keys && ! -e $state/header.done ]] || return 255
    require_binaries cryptsetup btrfs systemd-ask-password udevadm /usr/libexec/vergos/vergos-encrypt-start || return 1
    return 0
}

depends() {
    echo crypt btrfs dm
}

installkernel() {
    hostonly='' instmods ext4 dm_crypt
}

install() {
    inst_multiple cryptsetup btrfs systemd-ask-password udevadm mount umount mkdir cat /usr/libexec/vergos/vergos-encrypt-start
    inst_simple "$state/disk" /etc/vergos-encrypt
    inst_script "$moddir/vergos-encrypt-boot" /usr/libexec/vergos/vergos-encrypt-boot
    inst_simple "$moddir/vergos-encrypt-boot.service" "$systemdsystemunitdir/vergos-encrypt-boot.service"
    $SYSTEMCTL -q --root "$initdir" add-wants initrd.target vergos-encrypt-boot.service
}
