// =============================================================================
// File   : common/ring_buffer.c
// Author : TV1 (Hạ tầng mạng)
// Purpose: Implementation of circular receive buffer for TCP stream handling
// =============================================================================

#include "ring_buffer.h"
#include <string.h>

void ring_buffer_init(RingBuffer *rb) {
    if (!rb) return;
    rb->head = 0;
    rb->tail = 0;
    rb->size = 0;
    memset(rb->buf, 0, sizeof(rb->buf));
}

int ring_buffer_free_space(const RingBuffer *rb) {
    if (!rb) return 0;
    return BUFFER_SIZE - rb->size;
}

int ring_buffer_data_size(const RingBuffer *rb) {
    if (!rb) return 0;
    return rb->size;
}

int ring_buffer_write(RingBuffer *rb, const char *data, int len) {
    if (!rb || !data || len <= 0) return 0;

    int free_space = BUFFER_SIZE - rb->size;
    int to_write = (len < free_space) ? len : free_space;
    if (to_write <= 0) return 0;

    // Viết dữ liệu vào vòng đệm (xử lý trường hợp chạm biên mảng để quay vòng)
    int chunk1 = BUFFER_SIZE - rb->tail;
    if (chunk1 > to_write) {
        chunk1 = to_write;
    }

    memcpy(rb->buf + rb->tail, data, chunk1);

    int chunk2 = to_write - chunk1;
    if (chunk2 > 0) {
        memcpy(rb->buf, data + chunk1, chunk2);
    }

    rb->tail = (rb->tail + to_write) % BUFFER_SIZE;
    rb->size += to_write;

    return to_write;
}

int ring_buffer_read_line(RingBuffer *rb, char *out) {
    if (!rb || !out || rb->size < 2) return 0;

    // Quét tìm ký tự kết thúc bản tin \r\n
    int line_len = 0;
    for (int i = 0; i < rb->size - 1; i++) {
        char c1 = rb->buf[(rb->head + i) % BUFFER_SIZE];
        char c2 = rb->buf[(rb->head + i + 1) % BUFFER_SIZE];
        if (c1 == '\r' && c2 == '\n') {
            line_len = i + 2; // Độ dài bản tin bao gồm cả \r\n
            break;
        }
    }

    // Chưa nhận đủ 1 bản tin hoàn chỉnh
    if (line_len == 0) return 0;

    // Trích xuất bản tin hoàn chỉnh ra buffer đích
    for (int i = 0; i < line_len; i++) {
        out[i] = rb->buf[(rb->head + i) % BUFFER_SIZE];
    }
    out[line_len] = '\0'; // Thêm ký tự kết thúc chuỗi an toàn

    // Cập nhật con trỏ head và dung lượng còn lại
    rb->head = (rb->head + line_len) % BUFFER_SIZE;
    rb->size -= line_len;

    return line_len;
}
