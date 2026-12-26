#ifndef FLIGHTWALL_UPDATE_KEY_H
#define FLIGHTWALL_UPDATE_KEY_H
/* PLACEHOLDER -- no OTA signing key configured for this fork yet.
 *
 * The upstream FreeBirdWall public key used to live here; keeping it
 * would let a signed upstream release replace this firmware (and its
 * Home Assistant boards) by itself. This all-zero point is not a valid
 * ECDSA key, so every website manifest fails verification (fail
 * closed) until the owner generates the fork's own key:
 *
 *     py installer/tools/release_update.py newkey
 *
 * which rewrites this file with the real public half and writes the
 * private half to keys/update-signing.pem (git-ignored, back it up,
 * never commit it). See UPDATES.md "This fork's own OTA".
 * FW_UPDATE_KEY_CONFIGURED flips to 1 in the generated header. */
#include <stdint.h>
#define FW_UPDATE_KEY_CONFIGURED 0
static const uint8_t fw_update_public_key[65] = {0};
#endif
