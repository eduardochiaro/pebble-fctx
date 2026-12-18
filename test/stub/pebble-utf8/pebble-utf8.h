#pragma once
// Host stand-in for pebble-utf8; implemented in ../pebble.c.
uint16_t utf8_decode_byte(uint8_t byte, uint16_t* state, uint16_t* cp);
