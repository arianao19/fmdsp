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

    // Each bound on its own, both sides of it.
    assert(fmdsp_patch_init_default(&patch));
    for (unsigned op = 0; op < FMDSP_OPS; op++)
        assert(patch.ratio_q16[op] == FMDSP_RATIO_ONE_Q16 &&
               patch.level_q15[op] == (op == 1 ? 16000 : 0));
    assert(!fmdsp_patch_validate(NULL));
    patch.attack_frames = FMDSP_ENV_MAX_FRAMES + 1;
    assert(!fmdsp_patch_validate(&patch));
    patch.attack_frames = 0;
    assert(!fmdsp_patch_set_op(NULL, 0, 0, 0));
    assert(!fmdsp_patch_set_op(&patch, 0, FMDSP_RATIO_MAX_Q16 + 1, 0));
    assert(!fmdsp_patch_set_op(&patch, 0, 0, -1));
    assert(fmdsp_patch_set_op(&patch, 5, FMDSP_RATIO_MAX_Q16,
                              FMDSP_LEVEL_MAX_Q15));
    assert(!fmdsp_patch_set_envelope(NULL, 0, 0));
    assert(!fmdsp_patch_set_envelope(&patch, 0, FMDSP_ENV_MAX_FRAMES + 1));
}

// Live state must hold exactly what was set, whatever was there before.
static void test_live(void)
{
    FmdspPatch patch;
    FmdspLive live;
    memset(&live, 0x55, sizeof live);
    assert(fmdsp_patch_init_default(&patch));
    for (unsigned op = 0; op < FMDSP_OPS; op++)
        assert(fmdsp_patch_set_op(&patch, op, (int32_t)op * 1000 + 1,
                                  (int32_t)op * 100 + 2));
    assert(fmdsp_patch_set_envelope(&patch, 7, 9));
    assert(fmdsp_live_init(&live, &patch));
    for (unsigned op = 0; op < FMDSP_OPS; op++)
        assert(live.params[op * 2] == (int32_t)op * 1000 + 1 &&
               live.params[op * 2 + 1] == (int32_t)op * 100 + 2);
    assert(live.attack_frames == 7 && live.release_frames == 9);

    for (unsigned op = 0; op < FMDSP_OPS; op++)
        assert(fmdsp_patch_set_op(&patch, op, (int32_t)op * 2000 + 3,
                                  (int32_t)op * 200 + 4));
    assert(fmdsp_patch_set_envelope(&patch, 11, 13));
    assert(fmdsp_live_publish(&live, &patch));
    for (unsigned op = 0; op < FMDSP_OPS; op++)
        assert(live.params[op * 2] == (int32_t)op * 2000 + 3 &&
               live.params[op * 2 + 1] == (int32_t)op * 200 + 4);
    assert(live.attack_frames == 11 && live.release_frames == 13);

    assert(fmdsp_live_set(&live, 3, 0, FMDSP_LEVEL_MAX_Q15));
    assert(live.params[6] == 0 && live.params[7] == FMDSP_LEVEL_MAX_Q15);
    assert(fmdsp_live_set(&live, 3, FMDSP_RATIO_MAX_Q16, 0));
    assert(live.params[6] == FMDSP_RATIO_MAX_Q16 && live.params[7] == 0);
    assert(live.params[4] == 4003 && live.params[8] == 8003);
    assert(!fmdsp_live_set(NULL, 0, 0, 0));
    assert(!fmdsp_live_set(&live, 0, FMDSP_RATIO_MAX_Q16 + 1, 0));
    assert(!fmdsp_live_set(&live, 0, 0, -1));
    assert(fmdsp_live_set_envelope(&live, FMDSP_ENV_MAX_FRAMES,
                                   FMDSP_ENV_MAX_FRAMES));
    assert(live.attack_frames == FMDSP_ENV_MAX_FRAMES &&
           live.release_frames == FMDSP_ENV_MAX_FRAMES);
    assert(!fmdsp_live_set_envelope(NULL, 0, 0));
    assert(!fmdsp_live_set_envelope(&live, 0, FMDSP_ENV_MAX_FRAMES + 1));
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
    assert(!fmdsp_render(NULL, &live, base, first, 1));
    assert(!fmdsp_render(&voice, NULL, base, first, 1));
    FmdspVoice blank = {0};
    assert(!fmdsp_render(&blank, &live, base, first, 1));

    // The third operator pair sounds exactly like the first in its place.
    assert(fmdsp_patch_init_default(&patch));
    assert(fmdsp_live_publish(&live, &patch));
    fmdsp_voice_reset(&voice);
    assert(fmdsp_render(&voice, &live, base, first, 256));
    assert(fmdsp_live_set(&live, 1, FMDSP_RATIO_ONE_Q16, 0));
    assert(fmdsp_live_set(&live, 5, FMDSP_RATIO_ONE_Q16, 16000));
    fmdsp_voice_reset(&voice);
    assert(fmdsp_render(&voice, &live, base, second, 256));
    assert(!memcmp(first, second, sizeof first));

    // Golden value with the envelope moving: attack, then release mid-block.
    assert(fmdsp_patch_set_op(&patch, 0, 2 * FMDSP_RATIO_ONE_Q16, 12000));
    assert(fmdsp_patch_set_envelope(&patch, 64, 64));
    assert(fmdsp_live_publish(&live, &patch));
    fmdsp_voice_reset(&voice);
    assert(fmdsp_render(&voice, &live, base, first, 128));
    fmdsp_voice_release(&voice);
    assert(fmdsp_render(&voice, &live, base, first + 128, 128));
    assert(fnv1a(first, 256) == 0x901bef0eu);

    // A reused voice keeps nothing from its last note.
    fmdsp_voice_reset(&voice);
    assert(fmdsp_render(&voice, &live, base, first, 16));
    fmdsp_voice_release(&voice);
    assert(fmdsp_render(&voice, &live, base, first, 1));
    assert(voice.env_level_q15 == 8192 && voice.release_pos == 1);
    fmdsp_voice_reset(&voice);
    for (unsigned op = 0; op < FMDSP_OPS; op++)
        assert(voice.phase[op] == 0);
    assert(voice.sample_rate == 48000 && voice.env_pos == 0 &&
           voice.env_level_q15 == 0 && !voice.releasing &&
           voice.release_pos == 0 && voice.release_start_q15 == 0);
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

    // A second note-off restarts the fall from the level reached.
    assert(fmdsp_live_set_envelope(&live, 0, 8));
    fmdsp_voice_reset(&voice);
    assert(fmdsp_render(&voice, &live, base, samples, 1));
    fmdsp_voice_release(&voice);
    assert(fmdsp_render(&voice, &live, base, samples, 2));
    assert(voice.env_level_q15 == 28672);
    fmdsp_voice_release(&voice);
    assert(fmdsp_render(&voice, &live, base, samples, 1));
    assert(voice.env_level_q15 == 28672);

    // An attack shortened below the frames already played ends at once.
    assert(fmdsp_live_set_envelope(&live, 100, 0));
    fmdsp_voice_reset(&voice);
    assert(fmdsp_render(&voice, &live, base, samples, 6));
    assert(voice.env_level_q15 == 1966);
    assert(fmdsp_live_set_envelope(&live, 5, 0));
    assert(fmdsp_render(&voice, &live, base, samples, 1));
    assert(voice.env_level_q15 == 32768);
}

// True if any step between neighbouring samples is a wrap, not a clip.
static bool clip_wraps(unsigned carriers, uint32_t hz, size_t frames)
{
    FmdspPatch patch;
    FmdspLive live;
    FmdspVoice voice;
    int16_t block[256];
    int32_t prev = 0;
    assert(fmdsp_patch_init_default(&patch));
    for (unsigned op = 1; op < carriers * 2; op += 2)
        assert(fmdsp_patch_set_op(&patch, op, FMDSP_RATIO_ONE_Q16,
                                  FMDSP_LEVEL_MAX_Q15));
    assert(fmdsp_live_init(&live, &patch));
    assert(fmdsp_voice_init(&voice, 48000));
    while (frames) {
        size_t count = frames < 256 ? frames : 256;
        assert(fmdsp_render(&voice, &live, hz << 16, block, count));
        for (size_t i = 0; i < count; i++) {
            if (block[i] - prev > 32767 || prev - block[i] > 32767)
                return true;
            prev = block[i];
        }
        frames -= count;
    }
    return false;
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
    // Frame 105896 of the release is the first where MAX and MAX + 1 differ.
    fmdsp_voice_release(&voice);
    for (unsigned i = 0; i <= 105896; i++)
        assert(fmdsp_render(&voice, &live, base, samples, 1));
    assert(voice.env_level_q15 == 32420);
    live.attack_frames = FMDSP_ENV_MAX_FRAMES + 1;
    live.release_frames = -1;
    fmdsp_voice_reset(&voice);
    assert(fmdsp_render(&voice, &live, base, samples, 2));
    assert(voice.env_pos == 2);
    // Likewise frame 78125 of the attack: 256 against 255.
    for (unsigned i = 2; i < 78125; i++)
        assert(fmdsp_render(&voice, &live, base, samples, 1));
    assert(voice.env_level_q15 == 256);
    fmdsp_voice_release(&voice);
    assert(fmdsp_render(&voice, &live, base, samples, 1));
    assert(voice.env_level_q15 == 0);

    // Out-of-range raw parameters sound like the nearest valid ones.
    uint32_t top = 10000u * 65536u;
    int16_t clamped[256];
    live.attack_frames = 0;
    live.release_frames = 0;
    for (unsigned op = 0; op < FMDSP_OPS; op++)
        assert(fmdsp_live_set(&live, op, 0, 0));
    live.params[0] = FMDSP_RATIO_MAX_Q16 + 1;
    live.params[1] = FMDSP_LEVEL_MAX_Q15 + 1;
    live.params[2] = -1;
    live.params[3] = FMDSP_LEVEL_MAX_Q15 + 1;
    fmdsp_voice_reset(&voice);
    assert(fmdsp_render(&voice, &live, top, samples, 256));
    assert(fmdsp_live_set(&live, 0, FMDSP_RATIO_MAX_Q16, FMDSP_LEVEL_MAX_Q15));
    assert(fmdsp_live_set(&live, 1, 0, FMDSP_LEVEL_MAX_Q15));
    fmdsp_voice_reset(&voice);
    assert(fmdsp_render(&voice, &live, top, clamped, 256));
    assert(!memcmp(samples, clamped, sizeof samples));

    // Full-level carriers summing past int16 clip and never wrap; these
    // rates hit +32768 and -32769 before the clamp.
    assert(!clip_wraps(2, 20, 1000) && !clip_wraps(3, 38, 2458));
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
    test_live();
    test_render();
    test_envelope();
    test_edges();
    puts("fmdsp tests passed");
    return 0;
}
