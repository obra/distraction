#include "board.h"
#include "board_input.h"
#if FREEINK_DEVICE_EEGO_A4
#include "a4_refresh.h"
#ifdef EEGO_A4_PROGRESSIVE
#include "a4_progressive.h"
#endif
#endif
#include "esp_rom_crc.h"
#include "esp_heap_caps.h"
#include <FreeInkDisplay.h>
#if FREEINK_DEVICE_X4
#include <XteinkDetect.h>
#include "esp_adc/adc_oneshot.h"
#else
#include <array>
#ifdef EEGO_A4_PANEL_CHECK
#include <atomic>
#endif
#include <mutex>
#include <memory>
#include <EegoDeviceId.h>
#include <EegoUnlitUnits.h>
#include <gsl/EegoA4GslFirmware.h>
#include "driver/i2c_master.h"
#include "driver/rtc_io.h"
#endif
#include "driver/sdspi_host.h"
#include "driver/spi_master.h"
#include "esp_sleep.h"
#include "esp_timer.h"
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"
#include "esp_log.h"

namespace pocketboard {
namespace {
using Display = freeink::FreeInkDisplay;
Display panel(0,0,0,0,0,0);
sdmmc_card_t* mounted = nullptr;
bool powerReleased = false;

#if FREEINK_DEVICE_X4
Press press;
constexpr auto profile = BoardConfig::XTEINK_X4;
constexpr auto cardBus = SPI2_HOST;
adc_oneshot_unit_handle_t adc = nullptr;

bool beginKeys() {
    adc_oneshot_unit_init_cfg_t config{};
    config.unit_id = ADC_UNIT_1;
    if (adc_oneshot_new_unit(&config,&adc)!=ESP_OK) return false;
    adc_oneshot_chan_cfg_t ladder{};
    ladder.bitwidth = ADC_BITWIDTH_12;
    ladder.atten = ADC_ATTEN_DB_12;
    return adc_oneshot_config_channel(adc,ADC_CHANNEL_1,&ladder)==ESP_OK &&
           adc_oneshot_config_channel(adc,ADC_CHANNEL_2,&ladder)==ESP_OK;
}

Key buttons() {
    int front, side;
    if (adc_oneshot_read(adc,ADC_CHANNEL_1,&front)!=ESP_OK ||
        adc_oneshot_read(adc,ADC_CHANNEL_2,&side)!=ESP_OK) return Key::None;
    return ladder(front,side);
}
#else
constexpr auto profile = BoardConfig::EEGO_A4;
constexpr size_t frameSize=profile.displayWidth*profile.displayHeight/8;
uint8_t* grayPlanes=nullptr;
bool grayPage=false;
#ifdef EEGO_A4_PANEL_CHECK
// Count actual active-low BUSY pulses. The last pulse of an ordinary
// turn is the update, preceded by power-on if the panel was idle.
std::atomic<uint32_t> falling, rising, pulse, pulses;
void busyEdge() {
    uint32_t now=micros();
    if (digitalRead(profile.display.busy)==LOW) {
        falling=now;
    } else {
        pulse=now-falling.load();
        rising=now;
        ++pulses;
    }
}
#endif
constexpr auto cardBus = SPI3_HOST;
i2c_master_bus_handle_t bus = nullptr;
i2c_master_dev_handle_t touch = nullptr, lamp = nullptr;
Contact contact;
PageKeys pageKeys;
std::mutex keyLock;
esp_timer_handle_t keyTimer=nullptr;
bool capturing=false;
bool lit = false;
constexpr int resetPin = 3, lightPin = 12;

i2c_master_dev_handle_t connect(uint8_t address) {
    if (!bus || i2c_master_probe(bus,address,50)!=ESP_OK) return nullptr;
    i2c_device_config_t device{};
    device.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    device.device_address = address;
    device.scl_speed_hz = 400000;
    i2c_master_dev_handle_t handle = nullptr;
    if (i2c_master_bus_add_device(bus,&device,&handle)!=ESP_OK) return nullptr;
    return handle;
}

bool writeReg(i2c_master_dev_handle_t device, uint8_t reg, uint8_t value, int wait = 0) {
    uint8_t data[] = {reg,value};
    if (i2c_master_transmit(device,data,sizeof(data),50)!=ESP_OK) return false;
    if (wait) delay(wait);
    return true;
}

bool readReg(i2c_master_dev_handle_t device, uint8_t reg, uint8_t* data, size_t size) {
    return i2c_master_transmit_receive(device,&reg,1,data,size,50)==ESP_OK;
}

// The GSL digitizer has volatile program memory. Its firmware contains page
// selects and little-endian words that can be written in contiguous bursts.
// Pack only the bytes sent over I2C. Reject a different register sequence
// at compile time instead of silently treating it as a contiguous page.
consteval auto touchPages() {
    constexpr auto& words = freeink::EEGO_A4_GSL_FIRMWARE;
    static_assert(std::size(words)%33==0);
    struct Page { uint8_t select, packets[2][65]; };
    std::array<Page,std::size(words)/33> pages{};
    size_t i=0;
    for (auto& page:pages) {
        if (words[i].reg!=0xf0 || words[i].value>255) throw "Invalid GSL page";
        page.select=words[i++].value;
        for (auto& packet:page.packets) {
            packet[0]=words[i].reg;
            size_t bytes=1;
            while (bytes<sizeof(packet)) {
                if (words[i].reg!=packet[0]+bytes-1 || words[i].reg==0xf0) throw "Split GSL packet";
                for (int shift=0;shift<32;shift+=8) packet[bytes++]=words[i].value>>shift;
                ++i;
            }
        }
    }
    return pages;
}

bool uploadTouch() {
    static constexpr auto pages=touchPages();
    for (const auto& page:pages) {
        if (!writeReg(touch,0xf0,page.select)) return false;
        for (const auto& packet:page.packets)
            if (i2c_master_transmit(touch,packet,sizeof(packet),50)!=ESP_OK) return false;
    }
    return true;
}

bool beginTouch() {
    gpio_hold_dis(GPIO_NUM_3);
    pinMode(resetPin,OUTPUT);
    digitalWrite(resetPin,LOW);
    delay(20);
    digitalWrite(resetPin,HIGH);
    delay(50);
    touch = connect(0x40);
    if (!touch) return false;

    auto reset = [] {
        return writeReg(touch,0xe0,0x88,20) && writeReg(touch,0x80,3,5) &&
               writeReg(touch,0xe4,4,5) && writeReg(touch,0xe0,0,20);
    };
    auto clearRegs = [] {
        uint8_t clear[] = {0xbc,0,0,0,0};
        if (!writeReg(touch,0xe0,0x88,20) || !writeReg(touch,0xe4,4,10) ||
            i2c_master_transmit(touch,clear,sizeof(clear),50)!=ESP_OK) return false;
        delay(10);
        return true;
    };
    if (!reset() || !clearRegs() || !clearRegs() || !reset() || !clearRegs() ||
        !uploadTouch() || !writeReg(touch,0xe0,0,10)) return false;
    for (int attempt=0; attempt<2; ++attempt) {
        if (!clearRegs() || !writeReg(touch,0xe0,0,40)) return false;
        uint32_t check = 0;
        if (readReg(touch,0xb0,reinterpret_cast<uint8_t*>(&check),4) && check==0x5a5a5a5a) return true;
    }
    return false;
}

Input finger() {
    uint8_t data[8];
    if (!readReg(touch,0x80,data,sizeof(data))) return {};
    return contact.update(data[0],glass(data[6]+256*data[7],data[4]+256*data[5]));
}

bool configureLamp() {
    digitalWrite(lightPin,HIGH);
    delay(2);
    if (!lamp) lamp = connect(0x36);
    auto update = [](uint8_t reg, uint8_t mask, uint8_t value) {
        uint8_t current;
        return readReg(lamp,reg,&current,1) && writeReg(lamp,reg,(current & ~mask) | value);
    };
    return lamp && writeReg(lamp,0x50,3) && update(1,7,0) && writeReg(lamp,2,0x38) &&
           update(5,0x1f,0x10) && update(6,0x1f,0x10) && update(0,0x9f,0);
}

bool beginKeys() {
    pinMode(profile.input.up,INPUT_PULLUP);
    pinMode(profile.input.down,INPUT_PULLUP);
    gpio_hold_dis(GPIO_NUM_12);
    pinMode(lightPin,OUTPUT);
    digitalWrite(lightPin,LOW);
    i2c_master_bus_config_t config{};
    config.i2c_port = I2C_NUM_0;
    config.sda_io_num = GPIO_NUM_2;
    config.scl_io_num = GPIO_NUM_1;
    config.clk_source = I2C_CLK_SRC_DEFAULT;
    config.glitch_ignore_cnt = 7;
    config.flags.enable_internal_pullup = true;
    if (i2c_new_master_bus(&config,&bus)!=ESP_OK) return false;
    // GPIO6 controls active-low card power only on boards with a CW2015.
    // Earlier boards require it high for the battery ADC.
    if (i2c_master_probe(bus,0x62,50)==ESP_OK) {
        digitalWrite(6,LOW);
        delay(20);
    }
    return beginTouch();
}

Key buttons() {
    bool up=!digitalRead(profile.input.up), down=!digitalRead(profile.input.down);
    if (up && down) return Key::Both;
    return up ? Key::Up : down ? Key::Down : Key::None;
}
#endif

bool powerDown() {
    return digitalRead(profile.input.power)==profile.input.powerActiveHigh;
}

[[maybe_unused]] bool startCardBus() {
    spi_bus_config_t config{};
    config.sclk_io_num = profile.sd.separateSpi ? profile.sd.sclk : profile.display.sclk;
    config.mosi_io_num = profile.sd.separateSpi ? profile.sd.mosi : profile.display.mosi;
    config.miso_io_num = profile.sd.miso;
    config.quadwp_io_num = config.quadhd_io_num = -1;
    config.max_transfer_sz = 4092;
    return spi_bus_initialize(cardBus,&config,SPI_DMA_CH_AUTO)==ESP_OK;
}

[[maybe_unused]] void mountCard() {
    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    host.slot = cardBus;
    sdspi_device_config_t device = SDSPI_DEVICE_CONFIG_DEFAULT();
    device.host_id = cardBus;
    device.gpio_cs = static_cast<gpio_num_t>(profile.sd.cs);
    esp_vfs_fat_sdmmc_mount_config_t config{};
    config.format_if_mount_failed = false;
    config.max_files = 8;
    if (esp_vfs_fat_sdspi_mount("/sdcard",&host,&device,&config,&mounted)!=ESP_OK)
        ESP_LOGW("board","No readable card");
}
}

bool begin() {
    BoardConfig::holdPowerRails();
#if FREEINK_DEVICE_EEGO_A4
    // EXT0 leaves the wake pin assigned to the RTC peripheral after reset.
    rtc_gpio_deinit(GPIO_NUM_8);
#endif
    pinMode(profile.input.power,profile.input.powerActiveHigh ? INPUT_PULLDOWN : INPUT_PULLUP);
#if FREEINK_DEVICE_X4
    // Only the X4 shares the panel bus. On A4, SDSPI owns the card select pin.
    pinMode(profile.sd.cs,OUTPUT);
    digitalWrite(profile.sd.cs,HIGH);
    // Probe before assigning the half-duplex pins to SPI. Keep both CS lines
    // idle and put the card in SPI mode before any shared-bus panel writes.
    freeink::applyXteinkDisplayController();
    pinMode(profile.display.cs,OUTPUT);
    digitalWrite(profile.display.cs,HIGH);
    if (!startCardBus()) return false;
    mountCard();
#endif
    panel.begin();
    if (!panel.framebufferReady() || panel.getDisplayWidth()!=profile.displayWidth ||
        panel.getDisplayHeight()!=profile.displayHeight) return false;
    if (!beginKeys()) {
        ESP_LOGE("board","Input unavailable");
        return false;
    }
#if FREEINK_DEVICE_EEGO_A4
#ifdef EEGO_A4_PANEL_CHECK
    attachInterrupt(profile.display.busy,busyEdge,CHANGE);
#endif
    esp_timer_create_args_t timer{};
    timer.name="page-keys";
    timer.skip_unhandled_events=true;
    timer.callback=[](void*) {
        std::lock_guard guard(keyLock);
        if (capturing && !powerDown()) pageKeys.sample(buttons(),millis());
    };
    if (esp_timer_create(&timer,&keyTimer)!=ESP_OK)
        ESP_LOGW("board","Page keys limited to foreground polling");
#ifndef EEGO_A4_OPTICS
    if (startCardBus()) mountCard();
#endif
#endif
    powerReleased = !powerDown();
    return true;
}

bool card() { return mounted!=nullptr; }

#if FREEINK_DEVICE_EEGO_A4
void capturePages(bool enabled) {
    std::lock_guard guard(keyLock);
    if (!keyTimer || enabled==capturing) return;
    pageKeys.cancel();
    if (enabled) capturing=esp_timer_start_periodic(keyTimer,5000)==ESP_OK;
    else {
        capturing=false;
        esp_timer_stop(keyTimer);
    }
}
#endif

Input poll() {
#if FREEINK_DEVICE_EEGO_A4
    // The A4 driver shuts down the analog boost 500 ms after a refresh.
    // Leaving the glass biased darkens a stationary page.
    panel.controllerIdle();
#endif
    bool power = powerDown();
    if (!power) powerReleased = true;
#if FREEINK_DEVICE_EEGO_A4
    {
        std::lock_guard guard(keyLock);
        if (capturing && !power) {
            auto pages=pageKeys.take();
            if (pages.key!=Key::None) return pages;
        } else {
            auto key=pageKeys.ordinary(power && powerReleased ? Key::Power : buttons(),millis());
            if (key!=Key::None) return {key};
        }
    }
#ifdef EEGO_A4_PREDICT
    if (!power) {
        bool down=contact.touching();
        auto event=finger();
        if (!down && contact.touching() && a4::reading.ready()) wakeGrayPage();
        return event;
    }
#else
    if (!power) return finger();
#endif
#else
    auto key = press.update(power && powerReleased ? Key::Power : buttons(),millis());
    if (key!=Key::None) return {key};
#endif
    return {};
}

void pixel(int x, int y, bool black) {
    ink(panel.getFrameBuffer(),profile.displayHeight,profile.displayWidth,x,y,black);
}

#if FREEINK_DEVICE_EEGO_A4
void keepGraySession() {
    // A gray page after a binary menu requires a full monochrome seed.
    // Empty masks let the controller show black controls without losing
    // its known transition history between reading pages.
    if (grayPlanes && panel.canUpdateGrayscaleWindow()) grayPage=true;
}

void pagePixels(const uint8_t* base,const uint8_t* mask,int first,int y,int rows) {
    rotateMask(panel.getFrameBuffer(),base,first,y,rows,true);
    if (!mask) return;
    // The A4 combines the base frame with a single middle tone. Its low
    // plane stays empty, avoiding the second pulse used for four levels.
    if (!grayPlanes)
        grayPlanes=static_cast<uint8_t*>(heap_caps_calloc(2,frameSize,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    if (!grayPlanes) return;
    grayPage=true;
    rotateMask(grayPlanes+frameSize,mask,first,y,rows);
}
#endif

void clear() {
#if FREEINK_DEVICE_EEGO_A4
    if (grayPage) memset(grayPlanes+frameSize,0,frameSize);
    grayPage=false;
#endif
    panel.clearScreen(0xff);
}

#if FREEINK_DEVICE_EEGO_A4
static void displayPage(Display::RefreshMode mode,bool turn,void (*prepare)(void*),void* context) {
    panel.setReaderRefresh(turn);
#ifdef EEGO_A4_STAGE
    if (a4::reading.ready()) {
        if (grayPage && turn && mode==Display::FAST_REFRESH && panel.canUpdateGrayscaleWindow())
            panel.displayGrayBuffer(true);
        else a4::reading.confirmed=false;
        panel.setReaderRefresh(false);
        return;
    }
#endif
    if (grayPage && panel.displayGrayscaleBase(freeink::GrayscaleMode::Overlay,mode,false)) {
        panel.copyGrayscaleBuffers(grayPlanes,grayPlanes+frameSize);
        if (prepare) panel.setRefreshIdleHook(prepare,context);
        panel.displayGrayBuffer(true);
        panel.cleanupGrayscaleBuffers(panel.getFrameBuffer());
    } else {
        if (turn && prepare) panel.setRefreshIdleHook(prepare,context);
        panel.displayBuffer(mode,true);
    }
    panel.setReaderRefresh(false);
}
#endif

#if FREEINK_DEVICE_EEGO_A4
bool interruptLookahead() {
    // Probe the finger count without consuming the gesture or queued keys.
    // The normal poll loop still owns debouncing and gesture recognition.
    static uint32_t checked=0;
    auto now=millis();
    if (now-checked<10) return false;
    checked=now;
    uint8_t fingers=0;
    return !idleForBooks() || (readReg(touch,0x80,&fingers,1) && fingers);
}

bool idleForBooks() {
#ifdef EEGO_A4_PROGRESSIVE
    if (a4::reading.pending || (a4::reading.since && millis()-a4::reading.since<500)) return false;
#endif
    if (contact.touching() || powerDown() || buttons()!=Key::None) return false;
    std::lock_guard guard(keyLock);
    return !pageKeys.queued();
}
#endif

#ifdef EEGO_A4_PREDICT
static bool predictNext=false;
static a4::Turns pageTurns;
static std::unique_ptr<a4::Pigment> exposure;
static std::unique_ptr<a4::BlackHistory> blackHistory;

void invertReadingPage() {
    // Keep the AA mask at middle gray. Even binary text uses the gray
    // transport so a static night background never takes the mono pulse.
    auto base=panel.getFrameBuffer();
    for (unsigned i=0;i<frameSize;++i) base[i]=~base[i];
    grayPage=true;
}

bool setPageTurns(a4::Turns settings) {
    if (settings.waveform==a4::Waveform::DirectBlack) {
        if (!blackHistory) blackHistory.reset(new(std::nothrow) a4::BlackHistory);
        if (!grayPlanes)
            grayPlanes=static_cast<uint8_t*>(heap_caps_calloc(2,frameSize,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
        if (!blackHistory || !grayPlanes) {
            blackHistory.reset();
            return false;
        }
    } else if (settings.waveform!=a4::Waveform::Standard && !exposure) {
        exposure.reset(new(std::nothrow) a4::Pigment);
        if (!exposure) return false;
    }
    if (settings.waveform!=a4::reading.mode) {
        a4::reading.configure(settings.waveform,exposure.get(),blackHistory.get());
        predictNext=false;
    }
    pageTurns=settings;
    return true;
}
#ifdef EEGO_A4_PICTURE_CHECK
static unsigned hits=0;
unsigned stagedTurns() { return hits; }
#endif

bool canStage() {
    auto& state=a4::reading;
    return predictNext && grayPage && panel.canUpdateGrayscaleWindow() &&
           !state.ready() && state.confirmed && idleForBooks();
}
#endif

#ifdef EEGO_A4_STAGE
bool wakeGrayPage() {
    auto& state=a4::reading;
    if (!state.ready() || !state.confirmed) return false;
    state.waking=true;
    displayPage(Display::FAST_REFRESH,true,nullptr,nullptr);
    state.waking=false;
    return state.confirmed && state.ready();
}

bool stageGrayPage() {
    auto& state=a4::reading;
    if (!grayPage || !panel.canUpdateGrayscaleWindow() || state.pending || !state.confirmed)
        return false;
    state.transfer=a4::Reading::Transfer::Loading;
    displayPage(Display::FAST_REFRESH,true,nullptr,nullptr);
    return state.confirmed && state.transfer==a4::Reading::Transfer::Ready;
}
#endif

#ifdef EEGO_A4_PROGRESSIVE
void refinePage() {
    auto& state=a4::reading;
    if (!state.due(millis()) || contact.touching() || powerDown() || buttons()!=Key::None) return;
    {
        std::lock_guard guard(keyLock);
        if (pageKeys.queued()) return;
    }
    // The foreground still owns the last submitted base and edge mask.
    // Do not charge a refinement against the reader's page-clear interval.
#ifdef EEGO_A4_PANEL_CHECK
    auto start=esp_timer_get_time();
    pulses=0;
#endif
    state.refining=true;
    displayPage(Display::FAST_REFRESH,true,nullptr,nullptr);
    state.refining=false;
    state.pending=false;
    state.since=millis();
#ifdef EEGO_A4_PANEL_CHECK
    ESP_LOGI("Panel","refine gray=%d us=%lld busy=%u confirmed=%d",int(grayPage),
             esp_timer_get_time()-start,pulses ? unsigned(pulse.load()) : 0,int(state.confirmed));
#endif
}
#endif

void present(bool full,int interval,void (*prepare)(void*),void* context,[[maybe_unused]] bool reading) {
    // Background sync can publish many status snapshots while the visible
    // page stays identical. Count actual panel drives toward the next clear.
    static uint32_t prior = 0;
    static int turns = 0;
    auto current = esp_rom_crc32_le(0,panel.getFrameBuffer(),profile.displayWidth*profile.displayHeight/8);
#if FREEINK_DEVICE_EEGO_A4
    if (grayPage) current=esp_rom_crc32_le(current,grayPlanes+frameSize,frameSize);
#endif
#ifdef EEGO_A4_PROGRESSIVE
    // A menu or a different plane encoding cannot carry a partial erase.
    // A missing BUSY confirmation also makes the displayed frame uncertain.
    bool leaving=a4::reading.pending && (!reading || grayPage!=panel.canUpdateGrayscaleWindow());
    full=full || leaving || !a4::reading.confirmed;
    a4::reading.confirmed=true;
#endif
    if (!full && current==prior) return;
#if FREEINK_DEVICE_EEGO_A4
    const bool forced=full;
#endif
#ifdef EEGO_A4_PREDICT
    // Never suppress an explicit clear or recovery from an unconfirmed transfer.
    full = full || pageTurns.due(turns,interval,reading && grayPage);
#else
    full = full || (interval>0 && turns>=interval-1);
#endif
#ifdef EEGO_A4_PANEL_CHECK
    pulses=0;
    auto start=esp_timer_get_time();
#endif
    auto mode=full ? Display::FULL_REFRESH : Display::FAST_REFRESH;
#if FREEINK_DEVICE_EEGO_A4
    // Only consecutive reading pages with the same plane encoding can
    // use reading timings. Forced clears and menus keep the SDK drive.
    static bool lastReading=false;
    bool turn=reading && lastReading && !forced && grayPage==panel.canUpdateGrayscaleWindow() &&
              a4::readingDrive(grayPage,full);
#ifdef EEGO_A4_PROGRESSIVE
    if (!turn || full) a4::reading.pending=false;
#endif
#ifdef EEGO_A4_PREDICT
    // Monochrome turns keep the ordinary single-pass waveform.
    a4::reading.enabled=grayPage;
    bool hit=a4::reading.select({panel.getFrameBuffer(),grayPage ? grayPlanes+frameSize : nullptr},
                                turn && grayPage && !full);
#ifdef EEGO_A4_PICTURE_CHECK
    if (hit) ++hits;
#endif
    if (reading) ESP_LOGI("Panel","prediction hit=%d gray=%d full=%d",int(hit),int(grayPage),int(full));
#endif
    displayPage(mode,turn,prepare,context);
#ifdef EEGO_A4_PROGRESSIVE
    if (a4::reading.pending) a4::reading.since=millis();
    if (!a4::reading.confirmed) ESP_LOGE("Panel","Refresh unconfirmed, require a full page");
#endif
    lastReading=reading;
#else
    panel.displayBuffer(mode,true);
#endif
#ifdef EEGO_A4_PANEL_CHECK
    auto end=esp_timer_get_time();
    ESP_LOGI("Panel","wave=%s us=%lld short=%d pulses=%u busy=%u tail=%u frame=%08x",
             full ? "full" : "fast",end-start,int(turn && !full),unsigned(pulses.load()),
             pulses ? unsigned(pulse.load()) : 0,pulses ? unsigned(uint32_t(end)-rising.load()) : 0,unsigned(current));
#endif
    prior = current;
    turns = full || !interval ? 0 : turns+1;
#ifdef EEGO_A4_PREDICT
    if (reading && grayPage)
        a4::reading.presented({panel.getFrameBuffer(),grayPlanes+frameSize},full || !turn);
    // Keep memory available for rollback until a setting has been saved.
    if (!a4::reading.pigment) exposure.reset();
    if (!a4::reading.blackHistory) blackHistory.reset();
    predictNext=reading && !pageTurns.due(turns,interval,grayPage);
#endif
}

void light(int percent,int warmth) {
#if FREEINK_DEVICE_EEGO_A4
    uint32_t uid;
    if (freeink::readEegoA4Uid(uid) && freeink::eegoA4UidHasNoFrontlight(uid)) return;
    if (percent>0 && (lit || configureLamp())) {
        auto channels=mix(percent,warmth);
        int enable=(channels.warm ? 4 : 0) | (channels.cool ? 2 : 0);
        delay(2);
        if (writeReg(lamp,3,channels.warm) && writeReg(lamp,4,channels.cool) && writeReg(lamp,0,enable)) {
            lit = true;
            return;
        }
    }
    digitalWrite(lightPin,LOW);
    lit = false;
#else
    (void)percent;
    (void)warmth;
#endif
}

#ifdef EEGO_A4_OPTICS
bool measureLight(int percent,int warmth) {
    light(percent,warmth);
    return lit==(percent>0);
}
#endif

void powerOffDisplay() {
#ifdef EEGO_A4_PROGRESSIVE
    a4::reading.pending=false;
#endif
#ifdef EEGO_A4_PREDICT
    a4::reading.select({},false);
    predictNext=false;
#endif
    light(0);
    panel.deepSleep();
}

void sleep() {
    while (powerDown()) delay(20);
#if FREEINK_DEVICE_EEGO_A4
    rtc_gpio_pullup_dis(GPIO_NUM_8);
    rtc_gpio_pulldown_en(GPIO_NUM_8);
    auto wake = esp_sleep_enable_ext0_wakeup(GPIO_NUM_8,1);
#else
    auto wake = esp_sleep_enable_gpio_wakeup_on_hp_periph_powerdown(1ULL<<3,ESP_GPIO_WAKEUP_GPIO_LOW);
#endif
    if (wake!=ESP_OK) return;
    if (mounted && esp_vfs_fat_sdcard_unmount("/sdcard",mounted)!=ESP_OK) return;
    mounted = nullptr;
    powerOffDisplay();
#if FREEINK_DEVICE_EEGO_A4
    writeReg(touch,0xe0,0x88,20);
    digitalWrite(resetPin,LOW);
    gpio_hold_en(GPIO_NUM_3);
    digitalWrite(6,HIGH);
    gpio_hold_en(GPIO_NUM_6);
    gpio_hold_en(GPIO_NUM_12);
    i2c_master_bus_rm_device(touch);
    if (lamp) i2c_master_bus_rm_device(lamp);
    i2c_del_master_bus(bus);
    pinMode(1,INPUT);
    pinMode(2,INPUT);
#else
    digitalWrite(profile.display.rst,HIGH);
    gpio_hold_en(static_cast<gpio_num_t>(profile.display.rst));
#endif
    gpio_hold_en(static_cast<gpio_num_t>(profile.power.latch0));
    gpio_deep_sleep_hold_en();
    esp_deep_sleep_start();
}
}
