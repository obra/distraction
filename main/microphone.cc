#include "microphone.h"
#include "setup_sound.h"
#include "voice.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "metalio-e-ink4-plus/config.h"
#include "plus_hal.h"

namespace evener {
namespace {
constexpr auto port = UART_NUM_1;
// The radio worker is the sole owner. Standby keeps the shared rail up.
bool localMode = false;

bool localAudio(const std::atomic<bool>& cancelled) {
    uart_config_t config{};
    config.baud_rate = 115200;
    config.data_bits = UART_DATA_8_BITS;
    config.parity = UART_PARITY_DISABLE;
    config.stop_bits = UART_STOP_BITS_1;
    config.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    config.source_clk = UART_SCLK_DEFAULT;
    if (uart_param_config(port, &config) != ESP_OK ||
        uart_set_pin(port, BT_AUDIO_TX_PIN, BT_AUDIO_RX_PIN, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE) != ESP_OK)
        return false;

    auto command = [&](std::string_view text, int milliseconds, bool expectMode) {
        if (cancelled || plus_hal::IsStandby() || uart_flush_input(port) != ESP_OK ||
            uart_write_bytes(port, text.data(), text.size()) != int(text.size())) return false;
        ModeReply reply;
        const auto deadline = esp_timer_get_time() + milliseconds*1000;
        while (esp_timer_get_time() < deadline) {
            if (cancelled || plus_hal::IsStandby()) return false;
            char bytes[64];
            int count = uart_read_bytes(port, bytes, sizeof(bytes), pdMS_TO_TICKS(20));
            if (count < 0) return false;
            if (reply.feed({bytes, size_t(count)}) && expectMode) return true;
            if (reply.failed()) return false;
        }
        return !expectMode;
    };
    return command("AT+RX=2\r\n", 700, false) && command("AT+MODE=1\r\n", 1000, true);
}
}

Microphone::~Microphone() {
    if (enabled) pause();
    if (channel) i2s_del_channel(channel);
}

bool Microphone::pause() {
    if (!enabled || i2s_channel_disable(channel) != ESP_OK) return false;
    enabled = false;
    return true;
}

bool Microphone::start() {
    if (enabled || !channel) return false;
    // Enabling RX resets the driver's queue. No samples from the clock probe
    // belong to the continuous stream used for decoding.
    overflow = false;
    enabled = i2s_channel_enable(channel) == ESP_OK;
    return enabled;
}

bool Microphone::prepare(const std::atomic<bool>& cancelled) {
    if (localMode) return true;
    // The display and modem share the audio rail. Leave it up and keep the speaker off.
    if (!plus_hal::SetAudioAmplifier(false) ||
        uart_driver_install(port, 512, 0, 0, nullptr, 0) != ESP_OK) return false;
    const bool confirmed = localAudio(cancelled);
    uart_driver_delete(port);
    localMode = confirmed;
    return confirmed;
}

bool Microphone::open(const std::atomic<bool>& cancelled, VoiceTake* take) {
    if (!prepare(cancelled) || cancelled || plus_hal::IsStandby()) return false;
    static_assert(AUDIO_INPUT_SAMPLE_RATE == 16000);
    i2s_chan_config_t input = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_SLAVE);
    input.dma_desc_num = 6;
    input.dma_frame_num = frames;
    if (i2s_new_channel(&input, nullptr, &channel) != ESP_OK) return false;
    i2s_std_config_t config{};
    config.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(AUDIO_INPUT_SAMPLE_RATE);
    config.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO);
    config.gpio_cfg.mclk = I2S_GPIO_UNUSED;
    config.gpio_cfg.bclk = AUDIO_I2S_BCLK;
    config.gpio_cfg.ws = AUDIO_I2S_WS;
    config.gpio_cfg.dout = I2S_GPIO_UNUSED;
    config.gpio_cfg.din = AUDIO_I2S_DIN;
    i2s_event_callbacks_t events{};
    if (take) {
        // The callback runs before the driver's optional read queue. Finish
        // each 10 ms block here, even while both cores are feeding the panel.
        events.on_recv = [](i2s_chan_handle_t, i2s_event_data_t* data, void* arg) {
            auto& voice = *static_cast<VoiceTake*>(arg);
            voice.receive(static_cast<const int32_t*>(data->dma_buf), data->size);
            return false;
        };
    } else {
        events.on_recv_q_ovf = [](i2s_chan_handle_t, i2s_event_data_t*, void* arg) {
            static_cast<Microphone*>(arg)->overflow.store(true, std::memory_order_relaxed);
            return false;
        };
    }
    return i2s_channel_init_std_mode(channel, &config) == ESP_OK &&
           i2s_channel_register_event_callback(channel, &events, take ? static_cast<void*>(take) : this) == ESP_OK && start();
}

bool Microphone::read(Block& slots) {
    size_t bytes = 0;
    const auto result = i2s_channel_read(channel, slots, sizeof(slots), &bytes, 100);
    const auto dropped = overflow.load(std::memory_order_relaxed);
    if (!dropped && result == ESP_OK && bytes == sizeof(slots)) return true;
    if (result == ESP_ERR_TIMEOUT) localMode = false;
    const char* reason = dropped ? "overflow" : result == ESP_ERR_TIMEOUT ? "timeout" :
                         result != ESP_OK ? "driver" : "short";
    ESP_LOGI("Evener", "mic_read=%s bytes=%u", reason, unsigned(bytes));
    return false;
}
}
