//
// config.h
//
// Board configuration for the shieldXL (okyeron/denki-oto remix of the
// monome norns shield 210330), sold as a DIY kit by Denki Oto:
// https://denki-oto.com/products/shieldxl-diy-norns-synthesizer-kit
//
// Source of truth: https://github.com/okyeron/shieldXL
//   - GPIOs below are from the pad nets of the Pi header (X1) in
//     kicad/ShieldXL-M-20230615/ShieldXL-M.kicad_pcb
//   - encoder/key numbering follows install/boot/config.txt (the stock
//     norns image), which numbers E2/E3 opposite to the schematic labels
//
// All numbers are BCM GPIO numbers. All confirmed on hardware (Pi 3B+).
//
#ifndef _enginornium_config_h
#define _enginornium_config_h

// --- Audio: CS4270 (U1) -----------------------------------------------------
//
// I2S: BCLK GPIO18, LRCK GPIO19, Pi DIN GPIO20 (codec SDOUT),
//      Pi DOUT GPIO21 (codec SDIN). MCLK comes from the onboard crystal.

#define AUDIO_SAMPLE_RATE	48000		// fixed by the 12.288 MHz crystal
#define AUDIO_CHUNK_SIZE	256		// samples per DMA chunk; measure latency vs. IRQ load
#define AUDIO_QUEUE_MS		20

#define CS4270_I2C_DEVICE	1		// I2C1: SDA GPIO2, SCL GPIO3
#define CS4270_I2C_ADDRESS	0x48		// pins 11-13 tied to GND
#define CS4270_RESET_PIN	17		// codec RST (net R-CODEC), active low

// --- Display: NHD-2.7-12864WDW3-M (SSD1322) on SPI0 -------------------------
//
// MOSI GPIO10, SCLK GPIO11, CS = CE0 (GPIO8). MISO and CE1 unused.

#define OLED_DC_PIN		5		// net O_DC
#define OLED_RESET_PIN		6		// net O_RESET
#define OLED_CHIP_SELECT	0
#define OLED_SPI_CLOCK		10000000
#define OLED_ROTATION		0		// norns shield orientation (matron remap 0x04)

// --- Controls ---------------------------------------------------------------

#define ENC1_PIN_A		4
#define ENC1_PIN_B		27
#define ENC2_PIN_A		12
#define ENC2_PIN_B		25
#define ENC3_PIN_A		24
#define ENC3_PIN_B		23

#define ENC_DIRECTION		1		// set to -1 if clockwise counts down

#define KEY1_PIN		22
#define KEY2_PIN		26
#define KEY3_PIN		13

// --- MIDI -------------------------------------------------------------------
//
// TRS In/Out on uart0 (PL011): TX GPIO14, RX GPIO15. MIDI Out Type A/B is a
// hardware switch on the front edge of the PCB; MIDI In auto-senses.

#define MIDI_UART_DEVICE	0		// pass explicitly (needed on Pi 5)
#define MIDI_BAUD_RATE		31250

// USB MIDI host: cables (virtual ports) to accept, as a bit mask (bit n =
// cable n). Some single-port USB-MIDI bridges send their one input on several
// cables at once (seen: cables 0, 1 and 2), so only cable 0 by default.
#define USB_MIDI_CABLE_MASK	0x0001

// --- SD card log ------------------------------------------------------------
//
// Bring-up event log, off by default: nothing is written to the card unless
// SD_LOG_DRIVE is defined. Then each boot writes a new file in
// SD_LOG_DIRECTORY with Circle's log and UART errors. Every flush blocks the
// core 0 loop for a few milliseconds.
//
// SD_LOG_MIDI (needs SD_LOG_DRIVE) also logs every received MIDI message,
// clock included; at 24 clocks per quarter note the log fills fast.

//#define SD_LOG_DRIVE		"SD:"
#define SD_LOG_DIRECTORY	"SD:/logs"
//#define SD_LOG_MIDI

#endif
