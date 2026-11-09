// =============================================================================
// File   : tests/test_ring_buffer.c
// Purpose: Unit test for RingBuffer (Chống dính gói & phân mảnh TCP)
// =============================================================================

#include <stdio.h>
#include <string.h>
#include <assert.h>
#include "ring_buffer.h"

void test_single_message() {
    printf("[TEST 1] Single Message ... ");
    RingBuffer rb;
    ring_buffer_init(&rb);

    const char *msg = "{\"cmd\":\"LOGIN\",\"username\":\"alice\"}\r\n";
    int written = ring_buffer_write(&rb, msg, strlen(msg));
    assert(written == (int)strlen(msg));

    char out[BUFFER_SIZE];
    int len = ring_buffer_read_line(&rb, out);
    assert(len == (int)strlen(msg));
    assert(strcmp(out, msg) == 0);
    assert(ring_buffer_data_size(&rb) == 0);

    printf("PASSED\n");
}

void test_packet_sticking() {
    printf("[TEST 2] Packet Sticking (Dinh goi) ... ");
    RingBuffer rb;
    ring_buffer_init(&rb);

    // 2 gói tin gửi liền nhau trong 1 lần recv()
    const char *stream = "{\"cmd\":\"MSG1\"}\r\n{\"cmd\":\"MSG2\"}\r\n";
    ring_buffer_write(&rb, stream, strlen(stream));

    char out1[BUFFER_SIZE];
    int len1 = ring_buffer_read_line(&rb, out1);
    assert(len1 == (int)strlen("{\"cmd\":\"MSG1\"}\r\n"));
    assert(strcmp(out1, "{\"cmd\":\"MSG1\"}\r\n") == 0);

    char out2[BUFFER_SIZE];
    int len2 = ring_buffer_read_line(&rb, out2);
    assert(len2 == (int)strlen("{\"cmd\":\"MSG2\"}\r\n"));
    assert(strcmp(out2, "{\"cmd\":\"MSG2\"}\r\n") == 0);

    // Không còn dòng nào nữa
    char out3[BUFFER_SIZE];
    int len3 = ring_buffer_read_line(&rb, out3);
    assert(len3 == 0);
    assert(ring_buffer_data_size(&rb) == 0);

    printf("PASSED\n");
}

void test_fragmentation() {
    printf("[TEST 3] Fragmentation (Phan manh) ... ");
    RingBuffer rb;
    ring_buffer_init(&rb);

    // Lần 1: Nhận nửa đầu của bản tin
    const char *part1 = "{\"cmd\":\"ATTACK_";
    ring_buffer_write(&rb, part1, strlen(part1));

    char out[BUFFER_SIZE];
    // Chưa có \r\n nên không được trả về
    int len = ring_buffer_read_line(&rb, out);
    assert(len == 0);
    assert(ring_buffer_data_size(&rb) == (int)strlen(part1));

    // Lần 2: Nhận nốt phần còn lại kèm \r\n
    const char *part2 = "CASTLE\",\"target\":1}\r\n";
    ring_buffer_write(&rb, part2, strlen(part2));

    // Giờ đã đủ bản tin hoàn chỉnh
    len = ring_buffer_read_line(&rb, out);
    assert(len == (int)(strlen(part1) + strlen(part2)));
    assert(strcmp(out, "{\"cmd\":\"ATTACK_CASTLE\",\"target\":1}\r\n") == 0);
    assert(ring_buffer_data_size(&rb) == 0);

    printf("PASSED\n");
}

void test_wrap_around() {
    printf("[TEST 4] Circular Wrap-around (Quay vong bo dem) ... ");
    RingBuffer rb;
    ring_buffer_init(&rb);

    // Giả lập đẩy tail tới gần cuối buffer bằng cách ghi và đọc dữ liệu giả
    int padding_len = BUFFER_SIZE - 20;
    char dummy[BUFFER_SIZE];
    memset(dummy, 'A', padding_len);
    dummy[padding_len - 2] = '\r';
    dummy[padding_len - 1] = '\n';

    ring_buffer_write(&rb, dummy, padding_len);
    char out[BUFFER_SIZE];
    ring_buffer_read_line(&rb, out);

    // Lúc này head và tail đang ở vị trí BUFFER_SIZE - 20
    assert(rb.head == padding_len);
    assert(rb.tail == padding_len);

    // Bây giờ ghi một bản tin dài 40 bytes (sẽ vắt ngang qua mút cuối mảng quay về đầu)
    const char *wrap_msg = "{\"msg\":\"This wraps over array edge!\"}\r\n";
    int msg_len = strlen(wrap_msg);
    int written = ring_buffer_write(&rb, wrap_msg, msg_len);
    assert(written == msg_len);

    // Đọc ra xem có trích xuất chuẩn xác không
    int read_len = ring_buffer_read_line(&rb, out);
    assert(read_len == msg_len);
    assert(strcmp(out, wrap_msg) == 0);
    assert(ring_buffer_data_size(&rb) == 0);

    printf("PASSED\n");
}

int main() {
    printf("==========================================\n");
    printf("  RUNNING RING BUFFER UNIT TESTS\n");
    printf("==========================================\n");

    test_single_message();
    test_packet_sticking();
    test_fragmentation();
    test_wrap_around();

    printf("==========================================\n");
    printf("  ALL TESTS PASSED! (100%% OK)\n");
    printf("==========================================\n");
    return 0;
}

