# Sourced by android-check. Verify links in the compiled DTB, not source labels.
for sym in cci_probe camss_probe sm6225_resources s5kjn1_probe gc08a3_probe wl2866d_probe \
 sm8250_platform_probe qcom_swrm_probe wcd937x_probe wcd9370_probe \
 rx_macro_probe tx_macro_probe va_macro_probe qcom_pdm_probe qcom_rmtfs_mem_probe ipa_probe rmnet_newlink; do
 grep -E " [tTrRdD] $sym$" verify-symbols.txt | tee -a probe/symbols.txt
done
for opt in V4L2_CCI_I2C MEDIA_CONTROLLER SND_SOC_QDSP6 SND_SOC_WCD937X QRTR_SMD QCOM_QMI_HELPERS; do
 grep -qx "CONFIG_$opt=y" .config
done

expect_prop() {
 local value
 value=$(fdtget "$dtb" "$1" "$2")
 if [[ $value != "$3" ]]; then
  echo "$1 $2 expected '$3', found '$value'" >&2
  exit 1
 fi
}
phandle() { fdtget "$dtb" "$1" phandle; }

# Deliberately separate from the default, packaged SM5602 description.
cci=/soc@0/cci@5c1b000
camss=/soc@0/camss@5c11000
expect_prop "$cci" status disabled
expect_prop "$camss" status disabled
make qcom/sm6225-xiaomi-spes-camera.dtb
(
 dtb=arch/arm64/boot/dts/qcom/sm6225-xiaomi-spes-camera.dtb
 sensor=$cci/i2c-bus@0/camera@10
 pmic=/soc@0/geniqup@4ac0000/i2c@4a84000/pmic@28
 src=$sensor/port/endpoint
 sink=$camss/ports/port@0/endpoint
 expect_prop / compatible 'xiaomi,spes qcom,sm6225'
 check_node cci@5c1b000 'qcom,sm6225-cci qcom,msm8996-cci'
 check_node camss@5c11000 qcom,sm6225-camss
 check_compat "$sensor" samsung,s5kjn1
 check_compat "$pmic" ovti,wl2866d
 expect_prop "$sensor" reg 16
 expect_prop "$sensor" assigned-clock-rates 24000000
 expect_prop "$sensor" reset-gpios "$(phandle /soc@0/pinctrl@500000) 18 1"
 expect_prop "$pmic" enable-gpios "$(phandle /soc@0/pinctrl@500000) 26 0"
 expect_prop "$src" link-frequencies '0 700000000'
 expect_prop "$camss" power-domain-names 'mx cx top'
 expect_prop "$camss" interconnect-names 'ahb hf_mnoc sf_mnoc'
 check_link "$src" remote-endpoint "$sink"
 check_link "$sink" remote-endpoint "$src"
 for ep in "$src" "$sink"; do expect_prop "$ep" data-lanes '1 2 3 4'; done
 for spec in vdda:avdd1 vddd:dvdd2 afvdd:avdd2; do
  rail=$pmic/regulators/${spec#*:}
  check_link "$sensor" "${spec%:*}-supply" "$rail"
  voltage=2800000
  if [[ $spec == vddd:* ]]; then voltage=1050000; fi
  expect_prop "$rail" regulator-min-microvolt "$voltage"
  expect_prop "$rail" regulator-max-microvolt "$voltage"
 done
 echo 'S5KJN1 candidate only. No sensor or PMIC was powered.' | tee probe/camera.txt
)

adsp=/soc@0/remoteproc@a400000
check_node remoteproc@a400000 qcom,sm6115-adsp-pas
check_link "$adsp" memory-region /reserved-memory/memory@53800000
check_compat "$adsp/glink-edge/apr" qcom,apr-v2
expect_prop "$adsp/glink-edge/apr" qcom,glink-channels apr_audio_svc
expect_prop "$adsp/glink-edge/apr/service@3" qcom,protection-domain 'avs/audio msm/adsp/audio_pd'
check_compat /sound qcom,qrb4210-rb2-sndcard
check_compat /codec qcom,wcd9370-codec
expect_prop /codec reset-gpios "$(phandle /soc@0/pinctrl@500000) 92 1"
check_link /codec vdd-rxtx-supply "$rpm/regulators-0/l9"
check_link /codec vdd-px-supply "$rpm/regulators-0/l9"
check_link /codec vdd-buck-supply "$rpm/regulators-0/l14"
check_node codec@a730000 qcom,sm6115-lpass-va-macro
for dir in rx tx; do
 if [[ $dir == rx ]]; then
  swr=/soc@0/soundwire@a610000; dev=4; index=0; macro=codec@a600000; link=playback
 else
  swr=/soc@0/soundwire@a740000; dev=3; index=1; macro=codec@a620000; link=capture
 fi
 check_node "$macro" "qcom,sm6115-lpass-$dir-macro"
 check_compat "$swr" qcom,soundwire-v1.6.0
 check_link /codec "qcom,$dir-device" "$swr/codec@0,$dev"
 check_link "$swr" clocks "/soc@0/$macro"
 expect_prop "/sound/wcd-$link-dai-link/codec" sound-dai \
  "$(phandle /codec) $index $(phandle "$swr") 0 $(phandle "/soc@0/$macro") 0"
done
if fdtget "$dtb" /sound aux-devs >/dev/null 2>&1; then
 echo "Unconfirmed amplifiers must not block WCD9370 probe" >&2
 exit 1
fi
for spec in 58:106 5B:35; do
 addr=${spec%:*}
 amp=/soc@0/geniqup@4ac0000/i2c@4a84000/aw87xxx_pa_$addr@${addr,,}
 check_compat "$amp" awinic,aw87xxx_pa
 expect_prop "$amp" status disabled
 expect_prop "$amp" reset-gpio "$(phandle /soc@0/pinctrl@500000) ${spec#*:} 0"
done
{
 echo "Unverified ADSP firmware: $(fdtget "$dtb" "$adsp" firmware-name)"
 echo "AW87xxx addresses and reset GPIOs checked. Amplifier model and profile unknown."
} | tee probe/audio.txt

rmtfs=/reserved-memory/memory@89b01000
check_compat "$rmtfs" qcom,rmtfs-mem
expect_prop "$rmtfs" qcom,client-id 1
expect_prop "$rmtfs" qcom,vmid '15 43'
test "$(fdtget -t x "$dtb" "$rmtfs" reg)" = '0 89b01000 0 300000'
fdtget "$dtb" "$rmtfs" no-map >/dev/null
ipa=/soc@0/ipa@5800000
check_node ipa@5800000 qcom,sc7180-ipa
check_link "$mpss" memory-region /reserved-memory/memory@4ab00000
check_link "$ipa" memory-region /reserved-memory/memory@56600000
expect_prop "$mpss/glink-edge" label mpss
expect_prop "$mpss/glink-edge" qcom,remote-pid 1
expect_prop /smp2p-mpss qcom,remote-pid 1
expect_prop "$mpss" qcom,smem-states "$(phandle /smp2p-mpss/master-kernel) 0"
expect_prop "$ipa" reg-names 'ipa-reg ipa-shared gsi'
expect_prop "$ipa" interconnect-names 'memory imem config'
expect_prop "$ipa" qcom,gsi-loader self
read -ra irq_cells <<< "$(fdtget "$dtb" "$ipa" interrupts-extended)"
test "${#irq_cells[@]}" -eq 14
test "${irq_cells[*]:1:3}" = '0 257 4'
test "${irq_cells[*]:5:3}" = '0 259 4'
state=$(phandle /smp2p-mpss/ipa-ap-to-modem)
expect_prop "$ipa" qcom,smem-states "$state 0 $state 1"
{
 echo "Unverified MPSS firmware: $(fdtget "$dtb" "$mpss" firmware-name)"
 echo "Unverified IPA firmware: $(fdtget "$dtb" "$ipa" firmware-name)"
 echo 'No physical SIM, LTE registration or data session tested.'
} | tee probe/cellular.txt
