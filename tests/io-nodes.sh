# Sourced after selecting the DTB and creating probe/.
check_node() {
 local path=/soc@0/$1
 test "$(fdtget "$dtb" "$path" status)" = okay
 test "$(fdtget "$dtb" "$path" compatible)" = "$2"
 echo "$path $2" | tee -a probe/nodes.txt
}
check_node ufshc@4804000 'qcom,sm6115-ufshc qcom,ufshc jedec,ufs-2.0'
check_node phy@4807000 qcom,sm6225-qmp-ufs-phy
check_node usb@4ef8800 'qcom,sm6115-dwc3 qcom,dwc3'
check_node phy@1613000 'qcom,sm6375-usb-hs-phy qcom,usb-snps-hs-7nm-phy'
usb=/soc@0/usb@4ef8800/usb@4e00000
test "$(fdtget "$dtb" "$usb" maximum-speed)" = high-speed
test "$(fdtget "$dtb" "$usb" phys)" = "$(fdtget "$dtb" /soc@0/phy@1613000 phandle)"
test "$(fdtget "$dtb" /soc@0/ufshc@4804000 phys)" = "$(fdtget "$dtb" /soc@0/phy@4807000 phandle)"
"${CROSS_COMPILE}nm" vmlinux > verify-symbols.txt
for sym in gcc_sm6225_probe sm6225_tlmm_probe ufs_qcom_probe qmp_ufs_probe dwc3_qcom_probe qcom_snps_hsphy_probe; do
 grep -E " [tT] $sym$" verify-symbols.txt | tee -a probe/symbols.txt
done
