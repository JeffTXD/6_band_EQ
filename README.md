# 6 Band EQ for Daisy Seed

A 6-band graphic EQ running on the Electro-Smith Daisy Seed.

## Band Layout
| Band | Type       | Frequency | Q     | Control       |
|------|------------|-----------|-------|---------------|
| 0    | Low Shelf  | 100 Hz    | 0.707 | ADC Pin 16    |
| 1    | Peak       | 200 Hz    | 1.4   | ADC Pin 17    |
| 2    | Peak       | 400 Hz    | 1.4   | ADC Pin 18    |
| 3    | Peak       | 800 Hz    | 1.4   | ADC Pin 19    |
| 4    | Peak       | 1600 Hz   | 1.4   | ADC Pin 20    |
| 5    | High Shelf | 3200 Hz   | 0.707 | ADC Pin 21    |

## Flashing the Binary
1. Open Chrome or Edge and go to https://electro-smith.github.io/Programmer/
2. Put your Daisy Seed into bootloader mode — hold BOOT, press RESET, release BOOT
3. Click Connect and select the Daisy DFU device
4. Click Choose File and select `release/6_band_EQ.bin`
5. Click Program, then press RESET when done

## Building from Source
Requires libDaisy and DaisySP. See the build instructions in the comments
at the top of `6_band_EQ.cpp`.
```

---

## Step 3 — Update your .gitignore

Change it so the `build/` folder is still ignored but `release/` is tracked:
```
build/
*.o
*.d
*.map
*.lst