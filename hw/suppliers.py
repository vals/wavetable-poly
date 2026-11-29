"""Supplier part numbers for the parts the board maker fits, keyed by (value, footprint).
Each entry is (JLCPCB/LCSC number, maker and part number, what it is, range) and was read off
the supplier's own page, jlcpcb.com/partdetail/<number>, on 2026-11-09: maker's part number,
value, rating and package as given there. "basic" and "extended" are that page's label; parts
outside the basic range may cost extra to have fitted. Stock is not shown on those pages and
was not checked: look again when ordering.

Where the part differs from what the schematic first named:
  Schottky   the schematic named NSR1020MW2T3G (20 V, 1 A), which the search did not find at
             this supplier; B5819WS is 40 V, 1 A in the same SOD-323 package.
  TL072      ST's TL072CDT in place of TI's TL072CDR: the same part from another maker.
  1n         C0G rather than the basic-range X7R (C1588): these two set the CV inputs' filter
             corner and sit at an op-amp input, where a stable, non-microphonic type is worth it.
  ferrite    the basic-range one (C1002) is rated 200 mA, too close to the +12 V rail's
             estimated 160 mA; this one is rated 1 A.
  H11L1S     Everlight's H11L1S(TA); its pinout and recommended pads were checked against our
             footprint in Everlight's datasheet DPC-0000022 rev 7.
  3R3        changed on 2026-11-10, when stock was first looked at: the 125 mW part chosen
             first (UNI-ROYAL 0805W8F330KT5E, C16257) had 18 in stock and an order needs 20.
             Vishay's CRCW0805-HP is the same value and size, had 6,451 in stock, and is rated
             500 mW; R1 and R2 each dissipate about 74 mW at the estimated 150 mA, which was
             59% of the first part's rating. A like-for-like 125 mW part that was in stock
             (19,055) is FH RS-05L3R30FT, C139890."""

JLC = {
    ("100n", "C_0603_1608Metric"): ("C14663", "YAGEO CC0603KRX7R9BB104", "100 nF 50 V X7R", "basic"),
    ("10u", "C_1206_3216Metric"): ("C13585", "Samsung CL31A106KBHNNNE", "10 uF 50 V X5R", "basic"),
    ("100u", "CP_Elec_6.3x7.7"): ("C82003", "CX RVT1E101M0607VG", "100 uF 25 V, 6.3 x 7.7 mm, 105 C", "extended"),
    ("1u", "C_0603_1608Metric"): ("C15849", "Samsung CL10A105KB8NNNC", "1 uF 50 V X5R", "basic"),
    ("10n", "C_0603_1608Metric"): ("C57112", "FH 0603B103K500NT", "10 nF 50 V X7R", "basic"),
    ("1n", "C_0603_1608Metric"): ("C1636", "FH 0603CG102J500NT", "1 nF 50 V C0G 5%", "extended"),
    ("22p", "C_0603_1608Metric"): ("C1653", "Samsung CL10C220JB8NNNC", "22 pF 50 V C0G 5%", "basic"),
    ("Schottky 1A", "D_SOD-323"): ("C64886", "MDD B5819WS", "Schottky 40 V 1 A", "extended"),
    ("600R@100MHz", "L_0603_1608Metric"): ("C139183", "FH CBW160808U601T", "600 ohm at 100 MHz, 1 A, 0.3 ohm", "extended"),
    ("3R3", "R_0805_2012Metric"): ("C313912", "Vishay CRCW08053R30FKEAHP", "3.3 ohm 1% 500 mW", "extended"),
    ("2k", "R_0603_1608Metric"): ("C22975", "UNI-ROYAL 0603WAF2001T5E", "2 k 1%", "basic"),
    ("220R", "R_0603_1608Metric"): ("C22962", "UNI-ROYAL 0603WAF2200T5E", "220 ohm 1%", "basic"),
    ("270R", "R_0603_1608Metric"): ("C22966", "UNI-ROYAL 0603WAF2700T5E", "270 ohm 1%", "basic"),
    ("47R", "R_0603_1608Metric"): ("C23182", "UNI-ROYAL 0603WAF470JT5E", "47 ohm 1%", "basic"),
    ("100k", "R_0603_1608Metric"): ("C25803", "UNI-ROYAL 0603WAF1003T5E", "100 k 1%", "basic"),
    ("200k", "R_0603_1608Metric"): ("C25811", "UNI-ROYAL 0603WAF2003T5E", "200 k 1%", "basic"),
    ("33k", "R_0603_1608Metric"): ("C4216", "UNI-ROYAL 0603WAF3302T5E", "33 k 1%", "basic"),
    ("22k", "R_0603_1608Metric"): ("C31850", "UNI-ROYAL 0603WAF2202T5E", "22 k 1%", "basic"),
    ("82k", "R_0603_1608Metric"): ("C23254", "UNI-ROYAL 0603WAF8202T5E", "82 k 1%", "basic"),
    ("1k", "R_0603_1608Metric"): ("C21190", "UNI-ROYAL 0603WAF1001T5E", "1 k 1%", "basic"),
    ("TL072", "SOIC-8_3.9x4.9mm_P1.27mm"): ("C6961", "ST TL072CDT", "dual JFET-input op-amp, SO-8", "basic"),
    ("MCP6002", "SOIC-8_3.9x4.9mm_P1.27mm"): ("C7377", "Microchip MCP6002T-I/SN", "dual rail-to-rail op-amp, SOIC-8", "extended"),
    ("H11L1S", "SMDIP-6_W9.53mm"): ("C78589", "Everlight H11L1S(TA)", "Schmitt-trigger optocoupler, surface-mount 6-pin", "extended"),
    ("LM4040 10V", "SOT-23"): ("C201738", "TI LM4040C10IDBZR", "10 V shunt reference 0.5%, SOT-23", "extended"),
}
