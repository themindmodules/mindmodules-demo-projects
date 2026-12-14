# MindModules Demo Projects

Five complete example projects from [@themindmodules](https://instagram.com/themindmodules): PCB design,
STM32, Arduino, core electronics, a hobby build and a hackathon kit. Each folder is a self-contained project
with its own README, documentation, design files and BOM.

| # | Project | Type | What is inside |
|---|---|---|---|
| 01 | [stm32-adc-dma-datalogger](01-stm32-adc-dma-datalogger) | STM32 firmware | 4-channel ADC + DMA logger, CubeMX settings, timing maths, test plan |
| 02 | [arduino-plant-monitor](02-arduino-plant-monitor) | Arduino | Soil moisture + safe auto-watering, wiring, calibration, safety notes |
| 03 | [lm317-adjustable-supply](03-lm317-adjustable-supply) | **PCB** | KiCad schematic + PCB, gerbers, BOM, assembly and ordering guide |
| 04 | [nano-rgb-led-controller](04-nano-rgb-led-controller) | Hobby / mixed | 12 V RGB strip controller: schematic, perfboard guide, firmware |
| 05 | [hackathon-gridwatch](05-hackathon-gridwatch) | Hackathon | Energy anomaly detection demo, pitch, judge Q&A, 24 h plan |
| 06 | [stm32-rtc-low-power-logger](06-stm32-rtc-low-power-logger) | STM32 firmware | Stop 2 + RTC wake-up loop, VREFINT supply and temp maths, ring buffer, current budget model |
| 07 | [hobby-cable-tester](07-hobby-cable-tester) | Hobby / mixed | 8-wire tester with 595/165 scan: schematic, perfboard wiring table, firmware with testable logic |
| 08 | [pcb-lifepo4-4s-bms](08-pcb-lifepo4-4s-bms) | PCB | KiCad schematic and PCB, gerbers, TL431 balancer, LM393 cutoff, design notes, test plan. Topic suggested by Sujan Ghosh |
| 09 | [stm32-i2c-sensor-logger](09-stm32-i2c-sensor-logger) | STM32 firmware | Bus scan with device hints, LM75/TMP102 CSV logger, CubeMX settings, pull-up maths, test plan |
| 10 | [pcb-transistor-relay-driver](10-pcb-transistor-relay-driver) | PCB | BC337 low side relay drivers with flyback diodes and LEDs, base resistor maths, KiCad schematic, routed PCB and gerbers |
| 11 | [stm32-pwm-motor-speed-controller](11-stm32-pwm-motor-speed-controller) | STM32 firmware | STM32F411 + DRV8871, encoder on TIM2, 100 Hz PI loop with anti-windup, live tuning over UART, loop simulator |
| 12 | [hack-attendance-qr](12-hack-attendance-qr) | Hackathon | Rotating QR token, scan simulator, proxy and duplicate rules, self-test, dashboard, pitch and judge Q&A |
| 13 | [arduino-weather-oled](13-arduino-weather-oled) | Arduino | SHT31 + SSD1306 OLED, CRC checked reads, min/max, 1 hour trend arrows, compile-time logic checks, wiring, test plan |
| 14 | [hack-parking-slot-finder](14-hack-parking-slot-finder) | Hackathon | Car park simulator, sensor health rules, next-free-slot advice, dashboard, pitch and judge Q&A |
| 15 | [stm32-frequency-meter](15-stm32-frequency-meter) | STM32 firmware | TIM5 reciprocal capture below 40 kHz, TIM2 gated edge count above, overflow handling, built in test signal, CSV over USB, accuracy model |
| 16 | [arduino-sd-data-logger](16-arduino-sd-data-logger) | Arduino | Rotating CSV files with retention, timed flush and power-fail close with a hold-up capacitor, per-line checksum, EEPROM file index, PC log checker, compile-time logic checks, wiring, test plan |
| 17 | [hack-crop-moisture-network](17-hack-crop-moisture-network) | Hackathon | Field and probe simulator, sensor health rules, morning watering advice, dashboard, pitch and judge Q&A |
| 18 | [stm32-spi-oled-dashboard](18-stm32-spi-oled-dashboard) | STM32 firmware | SSD1306 framebuffer, 5x7 font, partial updates over SPI DMA, two page dashboard, Python screen model, CubeMX settings, test plan |
| 19 | [arduino-ir-remote-lights](19-arduino-ir-remote-lights) | Arduino | NEC decoder without a library, 3 MOSFET dimmer channels with gamma and fades, hold and repeat handling, learn mode, EEPROM with CRC, PC timing decoder, compile-time logic checks, wiring, test plan |
| 20 | [hobby-battery-capacity-tester](20-hobby-battery-capacity-tester) | Hobby / mixed | Op-amp and MOSFET constant current load with PWM setpoint and closed loop trim, cut-off and heat limits, integer mAh and mWh counting, internal resistance, KiCad schematic, Python simulator, perfboard wiring table, safety notes, test plan |
| 21 | [pcb-rc-filter-board](21-pcb-rc-filter-board) | PCB | Passive 2 stage RC filter with 1 or 2 stage jumper, cutoff maths and response script, measurement guide, KiCad schematic, PCB and gerbers |
| 22 | [hobby-usb-fan-controller](22-hobby-usb-fan-controller) | Hobby / mixed | Nano + IRLZ44N 25 kHz PWM, pot and NTC auto mode, kick-start, KiCad schematic (ERC clean), perfboard guide, Python sim |
| 23 | [arduino-rfid-access-demo](23-arduino-rfid-access-demo) | Arduino | Nano and MFRC522 sketch with its own ISO 14443A read sequence, master card enrol, EEPROM allow-list, lockout, solenoid heat budget, 40 compile-time logic checks, AVR build script, build guide, safety notes, BOM, wiring SVG |
| 24 | [stm32-uart-dma-ring-buffer](24-stm32-uart-dma-ring-buffer) | STM32 firmware | Circular DMA with half, full and idle line events, lock free 1 KB FIFO, CRC-16 frame parser with resync and gap timeout, error restart, PC soak script, UART timing model, CubeMX settings, test plan |
| 25 | [arduino-metronome](25-arduino-metronome) | Arduino | Timer driven sketch, tap tempo and timing logic with 59 compile time checks, build guide, design notes, test plan, BOM, wiring SVG |

## Status

These are reference designs. The KiCad files pass ERC/DRC and the code compiles, but **no board here has been
fabricated or bench-tested**, and the hackathon demo runs on simulated data. Every README says exactly what was
and was not verified. Follow the test plans before trusting any design, and take care with anything that touches mains voltage.

## Want more?

Exclusive PCB designs, STM32 and Arduino projects, documentation, personal guidance, Q&A and doubt calls are
available to Inner Circle subscribers on Instagram: [@themindmodules](https://instagram.com/themindmodules).

## License

See `LICENSE.md` inside each project.
