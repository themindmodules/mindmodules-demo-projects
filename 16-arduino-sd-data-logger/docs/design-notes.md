# Design notes

The numbers here are worked out on paper. None of them have been measured on a real build yet.
The test plan has the steps to check them.

## 1. What actually happens when you write to an SD card

The Arduino SD library keeps one 512 byte block of the card in RAM. `file.write()` copies your
bytes into that block. Nothing reaches the card until the block is full, or until you call
`flush()` or `close()`.

`flush()` does two things:

1. Writes the current data block to the card.
2. Updates the file's directory entry, which holds the file size.

The second step is the important one. If the power goes before a flush, the data blocks may be on
the card but the directory still says the file is shorter. A PC will only show you the old length.
Worse, if the power goes in the middle of writing the directory or the FAT, the file system itself
can end up inconsistent and a PC may ask to repair the card.

So the rules this sketch follows are:

- Keep the file open while logging (opening and closing for every line wears the card and is slow).
- Flush on a timer, every 5 s, and also when 1024 bytes are pending, whichever comes first.
- Flush and close right away when the supply starts to fall, when the button is pressed, and before rotating.
- Never open an existing file for writing. Every boot and every rotation starts a fresh file, so a
  damaged file from a power cut is never appended to.

What you can lose on a hard power cut without warning: up to 5 s of lines (about 180 bytes),
plus possibly the one line being written at that moment. That line shows up as cut off, and
`tools/check_log.py` reports it.

### Flush interval trade-off

| Flush every | Lines lost on a hard cut (1 Hz) | Card writes per hour (data + directory) |
|---|---|---|
| 1 s | 1 | about 7200 |
| 5 s | 5 | about 1440 |
| 30 s | 30 | about 240 |

The card's controller spreads writes over its flash (wear levelling), so even 1 s is fine for a
name brand card over years. 5 s is a middle ground. Change `FLUSH_MS` if you need it tighter.

## 2. File rotation and retention

File names are `LG0000.CSV` to `LG9999.CSV` (8.3 names, which the SD library requires).
A new file starts when the next line would take the current one past `MAX_FILE_BYTES` (1,000,000).
After a new file is opened, the file `KEEP_FILES` (500) numbers behind it is deleted if it exists.

A typical line after a day of running:

```
86399,86400,1012,2498,331,12034,2B
```

That is 34 characters plus CR LF, so about 36 bytes.

| Quantity | Value |
|---|---|
| Bytes per day at 1 Hz | 36 x 86400 = 3.1 MB |
| Lines per 1 MB file | 1,000,000 / 36 = about 27,800 |
| Time per file | about 7.7 h |
| 500 files | about 500 MB, about 160 days |

Why 500: on a FAT16 card (2 GB and smaller) the root folder holds at most 512 entries. 500 log files
leave room for the volume label and a few other files. A FAT32 card has no such limit, but 500 x 1 MB
still fits any 1 GB or larger card, so the card never fills up.

Why 1 MB files: small enough to open quickly in a spreadsheet, big enough that the root folder is not
filled with thousands of tiny files.

### Finding the next file name after a reset

The last file index and a boot counter live in 6 bytes of EEPROM (magic, boot count, index, CRC-8).
At boot the sketch starts at the index after the stored one. It then skips any name that already exists,
so it never writes into an old file. If the EEPROM record is blank or fails its CRC, it starts at 0
and skips forward. With many files on the card that scan can take a while (each `SD.exists()` reads
the directory), but it only happens when the EEPROM was erased.

EEPROM wear: a couple of bytes change per boot and per new file. At one new file every 7.7 h and the
100,000 cycle rating, the EEPROM outlives everything else here.

## 3. Line format and checksum

```
seq,uptime_s,a0_mv,a1_mv,a2_mv,vin_mv,ck
```

- `seq` counts lines since boot, across file rotations. A gap means lines were lost.
- `uptime_s` is `millis() / 1000`. There is no real time clock. The `# boot N` header line in each
  file plus the uptime is enough to put a recording together. Add a DS3231 if you need wall clock time.
- `ck` is the XOR of every character before the last comma, as two hex digits. It is the same idea as
  the NMEA checksum on GPS sentences: cheap on an 8-bit chip, and it catches a cut-off or garbled line.
  It will not catch two errors that cancel out, which is fine for spotting power loss damage.

`logic_check.cpp` checks that the firmware formats `12,34,1000,2500,4995,12034` with checksum `1B`.
`tools/check_log.py` computes `1B` for the same text, so the two sides agree.

Every line also goes out on the serial port at 115200 baud, so you can watch it live.

## 4. Supply monitor and hold-up

```
 J1 + ---+---|>|---+------------ Nano VIN
         |   D1    |
        R1 47k    C1 4700 uF
         |         |
  A3 ----+        GND
         |
        R2 10k  ||  C2 100 nF
         |
        GND
```

The divider sits on the adapter side of D1. When the adapter is unplugged that point falls within a
millisecond or so, while C1 behind the diode keeps the Nano running. That gap is the time the sketch
has to finish the write and close the file.

### Divider

- 12 V in gives 12 x 10 / 57 = 2.105 V at A3. 7.5 V gives 1.316 V.
- Full scale is 5 V x 5.7 = 28.5 V. One ADC step is 4.88 mV x 5.7 = about 28 mV of VIN.
- Source impedance seen by the ADC is 47k parallel 10k = 8.2 kohm, under the 10 kohm the ATmega328P
  datasheet recommends. C2 also helps here and filters noise. 8.2 kohm x 100 nF = 0.82 ms, small next to
  the hold-up time.
- Current drawn by the divider at 12 V: 0.21 mA.

### Thresholds

| Setting | Value | Why |
|---|---|---|
| `VIN_LOW_MV` | 7500 | Above the point where the Nano's 5 V regulator drops out (about 6.2 V on VIN) |
| `VIN_OK_MV` | 8500 | 1 V of hysteresis, so a sagging supply does not start and stop files |
| `VIN_OK_HOLD_MS` | 2000 | VIN must stay good for 2 s before logging starts again |
| Readings to trip | 2 in a row | One noisy reading does not close the file |
| `VIN_PRESENT_MV` | 3000 | Below this at boot there is no adapter (USB only), so the monitor is off |

### Hold-up time

t = C x dV / I. With C1 = 4700 uF and a worst case of 100 mA (Nano about 20 mA, LED 5 mA, an SD card
writing can pull 50 to 100 mA):

| Case | C1 at detection | dV to 6.2 V | Hold-up |
|---|---|---|---|
| Adapter sags slowly, trip at 7.5 V on J1 | 7.5 - 0.35 = 7.15 V | 0.95 V | 4700 uF x 0.95 / 0.1 A = about 45 ms |
| Barrel pulled out at 12 V | 12 - 0.35 = 11.65 V | 5.45 V | about 256 ms |

A flush plus close normally takes a few milliseconds. But the SD specification allows a card to stay
busy for up to 250 ms (SDSC) or 500 ms (SDHC) on a write, and cheap cards do stall now and then.
So the hold-up covers the normal case well and a slow card only sometimes. This is why the line
checksum exists as well: if the close does not finish, at worst the last line or two are damaged and the
checker shows exactly where.

Detection delay: the loop reads VIN on every pass, which takes about 0.25 ms when nothing else is
happening. During a write or a flush the loop is blocked, so a drop that starts mid-write is only seen
when that write returns. That is another reason to keep the flush small and frequent rather than big and rare.

If you need more margin, use a bigger C1 (10,000 uF doubles the times) or raise `VIN_LOW_MV`
if your adapter is 12 V.

## 5. ADC

- 10-bit, reference is the 5 V rail (AVCC). mV = raw x 5000 / 1024, rounded. Full scale 1023 reads 4995 mV.
- Each channel is read twice and the first reading is thrown away. After the multiplexer switches, the
  sample capacitor needs a moment to follow a high impedance source.
- Accuracy depends on the real 5 V rail. Measure the 5V pin with a meter and put that value in `VREF_MV`.
  A Nano on a regulator is usually within 1 to 2 %. On USB it can be 4.6 to 5.1 V.

## 6. RAM

Estimates, not measured with a real build:

| Part | Bytes |
|---|---|
| SD library (512 byte block cache plus volume and file objects) | about 750 |
| Serial buffers | about 160 |
| Line buffer and other globals | about 110 |
| Stack in use | about 200 |
| Total | about 1.2 kB of 2 kB |

Strings printed to serial use `F()` so they stay in flash. No `String` objects are used anywhere.

## 7. The SD module

Use a module with an AMS1117 3.3 V regulator and a 74LVC125A level shifter. It takes 5 V and 5 V logic
from the Nano. Modules with only resistor dividers on the signal lines work for some cards and not others.

Many of these modules leave MISO driven all the time instead of releasing it when CS is high. That only
matters if you add another SPI device. If you do, check MISO with a scope or use a module with a proper
tri-state buffer.
