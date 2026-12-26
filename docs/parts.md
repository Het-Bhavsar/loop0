# Parts made by others

Everything designed for LOOPØ is open: schematics, layouts, case, firmware and documents. The chips are ordinary catalogue parts. Their insides are
not open, but each has a public datasheet. This page lists the chips. **Every part with its order code, passives too: [parts list](../hardware/parts-list.md).**

## Main board

| Ref | Job | Maker | Part | Datasheet |
|---|---|---|---|---|
| U1 | Processor and Bluetooth radio | Ambiq | AMA4B2KP-KXR | [maker](https://contentportal.ambiq.com/documents/20123/388410/Apollo4-Blue-Plus-SoC-Datasheet.pdf) |
| U3 | Motion | TDK InvenSense | ICM-45686 | [shop page with the PDF](https://www.lcsc.com/product-detail/C22459454.html) |
| U5 | Watchdog logic | Renesas | SLG46826V | [maker](https://www.renesas.com/en/document/dst/slg46826-datasheet) |
| U6 | NOR flash | Winbond | W25Q64JWUUIQ | [shop page with the PDF](https://www.lcsc.com/product-detail/C6604692.html) |
| U7 | NAND flash | Micron | MT29F4G01ABBFDWB-IT:F | [shop page with the PDF](https://www.lcsc.com/product-detail/C20511638.html) |
| U8 | Charger | Texas Instruments | BQ21061YFPR | [maker](https://www.ti.com/lit/gpn/bq21061) |
| U9 | 1.8 V supply | Texas Instruments | TPS62743YFPR | [maker](https://www.ti.com/lit/gpn/tps62743) |
| U10 | LED supply | Texas Instruments | TPS63900DSKR | [maker](https://www.ti.com/lit/gpn/tps63900) |
| U11 | Cell gauge | Analog Devices | MAX17048G+T10 | [shop page with the PDF](https://www.lcsc.com/product-detail/C2682616.html) |
| U12 | Motor driver | Texas Instruments | DRV2605LYZFR | [maker](https://www.ti.com/lit/gpn/drv2605l) |
| U13 | Light driver | Texas Instruments | LP5562TMX | [maker](https://www.ti.com/lit/gpn/lp5562) |
| U14, U16 | Load switches | Texas Instruments | TPS22916CNYFPR | [maker](https://www.ti.com/lit/gpn/tps22916) |
| U15 | Cell protection | ALLPOWER | AP6683 | [shop page with the PDF](https://www.lcsc.com/product-detail/C2849565.html) |
| U17 | Quiet 1.8 V for the radio's clock | Texas Instruments | TPS7A0218PYCHR | [maker](https://www.ti.com/lit/gpn/tps7a02) |
| D5 | Surge protection on the finger pad | MCC | ESDPLC5V0AE2 | [shop page with the PDF](https://www.lcsc.com/product-detail/C3707651.html) |

## Sensor board

| Ref | Job | Maker | Part | Datasheet |
|---|---|---|---|---|
| U2 | Light, ECG and touch | Analog Devices | ADPD4100BCBZR7 | [maker](https://www.analog.com/media/en/technical-documentation/data-sheets/adpd4100-4101.pdf) |
| U4 | Skin temperature | ams | AS6221-AWLT-L | [shop page with the PDF](https://www.lcsc.com/product-detail/C3663179.html) |
| U17 | 5 V regulator behind the coil | onsemi | NCP730BMT500TBG | [maker](https://www.onsemi.com/pdf/datasheet/ncp730-d.pdf) |
| D1 to D4 | Rectifier behind the coil | Nexperia | PMEG2005ELD | [shop page with the PDF](https://www.lcsc.com/product-detail/C458210.html) |
| ESD1, ESD2 | Surge protection | Texas Instruments | TPD4E05U06DQAR | [maker](https://www.ti.com/lit/gpn/tpd4e05u06) |
| PD1 to PD4 | Photodiodes | ams OSRAM | SFH 2703 | [shop page with the PDF](https://www.lcsc.com/product-detail/C5174809.html) |
| LED1, LED3, LED5 | Green LEDs | Xinglight | XL-1608UGC-04 | [shop page with the PDF](https://www.lcsc.com/product-detail/C965804.html) |
| LED2 | Red LED | Chongtian | CT-1608UR660C | [shop page with the PDF](https://www.lcsc.com/product-detail/C53191410.html) |
| LED4 | Infrared LED | Xinglight | XL-1608IRC940 | [shop page with the PDF](https://www.lcsc.com/product-detail/C965886.html) |
| M1 | Motor | Vybronics | VG0832013D | [maker](https://www.vybronics.com/wp-content/uploads/datasheet-files/Vybronics-VG0832013D-datasheet.pdf) |

## Charger pack

| Ref | Job | Maker | Part | Datasheet |
|---|---|---|---|---|
| U1 | Wireless transmitter, 13.56 MHz | STMicroelectronics | ST25R3916B-AQWT | [maker](https://www.st.com/resource/en/datasheet/st25r3916b.pdf) |
| U2 | Cell charger | TOPPOWER | TP4056-42-ESOP8 | [shop page with the PDF](https://www.lcsc.com/product-detail/C16581.html) |
| U3 | 5 V boost | Texas Instruments | TPS61023DRLR | [maker](https://www.ti.com/lit/gpn/tps61023) |
| U4 | Controller | WCH | CH32V003F4U6 | [maker](https://www.wch-ic.com/downloads/CH32V003DS0_PDF.html) |
| U5 | Cell protection | PUOLOP | DW01A | [shop page with the PDF](https://www.lcsc.com/product-detail/C351410.html) |
| Q1 | Protection switch | TECH PUBLIC | FS8205A | [shop page with the PDF](https://www.lcsc.com/product-detail/C2830320.html) |

## Batteries, ferrite, and the pack's temperature sensor

Bought apart from the boards.

| Where | Part | Facts from the maker |
|---|---|---|
| Band | [LiPol LP402020](https://www.lipobatteries.net/product/3-7v-hot-selling-standard-lipo-batteries-lp402020-120mah-0-444wh/) | 120 mAh, 4.0 × 20 × 21 mm, protection board, 60 mA charging at most. The page shows no certificate: ask for UN 38.3 and IEC 62133 |
| Band, second source | [DNK 402020](https://www.fpbattery.com/wp-content/uploads/2024/05/fpbattery-402020-3.7V-120mAh-Lithium-Polymer-Battery-Specification.pdf) | 120 mAh, 60 mA at most. May be 23 mm long, and the pod has 22.5: measure it first |
| Charger pack | [LiPol LP602040](https://www.li-polymer-battery.com/wp-content/uploads/2021/03/LP602040-Datasheet.pdf) | 450 mAh, 6.0 × 20 × 40 mm, protection board, 225 mA charging at most, "IEC 62133 compliant" |
| Band, behind the coil | [Würth 3641014](https://www.we-online.com/components/products/datasheet/3641014.pdf) ferrite sheet, 0.14 mm | Cut 11.4 × 20.5 mm |
| Pack, behind the coil | [Würth 364105](https://www.we-online.com/components/products/datasheet/364105.pdf) ferrite sheet, 0.5 mm | Cut 25.0 × 18.2 mm |
| Pack, RT1 | [MF52A103F3950](https://www.lcsc.com/product-detail/C13879.html), 10 k bead on wires | Solder it to the pads of RT1 and tape it to the cell. A chip on the board would measure the board |

Never use a swollen or damaged cell, and none of the shop cells with 300 mAh and more on a 20 × 20 × 4 mm case: that cannot be true.
