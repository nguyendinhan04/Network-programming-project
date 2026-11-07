// =============================================================================
// File   : common/ring_buffer.h
// Author : TV1 (Hạ tầng mạng)
// Purpose: Lock-free ring buffer for per-client receive buffering
// =============================================================================

#ifndef RING_BUFFER_H
#define RING_BUFFER_H

#include "protocol.h"

// ---------------------------------------------------------------------------
// Struct
// ---------------------------------------------------------------------------

typedef struct {
    char buf[BUFFER_SIZE];
    int  head;   /* read  pointer */
    int  tail;   /* write pointer */
    int  size;   /* number of valid bytes currently stored */
} RingBuffer;

// ---------------------------------------------------------------------------
// API
// ---------------------------------------------------------------------------

/** Initialise a RingBuffer to empty state. */
void ring_buffer_init(RingBuffer *rb);

/**
 * Write `len` bytes from `data` into the ring buffer.
 * @return number of bytes actually written (may be < len if full).
 */
int ring_buffer_write(RingBuffer *rb, const char *data, int len);

/**
 * Extract one CRLF-terminated line from the buffer into `out` (including the
 * trailing \r\n).  `out` must have capacity >= BUFFER_SIZE.
 * @return length of the line, or 0 if no complete line is available.
 */
int ring_buffer_read_line(RingBuffer *rb, char *out);

/** @return number of free bytes remaining in the buffer. */
int ring_buffer_free_space(const RingBuffer *rb);

/** @return number of bytes currently stored in the buffer. */
int ring_buffer_data_size(const RingBuffer *rb);

#endif /* RING_BUFFER_H */
