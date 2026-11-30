//
// config.h
//
// Board configuration for the Norns Shield XL.
//
// TODO(bring-up step 1): every GPIO below is a placeholder until the exact
// board (okyeron ShieldXL or FreePoets Shield XL Pro) is identified and the
// pin map is taken from its schematic. Do not copy the stock norns (CM3) pinout.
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
