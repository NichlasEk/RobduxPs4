#include <media/NdkMediaFormat.h>
#include <stdint.h>
#include <string.h>
int cordial_media_test(void) {
    AMediaFormat* first = AMediaFormat_new();
    AMediaFormat* second = AMediaFormat_new();
    if (!first || !second || first == second) return 1;
    /* Independent NDK data imports must be pointer slots, with Android's exact
       key text, and must address the same map entry as a literal key. */
    const struct {const char* imported;const char* literal;} keys[] = {
        {AMEDIAFORMAT_KEY_BIT_RATE, "bitrate"},
        {AMEDIAFORMAT_KEY_CHANNEL_COUNT, "channel-count"},
        {AMEDIAFORMAT_KEY_COLOR_FORMAT, "color-format"},
        {AMEDIAFORMAT_KEY_FRAME_RATE, "frame-rate"},
        {AMEDIAFORMAT_KEY_HEIGHT, "height"},
        {AMEDIAFORMAT_KEY_I_FRAME_INTERVAL, "i-frame-interval"},
        {AMEDIAFORMAT_KEY_MIME, "mime"},
        {AMEDIAFORMAT_KEY_SAMPLE_RATE, "sample-rate"},
        {AMEDIAFORMAT_KEY_STRIDE, "stride"},
        {AMEDIAFORMAT_KEY_WIDTH, "width"},
    };
    for(unsigned i=0;i<sizeof(keys)/sizeof(keys[0]);++i) {
        if(!keys[i].imported || strcmp(keys[i].imported,keys[i].literal))return 13;
        if(strcmp(keys[i].literal,"mime")) {
            int32_t number=-1;
            AMediaFormat_setInt32(first,keys[i].imported,100+(int32_t)i);
            if(!AMediaFormat_getInt32(first,keys[i].literal,&number)||number!=100+(int32_t)i)return 14;
        } else AMediaFormat_setString(first,keys[i].imported,"video/test");
    }

    struct { uint64_t before; int32_t number; uint32_t after; } value = {123, -77, 456};
    if (AMediaFormat_getInt32(first, "missing", &value.number) || value.number != -77) return 2;
    AMediaFormat_setInt32(first, "width", 1920);
    if (!AMediaFormat_getInt32(first, "width", &value.number) || value.number != 1920 || value.before != 123 || value.after != 456) return 3;
    AMediaFormat_setInt32(first, "width", INT32_MIN);
    if (!AMediaFormat_getInt32(first, "width", &value.number) || value.number != INT32_MIN || AMediaFormat_getInt32(second, "width", &value.number)) return 4;
    char text[] = "video/test";
    AMediaFormat_setString(first, "mime", text);
    text[0] = '!';
    AMediaFormat_setFloat(first, "frame-rate", 29.5f);
    if (AMediaFormat_getInt32(first, "mime", &value.number) || AMediaFormat_getInt32(first, "frame-rate", &value.number)) return 5;
    unsigned char bytes[] = {0, 17, 128, 255};
    AMediaFormat_setBuffer(first, "csd-0", bytes, sizeof(bytes));
    bytes[1] = 99;
    struct { uint64_t before; void* data; size_t size; uint64_t after; } buffer = {123, (void*)1, 999, 456};
    if (!AMediaFormat_getBuffer(first, "csd-0", &buffer.data, &buffer.size) || buffer.size != 4 ||
        !buffer.data || memcmp(buffer.data, "\x00\x11\x80\xff", 4) || buffer.before != 123 || buffer.after != 456) return 6;
    buffer.data = (void*)1; buffer.size = 999;
    if (AMediaFormat_getBuffer(first, "width", &buffer.data, &buffer.size) || buffer.data != (void*)1 || buffer.size != 999) return 7;
    const char* description = AMediaFormat_toString(first);
    if (!description || !strstr(description, "video/test") || !strstr(description, "29.5") || !strstr(description, "-2147483648")) return 8;
    AMediaFormat_setBuffer(first, "empty", 0, 0);
    if (!AMediaFormat_getBuffer(first, "empty", &buffer.data, &buffer.size) || buffer.size) return 9;
    AMediaFormat_setString(first, "width", "replaced");
    if (AMediaFormat_getInt32(first, "width", &value.number)) return 10;
    AMediaFormat_setInt32(first, "csd-0", 7);
    if (AMediaFormat_getBuffer(first, "csd-0", &buffer.data, &buffer.size)) return 11;
    if (AMediaFormat_delete(first) != AMEDIA_OK || AMediaFormat_delete(second) != AMEDIA_OK) return 12;
    return 0;
}
