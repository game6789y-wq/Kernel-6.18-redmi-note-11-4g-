#!/bin/bash
# Loaded by android-check after verifying the I/O and display drivers.
wifi=/soc@0/wifi@c800000
uart=/soc@0/geniqup@4ac0000/serial@4a8c000
bt=$uart/bluetooth
mpss=/soc@0/remoteproc@6080000
rpm=/remoteproc/glink-edge/rpm-requests
msa=/reserved-memory/memory@51900000
for sym in ath10k_snoc_probe qca_serdev_probe qcom_geni_serial_probe qcom_pas_probe; do
 grep -E " [tT] $sym$" verify-symbols.txt | tee -a probe/symbols.txt
done
for opt in QCOM_QMI_HELPERS BT_QCA BT_HCIUART_SERDEV FW_LOADER; do
 grep -qx "CONFIG_$opt=y" .config
done
check_compat "$wifi" qcom,wcn3990-wifi
check_compat "$uart" qcom,geni-uart
check_compat "$bt" qcom,wcn3990-bt
check_compat "$mpss" qcom,sm6115-mpss-pas
for node in "$wifi" "$uart" "$mpss"; do
 test "$(fdtget "$dtb" "$node" status)" = okay
done
check_link "$wifi" memory-region "$msa"
test "$(fdtget -t x "$dtb" "$msa" reg)" = '0 51900000 0 100000'
fdtget "$dtb" "$msa" no-map >/dev/null
test "$(fdtget "$dtb" "$wifi" clock-names)" = cxo_ref_clk_pin
rpmclk=$(fdtget "$dtb" "$rpm/clock-controller" phandle)
test "$(fdtget "$dtb" "$wifi" clocks)" = "$rpmclk 16"
read -ra irqs <<< "$(fdtget "$dtb" "$wifi" interrupts)"
test "${#irqs[@]}" -eq 36
for ((i=0; i<12; i++)); do
 test "${irqs[*]:3*i:3}" = "0 $((358+i)) 4"
done
for spec in vdd-0.8-cx-mx:8 vdd-1.8-xo:16 vdd-1.3-rfa:17 vdd-3.3-ch0:23; do
 check_link "$wifi" "${spec%:*}-supply" "$rpm/regulators-0/l${spec#*:}"
done
for spec in vddio:9 vddxo:16 vddrf:17 vddch0:23; do
 check_link "$bt" "${spec%:*}-supply" "$rpm/regulators-0/l${spec#*:}"
done
{
 echo 'WCN3990 DT links and IRQs checked. Firmware not loaded.'
 echo "Unverified MPSS firmware path: $(fdtget "$dtb" "$mpss" firmware-name)"
} | tee probe/wireless.txt
