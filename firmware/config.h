//
// config.h
//
// Board configuration for the Norns Shield XL.
//
// Board: FreePoet "Norns shield XL Pro 2026" (sold via Denki Oto; BOOTH
// listing https://booth.pm/en/items/7898581). Pi 4B, 7000 mAh battery,
// power switch, USB-C, 6.5 mm audio in/out, 3.5 mm headphone, TRS MIDI.
//
// TODO(bring-up step 1): every GPIO below is a placeholder. FreePoet
// publishes no schematic, so the pin map must come from the seller or be
// traced on the board (start by probing the stock norns image's config).
// The codec is also unconfirmed: the CS4270 is assumed from the norns shield.
//
#ifndef _enginornium_config_h
#define _enginornium_config_h

// --- Audio: CS4270 ----------------------------------------------------------

#define AUDIO_SAMPLE_RATE	48000		// fixed by the 12.288 MHz crystal
#define AUDIO_CHUNK_SIZE	256		// samples per DMA chunk; measure latency vs. IRQ load
#define AUDIO_QUEUE_MS		20

#define CS4270_I2C_DEVICE	1		// I2C1 on GPIO2/3
#define CS4270_I2C_ADDRESS	0x48		// depends on AD0..AD2 straps
// #define CS4270_RESET_PIN	17		// TODO: from schematic; undefined = no reset line

// --- Display: SSD1322 OLED on SPI0 ------------------------------------------

// Define both to enable the OLED in the firmware.
// #define OLED_DC_PIN		25		// TODO: from schematic
// #define OLED_RESET_PIN	24		// TODO: from schematic
#define OLED_CHIP_SELECT	0
#define OLED_SPI_CLOCK		10000000

// --- MIDI -------------------------------------------------------------------

#define MIDI_UART_DEVICE	0		// uart0 on GPIO14/15 (pass explicitly for Pi 5)
#define MIDI_BAUD_RATE		31250

#endif
