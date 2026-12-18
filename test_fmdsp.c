#define _POSIX_C_SOURCE 200809L
#include "fmdsp.h"

#undef NDEBUG // checks have side effects: never compile them out
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_patch(void)
{
    FmdspPatch patch;
    assert(!fmdsp_patch_init_default(NULL));
    assert(fmdsp_patch_init_default(&patch));
    assert(fmdsp_patch_validate(&patch));
    assert(fmdsp_patch_set_op(&patch, 0, 2 * FMDSP_RATIO_ONE_Q16, 8192));
    assert(!fmdsp_patch_set_op(&patch, FMDSP_OPS, 65536, 0));
    assert(!fmdsp_patch_set_op(&patch, 0, -1, 0));
    assert(!fmdsp_patch_set_op(&patch, 0, 65536, FMDSP_LEVEL_MAX_Q15 + 1));
    patch.ratio_q16[0] = FMDSP_RATIO_MAX_Q16 + 1;
    assert(!fmdsp_patch_validate(&patch));
    patch.ratio_q16[0] = 65536;
    patch.level_q15[0] = -1;
    assert(!fmdsp_patch_validate(&patch));
}

// FNV-1a over sample values (not bytes): the same on any endianness.
static uint32_t fnv1a(const int16_t *samples, size_t count)
{
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < count; i++) {
        uint16_t v = (uint16_t)samples[i];
        hash = (hash ^ (v & 0xff)) * 16777619u;
        hash = (hash ^ (v >> 8)) * 16777619u;
    }
    return hash;
}

static void test_render(void)
{
    FmdspPatch patch;
    FmdspLive live;
    FmdspVoice voice;
    assert(fmdsp_patch_init_default(&patch));
    assert(fmdsp_live_init(&live, &patch));
    assert(fmdsp_voice_init(&voice, 48000));
    assert(!fmdsp_voice_init(&voice, 0));
    assert(fmdsp_voice_init(&voice, 48000));

    int16_t first[256], second[256], modulated[256];
    uint32_t base = 440u * 65536u;
    assert(fmdsp_render(&voice, &live, base, first, 256));
    int16_t peak = 0;
    for (size_t i = 0; i < 256; i++) {
        int16_t value = first[i] < 0 ? (int16_t)-first[i] : first[i];
        if (value > peak)
            peak = value;
    }
    assert(peak > 1000);

    fmdsp_voice_reset(&voice);
    assert(fmdsp_render(&voice, &live, base, second, 256));
    assert(!memcmp(first, second, sizeof first));

    assert(fmdsp_patch_set_op(&patch, 0, 2 * FMDSP_RATIO_ONE_Q16, 12000));
    assert(fmdsp_live_publish(&live, &patch));
    fmdsp_voice_reset(&voice);
    assert(fmdsp_render(&voice, &live, base, modulated, 256));
    assert(memcmp(first, modulated, sizeof first));
    // Golden values: integer-only render must give these bits on every
    // architecture and compiler. A change here is a format change.
    assert(fnv1a(second, 256) == 0x2c1bf971u);
    assert(fnv1a(modulated, 256) == 0x869bb6d6u);

    assert(fmdsp_live_set(&live, 1, FMDSP_RATIO_ONE_Q16, 0));
    fmdsp_voice_reset(&voice);
    assert(fmdsp_render(&voice, &live, base, first, 256));
    for (size_t i = 0; i < 256; i++)
        assert(first[i] == 0);
    assert(!fmdsp_live_set(&live, 0, -1, 0));
    assert(!fmdsp_live_set(&live, 0, 65536, FMDSP_LEVEL_MAX_Q15 + 1));
    assert(!fmdsp_live_set(&live, FMDSP_OPS, 65536, 0));
    assert(!fmdsp_render(&voice, &live, base, NULL, 1));
}

static void test_envelope(void)
{
    FmdspPatch patch;
    FmdspLive live;
    FmdspVoice voice;
    assert(fmdsp_patch_init_default(&patch));
    assert(!fmdsp_patch_set_envelope(&patch, FMDSP_ENV_MAX_FRAMES + 1, 0));
    assert(fmdsp_patch_set_envelope(&patch, 4, 4));
    assert(fmdsp_live_init(&live, &patch));
    assert(fmdsp_voice_init(&voice, 48000));
    int16_t samples[6];
    uint32_t base = 440u * 65536u;
    fmdsp_voice_reset(&voice);
    const int32_t attack_levels[] = {8192, 16384, 24576, 32768};
    for (unsigned i = 0; i < 4; i++) {
        assert(fmdsp_render(&voice, &live, base, samples, 1));
        assert(voice.env_level_q15 == attack_levels[i]);
    }
    assert(fmdsp_render(&voice, &live, base, samples, 1));
    assert(voice.env_level_q15 == 32768);
    fmdsp_voice_release(&voice);
    const int32_t release_levels[] = {32768, 24576, 16384, 8192, 0};
    for (unsigned i = 0; i < 5; i++) {
        assert(fmdsp_render(&voice, &live, base, samples, 1));
        assert(voice.env_level_q15 == release_levels[i]);
    }
    assert(fmdsp_live_set_envelope(&live, 0, 0));
    assert(!fmdsp_live_set_envelope(&live, FMDSP_ENV_MAX_FRAMES + 1, 0));
    fmdsp_voice_reset(&voice);
    assert(fmdsp_render(&voice, &live, base, samples, 1));
    assert(voice.env_level_q15 == 32768);
}

static void test_edges(void)
{
    FmdspPatch patch;
    FmdspLive live;
    FmdspVoice voice;
    int16_t samples[256];
    uint32_t base = 440u * 65536u;
    assert(fmdsp_patch_init_default(&patch));
    patch.release_frames = FMDSP_ENV_MAX_FRAMES + 1;
    assert(!fmdsp_patch_validate(&patch));
    assert(!fmdsp_live_init(&live, &patch));
    assert(!fmdsp_live_init(NULL, NULL));

    // Three carriers at full level sum past int16: output saturates.
    assert(fmdsp_patch_init_default(&patch));
    for (unsigned op = 1; op < FMDSP_OPS; op += 2)
        assert(fmdsp_patch_set_op(&patch, op, FMDSP_RATIO_ONE_Q16,
                                  FMDSP_LEVEL_MAX_Q15));
    assert(fmdsp_live_init(&live, &patch));
    assert(!fmdsp_live_publish(NULL, &patch));
    assert(fmdsp_voice_init(&voice, 8000));
    assert(fmdsp_render(&voice, &live, base, samples, 256));
    int16_t low = 0, high = 0;
    for (size_t i = 0; i < 256; i++) {
        low = samples[i] < low ? samples[i] : low;
        high = samples[i] > high ? samples[i] : high;
    }
    assert(low == -32768 && high == 32767);

    // Zero frames: no output needed, voice state untouched.
    FmdspVoice before = voice;
    assert(fmdsp_render(&voice, &live, base, NULL, 0));
    assert(!memcmp(&before, &voice, sizeof voice));

    // Extremes: top rate, top frequency, 32x ratio wraps phase every frame.
    assert(fmdsp_patch_init_default(&patch));
    for (unsigned op = 0; op < FMDSP_OPS; op++)
        assert(fmdsp_patch_set_op(&patch, op, FMDSP_RATIO_MAX_Q16,
                                  FMDSP_LEVEL_MAX_Q15));
    assert(fmdsp_patch_set_envelope(&patch, FMDSP_ENV_MAX_FRAMES,
                                    FMDSP_ENV_MAX_FRAMES));
    assert(fmdsp_live_publish(&live, &patch));
    assert(!fmdsp_voice_init(&voice, FMDSP_SAMPLE_RATE_MAX + 1));
    assert(!fmdsp_voice_init(&voice, FMDSP_SAMPLE_RATE_MIN - 1));
    assert(fmdsp_voice_init(&voice, FMDSP_SAMPLE_RATE_MAX));
    assert(fmdsp_render(&voice, &live, UINT32_MAX, samples, 256));
    assert(voice.env_pos == 256 && voice.env_level_q15 == 256 * 32768 /
                                                          FMDSP_ENV_MAX_FRAMES);

    // Raw writes that bypass the setters are clamped, not trusted.
    for (unsigned i = 0; i < FMDSP_PARAM_COUNT; i += 2) {
        live.params[i] = i % 4 ? -1 : FMDSP_RATIO_MAX_Q16 + 1;
        live.params[i + 1] = i % 4 ? -1 : FMDSP_LEVEL_MAX_Q15 + 1;
    }
    live.attack_frames = -1;
    live.release_frames = FMDSP_ENV_MAX_FRAMES + 1;
    fmdsp_voice_reset(&voice);
    assert(fmdsp_render(&voice, &live, base, samples, 4));
    assert(voice.env_level_q15 == 32768);
    live.attack_frames = FMDSP_ENV_MAX_FRAMES + 1;
    live.release_frames = -1;
    fmdsp_voice_reset(&voice);
    assert(fmdsp_render(&voice, &live, base, samples, 2));
    assert(voice.env_pos == 2);
    fmdsp_voice_release(&voice);
    assert(fmdsp_render(&voice, &live, base, samples, 1));
    assert(voice.env_level_q15 == 0);
    fmdsp_voice_reset(NULL);
    fmdsp_voice_release(NULL);

    // Release before the attack ends falls from the level reached, not from
    // full scale: 10 of 100 attack frames, then a 4-frame release.
    assert(fmdsp_patch_init_default(&patch));
    assert(fmdsp_patch_set_envelope(&patch, 100, 4));
    assert(fmdsp_live_init(&live, &patch));
    assert(fmdsp_voice_init(&voice, 48000));
    assert(fmdsp_render(&voice, &live, base, samples, 10));
    assert(voice.env_level_q15 == 3276);
    fmdsp_voice_release(&voice);
    const int32_t falling[] = {3276, 2457, 1638, 819, 0, 0};
    for (unsigned i = 0; i < 6; i++) {
        assert(fmdsp_render(&voice, &live, base, samples, 1));
        assert(voice.env_level_q15 == falling[i] && (i < 4 || !samples[0]));
    }
    // Release before any frame was rendered: silence from the start.
    fmdsp_voice_reset(&voice);
    fmdsp_voice_release(&voice);
    assert(fmdsp_render(&voice, &live, base, samples, 256));
    for (size_t i = 0; i < 256; i++)
        assert(samples[i] == 0);
}

int main(void)
{
    test_patch();
    test_render();
    test_envelope();
    test_edges();
    puts("fmdsp tests passed");
    return 0;
}
