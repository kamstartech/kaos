# SDM845 / Xiaomi Mi Mix 3 (perseus) Device-Tree Porting Analysis

**Source:** vendor 4.9 tree in `kernel/xiaomi/sdm845`  
**Target:** upstream `qcom-linux` 6.12 (`arm64-for-6.12` branch)  
**Analysis date:** 2026-06-18  
**References used:**
- `YaCodesDevelopment/mainline-xiaomi-perseus` (GitHub) – 5.12-era perseus DTS
- `edk2-porting/linux-snapdragon` `linux-rolling-stable` branch – 6.0-era perseus DTS/common DTSI

---

## 1. Vendor files identified

All relevant files are under:

```text
kernel/xiaomi/sdm845/arch/arm64/boot/dts/qcom/
```

### Core SoC / PMIC files

| File | Purpose |
|------|---------|
| `sdm845.dtsi` | Base SDM845 SoC description |
| `sdm845-v2.dtsi` | V2 SoC delta |
| `sdm845-v2.1.dtsi` | V2.1 SoC delta (includes `sdm845-v2.dtsi`) |
| `pm8998.dtsi` | PM8998 PMIC |
| `pmi8998.dtsi` | PMI8998 PMIC |
| `sdm845-pinctrl.dtsi` / `sdm845-pinctrl-overlay.dtsi` | Pin control |
| `sdm845-pmic-overlay.dtsi` | PMIC overlay nodes |
| `sdm845-regulator.dtsi` | Regulator definitions |
| `sdm845-sde-display.dtsi` | SDE/DSI display definitions |
| `sdm845-xiaomi-common.dtsi` | Xiaomi SDM845 common bits |
| `sdm845-xiaomi-sde-display.dtsi` | Xiaomi-specific DSI panels & supplies |

### Perseus board files

The perseus variants form a chained include tree:

```text
perseus-p0.dtsi
  ├── perseus-p1.dtsi  (includes p0)
  ├── perseus-p1_2.dtsi (includes p1)
  ├── perseus-p2.dtsi   (includes p1_2)
  ├── perseus-p3.dtsi   (includes p2)
  └── perseus-mp.dtsi   (includes p3)

Top-level .dts files (examples):
  perseus-p3-v2.1.dts
  perseus-mp-v2.1.dts
```

Pinctrl follows the same hierarchy:

```text
perseus-p0-pinctrl.dtsi
  ├── perseus-p1-pinctrl.dtsi
  ├── perseus-p1_2-pinctrl.dtsi
  ├── perseus-p2-pinctrl.dtsi
  ├── perseus-p3-pinctrl.dtsi
  └── perseus-mp-pinctrl.dtsi
```

The actual board content is in **`perseus-p0.dtsi`** and **`perseus-p0-pinctrl.dtsi`**; later variants only add USB-PHY tuning, fingerprint reset GPIO moves, etc.

---

## 2. Mainline `qcom-linux` 6.12 equivalents

Fetched from: `https://git.kernel.org/pub/scm/linux/kernel/git/qcom/linux.git` branch `arm64-for-6.12`

| Vendor file | Mainline 6.12 file | Status |
|-------------|-------------------|--------|
| `sdm845.dtsi` | `arch/arm64/boot/dts/qcom/sdm845.dtsi` | exists |
| `sdm845-v2.1.dtsi` | **none** (revision data lives in board `qcom,msm-id`) | needs migration |
| `pm8998.dtsi` | `arch/arm64/boot/dts/qcom/pm8998.dtsi` | exists, **heavily different bindings** |
| `pmi8998.dtsi` | `arch/arm64/boot/dts/qcom/pmi8998.dtsi` | exists, **heavily different bindings** |
| `sdm845-pinctrl*.dtsi` | consolidated into `sdm845.dtsi` (`&tlmm`) | use `&tlmm` |
| `sdm845-regulator.dtsi` | consolidated into `sdm845.dtsi` (`&apps_rsc regulators-*`) | use `&apps_rsc` |
| `sdm845-sde-display.dtsi` | **none** – mainline uses `&mdss`, `&mdss_dsi0`, panel DRM nodes | restructure |
| `sdm845-xiaomi-common.dtsi` | **none** | perseus-specific, must be created |
| `sdm845-xiaomi-sde-display.dtsi` | **none** | must be converted to DRM panel nodes |
| `perseus-*.dts*` | **none** | must be created |

Mainline already has other Xiaomi SDM845 boards for reference:

- `sdm845-xiaomi-polaris.dts`
- `sdm845-xiaomi-beryllium-common.dtsi`
- `sdm845-mtp.dts`

---

## 3. Diff summary

Run with `git diff --no-index --stat`:

```text
sdm845.dtsi     | 9989 ++++++++++----------
  => 5198 insertions(+), 4791 deletions(-)

pm8998.dtsi     |  306 ++++++---------------
  =>   87 insertions(+),  219 deletions(-)

pmi8998.dtsi    |  911 ++-------------------
  =>   56 insertions(+),  855 deletions(-)
```

**What the diffs mean:**

- `sdm845.dtsi` – essentially a complete rewrite: vendor uses downstream Qualcomm `qcom,msm-*` / `qcom,qpnp-*` drivers; mainline uses upstream `qcom,sdm845-*` drivers, `i2cN/spiN/uartN` labels, DRM display, `&apps_rsc` RPMh regulators, etc.
- `pm8998.dtsi` – PMIC bindings changed from `qcom,qpnp-*` to `qcom,pm8998-*` / `qcom,pm8941-*`; GPIO node renamed from `pinctrl@c000` to `gpio@c000`; regulators moved to `&apps_rsc`.
- `pmi8998.dtsi` – charger bindings changed from `qcom,qpnp-smb2` to `qcom,pmi8998-charger`; FG, haptics, Qnovo, SMB138x/parallel-charger, and flashlight subnodes are **absent** from mainline.

---

## 4. Important node-name mapping (vendor → mainline)

These are the label changes you will hit while converting `perseus-p0.dtsi`.

| Vendor label | Mainline 6.12 label | Notes |
|--------------|---------------------|-------|
| `qupv3_se3_i2c` | `i2c3` | NFC |
| `qupv3_se5_i2c` | `i2c5` | TAS2557 / smart PA |
| `qupv3_se10_i2c` | `i2c10` | IDT wireless charger |
| `qupv3_se14_i2c` | `i2c14` | Touchscreen (FTS) |
| `qupv3_se4_spi` | `spi4` | BCM4775 GPS |
| `qupv3_se8_spi` | `spi8` | (unused?) |
| `qupv3_se6_4uart` | `uart6` | Bluetooth (WCN3990) |
| `qupv3_se9_2uart` | `uart9` | Console/debug UART |
| `mdss_dsi0` | `mdss_dsi0` | same |
| `mdss_dsi_phy0` | `mdss_dsi0_phy` | |
| `mdss_mdp` | `mdss_mdp` | same |
| `sde_rscc`, `sde_wb` | **none** | SDE-specific; drop for DRM |
| `usb0` | `usb_1` | first DWC3 |
| `usb1` | `usb_2` | second DWC3 |
| `qusb_phy0` | `usb_1_hsphy` | HS PHY |
| `qusb_phy1` | `usb_2_hsphy` | |
| `usb_qmp_phy` | `usb_1_qmpphy` / `usb_2_qmpphy` | SS PHY |
| `ufshc_mem` | `ufs_mem_hc` | |
| `ufsphy_mem` | `ufs_mem_phy` | |
| `sdhc_2` | `sdhc_2` | same |
| `msm_gpu` | `gpu` | |
| `gmu` | `gmu` | |
| `ipa_hw` | `ipa` | |
| `mss_pil` | `mss_pil` | |
| `venus` | `venus` | |
| `adsp_pas` | `adsp_pas` | |
| `cdsp_pas` | `cdsp_pas` | |
| `wifi` | `wifi` | |
| `pm8998_gpios` | `pm8998_gpios` | same spelling |
| `pm8998_vadc` | `pm8998_adc` | |
| `pm8998_adc_tm` | `pm8998_adc_tm` | same |
| `pmi8998_gpios` | `pmi8998_gpios` | same |
| `pmi8998_rradc` | `pmi8998_rradc` | same |
| `pmi8998_charger` | `pmi8998_charger` | same |
| `pmi8998_fg` | **none** | fuel gauge missing in mainline |
| `pmi8998_haptics` | **none** | haptics missing in mainline |
| `pmi8998_pdphy` | **none** | USB-PD extcon missing |
| `pmi8998_switch2` | **none** | flash/IR LED switch |
| `labibb` | `lab` / `ibb` | under `pmi8998` LSID1 |
| `clock_rpmh` | `rpmhcc` | |

**Regulator label migration (PM8998 RPMh):**

| Vendor | Mainline |
|--------|----------|
| `pm8998_l1` | `vreg_l1a_0p875` |
| `pm8998_l2` | `vreg_l2a_1p2` |
| `pm8998_l7` | `vreg_l7a_1p8` |
| `pm8998_l12` | `vreg_l12a_1p8` |
| `pm8998_l13` | `vreg_l13a_2p95` |
| `pm8998_l14` | `vreg_l14a_1p88` |
| `pm8998_l17` | `vreg_l17a_1p3` |
| `pm8998_l20` | `vreg_l20a_2p95` |
| `pm8998_l21` | `vreg_l21a_2p95` |
| `pm8998_l25` | `vreg_l25a_3p3` |
| `pm8998_l26` | `vreg_l26a_1p2` |
| `pm8998_l28` | `vreg_l28a_3p0` |
| `pm8998_s3` | `vreg_s3a_1p35` |
| `pm8998_s4` | `vreg_s4a_1p8` (fixed regulator) |
| `pm8998_s5` | `vreg_s5a_2p04` |

---

## 5. Porting checklist

### 5.1 New board DTS files to create

- [ ] `arch/arm64/boot/dts/qcom/sdm845-xiaomi-perseus.dts`
  - `model = "Xiaomi MIX 3";` (or per variant)
  - `compatible = "xiaomi,perseus", "qcom,sdm845-mtp", "qcom,sdm845";`
  - `qcom,msm-id = <0x141 0x20001>;`  (= 321, 0x20001, matching vendor V2.1)
  - `qcom,board-id = <0x63 0>;` (= 93, matching vendor `perseus-p3-v2.1`)
  - aliases: `serial0 = &uart9;`
  - chosen: `stdout-path = "serial0:115200n8";`
- [ ] Optional `sdm845-xiaomi-perseus-common.dtsi` if multiple variants are needed
- [ ] Add new DTS to `arch/arm64/boot/dts/qcom/Makefile`

### 5.2 SoC-level includes

- [ ] Include `sdm845.dtsi`, `pm8998.dtsi`, `pmi8998.dtsi`, `pm8005.dtsi`
- [ ] Do **not** include vendor `sdm845-v2.1.dtsi`; encode the revision via `qcom,msm-id`
- [ ] Delete and redefine mainline default reserved-memory regions to perseus addresses (see 6.0 reference)

### 5.3 Regulators

- [ ] Add `vph_pwr` fixed regulator
- [ ] Add `vreg_s4a_1p8` fixed regulator for PM8998 S4
- [ ] Populate `&apps_rsc regulators-0` with `qcom,pm8998-rpmh-regulators`
- [ ] Populate `&apps_rsc regulators-1` with `qcom,pmi8998-rpmh-regulators` (BOB)
- [ ] Populate `&apps_rsc regulators-2` with `qcom,pm8005-rpmh-regulators`
- [ ] Set perseus-specific voltages:
  - `vreg_l14a_1p88` min/max 1.8–2.0 V (display/TOUCH)
  - `vreg_l28a_3p0` 3.3 V (touch AVDD)
  - `vreg_l20a_2p95` ~2.95 V (UFS VCC)
  - etc.
- [ ] Add board fixed regulators:
  - `disp_vci_vreg` → GPIO 99
  - `disp_vddio_vreg` → GPIO 79
  - `fp_vdd_vreg` → GPIO 50

### 5.4 PMIC nodes

- [ ] `&pm8998_gpios` – volume-up on GPIO 6
- [ ] `&pm8998_pon` – pwrkey; optional resin for volume-down if wired
- [ ] `&pm8998_adc` – channels for `vph_pwr`, `vcoin`, `xo_therm`, `cam_therm*`, `pa_therm*`, `quiet_therm`
- [ ] `&pm8998_adc_tm` – thermal zones (mainline syntax differs from vendor)
- [ ] `&pmi8998_charger` – enable and add `usb-plugin`, `bat-ov`, etc. interrupts
- [ ] `&pmi8998_lpg` – white LED
- [ ] `&lab` / `&ibb` – display bias supplies, enable with `regulator-min/max-microvolt`
- [ ] ⚠️ `pmi8998_fg` – **missing in mainline**; must port driver or drop fuel-gauge
- [ ] ⚠️ `pmi8998_haptics` – **missing in mainline**; must port driver or drop haptics
- [ ] ⚠️ `pmi8998_pdphy` / USB-PD extcon – **missing**; use `dr_mode = "peripheral"` as workaround

### 5.5 CPU / interconnect / firmware

- [ ] Enable `&adsp_pas`, `&cdsp_pas`, `&venus`, `&mss_pil`, `&ipa`
- [ ] Set firmware paths to `qcom/sdm845/perseus/*.mbn`
- [ ] Enable `&gmu`, `&gpu` with `zap-shader` memory region and firmware
- [ ] `&gcc` protected clocks list
- [ ] Remove/delete vendor `&firmware { android { vbmeta {} } }` node; mainline `firmware` only has `scm`

### 5.6 Storage

- [ ] `&ufs_mem_hc` – enable, `reset-gpios = <&tlmm 150 GPIO_ACTIVE_LOW>`, `vcc-supply = <&vreg_l20a_2p95>`
- [ ] `&ufs_mem_phy` – enable, `vdda-phy-supply`, `vdda-pll-supply`
- [ ] `&sdhc_2` – enable for microSD if desired (vendor has it disabled)

### 5.7 USB

- [ ] Use `&usb_1` as primary USB2-only port
- [ ] `&usb_1_dwc3`: `dr_mode = "peripheral"`, `maximum-speed = "high-speed"`, remove SS phy
- [ ] `&usb_1_hsphy`: set supplies and tuning values
- [ ] `&usb_1_qmpphy`: can be left disabled or status okay with supplies
- [ ] Port vendor `qcom,qusb-phy-init-seq` values to mainline `qcom,hstx-trim-value`, `qcom,preemphasis-level`, etc.

### 5.8 UART / Bluetooth

- [ ] `&uart9` – console, status okay
- [ ] `&uart6` – Bluetooth, status okay
  - child node `bluetooth { compatible = "qcom,wcn3990-bt"; ... }`
  - supplies: `vddio`, `vddxo`, `vddrf`, `vddch0`
  - firmware-name path
- [ ] Add `qup_uart6_4pin` and `qup_uart9_default` pinctrl overrides

### 5.9 I2C / SPI / GPIO peripherals

- [ ] `&i2c5` – TAS2557 smart PA
  - ⚠️ `ti,tas2557` driver is **not in mainline**; port or replace audio path
- [ ] `&i2c14` – FTS touchscreen
  - ⚠️ `st,fts` / `focaltech,focal` driver is **not in mainline 6.12**; port from postmarketOS/mainline-xiaomi-perseus
- [ ] `&i2c10` – IDT P9220 wireless charging
  - ⚠️ driver missing in mainline
- [ ] `&i2c3` – NXP NFC `qcom,nq-nci`
  - ⚠️ may need driver port
- [ ] `&spi4` – BCM4775 GPS
  - ⚠️ driver missing in mainline
- [ ] GPIO keys: volume-up (`pm8998_gpios 6`), AI key (`tlmm 44`)
- [ ] Fingerprint: FPC1020 / Goodix
  - ⚠️ drivers missing; likely userspace-only for first bring-up

### 5.10 Display / DRM

- [ ] Drop all vendor `qcom,dsi-display` nodes and `dsi_*_panel_pwr_supply` blocks
- [ ] Use mainline DRM path:
  - `&mdss` status okay
  - `&mdss_mdp` status okay
  - `&mdss_dsi0` with child `panel@0`
  - `&mdss_dsi0_out` ↔ `panel_in` endpoint
  - `&mdss_dsi0_phy` status okay
- [ ] Panel compatible:
  - 6.0 reference uses `"samsung,fhd-ea8076"`
  - verify `drm/panel-samsung-ea8076` is present in target kernel; otherwise port panel driver + DT bindings
- [ ] Add `sde_dsi_active`, `sde_dsi_suspend`, `sde_te_active`, `sde_te_suspend` pinctrl under `&tlmm`
- [ ] Remove vendor `&mdss_mdp { connectors = <&sde_rscc &sde_wb>; }` – SDE-specific

### 5.11 Audio

- [ ] Include `sdm845-wcd9340.dtsi`
- [ ] Configure `&sound` / `&q6afe` / `&q6asm` DAI links
- [ ] TAS2557 on `&i2c5` as codec DAI if driver is available

### 5.12 Pin control

- [ ] Move all perseus pinctrl into `&tlmm { ... }` in the new board DTS
- [ ] Use mainline pinctrl state labels:
  - `qup_i2c5_default`, `qup_i2c14_default`, etc.
  - `qup_spi4_default`, `qup_spi8_default`
  - `qup_uart6_4pin`, `qup_uart9_default`
  - `sdc2_clk`, `sdc2_cmd`, `sdc2_data`, `sd_card_det_n`
- [ ] PM8998 GPIO pinctrl: use `&pm8998_gpios { volume_up_gpio { ... } }`
- [ ] Reserve `gpio-reserved-ranges = <0 4>, <81 4>;`

### 5.13 Thermal

- [ ] Convert vendor `thermal_zones { xo_therm, cam_therm0/1, pa_therm0/1, quiet_therm }` to mainline `thermal-zones` syntax using `&pm8998_adc_tm`

### 5.14 Camera

- [ ] Vendor camera-sensor includes (`perseus-p0-camera-sensor-mtp.dtsi`) use downstream camera stack
- [ ] Mainline SDM845 camera support is limited; camera bring-up is a separate workstream

---

## 6. What is missing entirely in mainline (must be created from references)

| Feature | Mainline status | Reference source |
|---------|-----------------|------------------|
| Perseus board DTS/DTSI | none | edk2 6.0 / YaCodes 5.12 |
| Samsung EA8076 panel driver | verify; may need port | edk2 6.0 |
| Focaltech FTS touchscreen driver | not in 6.12 | postmarketOS patches / vendor |
| TAS2557 codec driver | not in mainline | vendor |
| PMI8998 fuel gauge (`pmi8998_fg`) | not in mainline | vendor / 6.0 reference |
| PMI8998 haptics (`pmi8998_haptics`) | not in mainline | vendor / 6.0 reference |
| IDT P9220 wireless charger | not in mainline | vendor |
| BCM4775 GPS | not in mainline | vendor |
| NQ-NCI NFC driver | verify; may need port | vendor |
| Fingerprint drivers (FPC/Goodix) | not in mainline | vendor |
| SMB1355 parallel charger | not in mainline | vendor |
| Qnovo / `pmi8998_pdphy` | not in mainline | vendor |
| Flash LED / IRIS switch | not in mainline | vendor |

**Recommended starting point:** copy `edk2-porting/linux-snapdragon` `sdm845-xiaomi-perseus.dts` + `sdm845-xiaomi-common.dtsi` into the new tree, then:

1. Update `pm8998_gpio` → `pm8998_gpios`
2. Remove or stub `&pmi8998_fg`, `&pmi8998_haptics`
3. Rebase regulator voltages on `sdm845-mtp.dts`
4. Replace the SDE display block with the DRM panel node from the 6.0 reference
5. Add/verify firmware paths under `qcom/sdm845/perseus/`

---

## 7. Recommended next steps

1. Create `arch/arm64/boot/dts/qcom/sdm845-xiaomi-perseus.dts` based on the edk2 6.0 reference.
2. Build only the DTB with `make ARCH=arm64 sdm845-xiaomi-perseus.dtb` to iterate on syntax errors.
3. Bring up in order: regulators → UART console → UFS → USB → DRM display → touchscreen.
4. Port or disable missing PMIC/drivers (`pmi8998_fg`, `pmi8998_haptics`, TAS2557, FTS) one at a time.
5. Use the 5.12 YaCodes reference for memory-region addresses and the 6.0 edk2 reference for mainline-style node bindings.
