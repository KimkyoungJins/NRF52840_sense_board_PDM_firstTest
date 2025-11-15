/*
 * Copyright (c) 2021 Nordic Semiconductor ASA
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <zephyr/kernel.h>
#include <zephyr/audio/dmic.h>

#include <zephyr/logging/log.h>
LOG_MODULE_REGISTER(dmic_sample);

#define MAX_SAMPLE_RATE  16000
#define SAMPLE_BIT_WIDTH 16
#define BYTES_PER_SAMPLE sizeof(int16_t)
/* Milliseconds to wait for a block to be read. */
#define READ_TIMEOUT     1000

/* Size of a block for 100 ms of audio data. */
#define BLOCK_SIZE(_sample_rate, _number_of_channels) \
    (BYTES_PER_SAMPLE * (_sample_rate / 10) * _number_of_channels)

/* Driver will allocate blocks from this slab to receive audio data into them.
 * Application, after getting a given block from the driver and processing its
 * data, needs to free that block.
 */
#define MAX_BLOCK_SIZE   BLOCK_SIZE(MAX_SAMPLE_RATE, 2)
#define BLOCK_COUNT      4
K_MEM_SLAB_DEFINE_STATIC(mem_slab, MAX_BLOCK_SIZE, BLOCK_COUNT, 4);

/**
 * @brief [수정됨] 
 * - block_count 파라미터가 제거되었습니다.
 * - for 루프가 'while (1)' 무한 루프로 변경되었습니다.
 * - 블록 카운터를 위해 'i' 변수를 루프 외부에 선언했습니다.
 * - 함수가 종료되지 않으므로 dmic_trigger(STOP) 부분이 제거되었습니다.
 */
static void do_pdm_transfer_continuous(const struct device *dmic_dev,
                                       struct dmic_cfg *cfg)
{
    int ret;

    LOG_INF("PCM output rate: %u, channels: %u",
        cfg->streams[0].pcm_rate, cfg->channel.req_num_chan);

    ret = dmic_configure(dmic_dev, cfg);
    if (ret < 0) {
        LOG_ERR("Failed to configure the driver: %d", ret);
        return;
    }

    ret = dmic_trigger(dmic_dev, DMIC_TRIGGER_START);
    if (ret < 0) {
        LOG_ERR("START trigger failed: %d", ret);
        return;
    }

    LOG_INF("--- Starting continuous audio stream ---");

    /* [ 핵심 ] for 루프를 while(1) 무한 루프로 변경 */
    int i = 0;
    while (1) {
        void *buffer;
        uint32_t size;

        /* 오디오 데이터 블록이 준비될 때까지 대기 */
        ret = dmic_read(dmic_dev, 0, &buffer, &size, READ_TIMEOUT);
        if (ret < 0) {
            LOG_ERR("%d - read failed: %d", i, ret);
            /* 실패 시 루프를 중단하지만, 실제로는 계속 시도할 수도 있음 */
            break; 
        }

        /* --- 데이터 출력 로직 (이전과 동일) --- */
        int16_t *samples = (int16_t *)buffer;
        uint32_t sample_count = size / BYTES_PER_SAMPLE;

        LOG_INF("%d - got buffer %p, size %u (%u samples)", 
                i, buffer, size, sample_count);

        printk("Block %d Data: ", i);
        for (int j = 0; j < 10 && j < sample_count; j++) {
            printk("%d ", samples[j]);
        }
        printk("\n");
        /* --- 데이터 출력 끝 --- */

        /* 사용한 메모리 블록 반납 */
        k_mem_slab_free(&mem_slab, buffer);

        /* 블록 카운터 증가 */
        i++;
    }

    /* (무한 루프이므로 이 코드는 실행되지 않음) */
    dmic_trigger(dmic_dev, DMIC_TRIGGER_STOP);
}

int main(void)
{
    /* [ 중요 ] dmic_dev 대신 올바른 nodelabel 'pdm0'를 사용합니다. */
    const struct device *const dmic_dev = DEVICE_DT_GET(DT_NODELABEL(pdm0));

    LOG_INF("DMIC sample (Continuous Mode)");

    if (!device_is_ready(dmic_dev)) {
        LOG_ERR("%s is not ready", dmic_dev->name);
        return 0;
    }

    struct pcm_stream_cfg stream = {
        .pcm_width = SAMPLE_BIT_WIDTH,
        .mem_slab  = &mem_slab,
    };
    struct dmic_cfg cfg = {
        .io = {
            .min_pdm_clk_freq = 1000000,
            .max_pdm_clk_freq = 3500000,
            .min_pdm_clk_dc   = 40,
            .max_pdm_clk_dc   = 60,
        },
        .streams = &stream,
        .channel = {
            .req_num_streams = 1,
        },
    };

    /* --- [수정됨] 1채널(모노) 테스트만 설정 --- */
    cfg.channel.req_num_chan = 1;
    cfg.channel.req_chan_map_lo =
        dmic_build_channel_map(0, 0, PDM_CHAN_LEFT);
    cfg.streams[0].pcm_rate = MAX_SAMPLE_RATE;
    cfg.streams[0].block_size =
        BLOCK_SIZE(cfg.streams[0].pcm_rate, cfg.channel.req_num_chan);

    /* * [수정됨] 
     * - 새로 만든 무한 루프 함수를 호출합니다.
     * - 2채널 테스트 부분은 삭제되었습니다.
     */
    do_pdm_transfer_continuous(dmic_dev, &cfg);

    /* (무한 루프이므로 이 코드는 실행되지 않음) */
    LOG_INF("Exiting (This should not be printed)");
    return 0;
}