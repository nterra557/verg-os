#!/bin/bash
# Writes to the TPM's PCR 15 once the disk is open, so the chip gives a key
# that needs nothing typed to the start-up image and to nothing after it.

check() {
    # Only where it is used: it would add to every other PC's start.
    [[ -e $dracutsysrootdir/var/lib/vergos-protect/tpm-open.json ]] || return 255
    require_binaries "$systemdutildir/systemd-pcrextend" || return 1
    return 0
}

depends() {
    echo tpm2-tss
}

install() {
    inst_multiple "$systemdutildir/systemd-pcrextend" "$systemdsystemunitdir/vergos-protect-shut.service"
    $SYSTEMCTL -q --root "$initdir" add-requires initrd-switch-root.target vergos-protect-shut.service
}
