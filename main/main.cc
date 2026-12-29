#include "radio.h"
#include "paper.h"
#include "panel_pixels.h"
#ifdef EVENER_TURN_CHECK
#include "../trial/turn_check.h"
#endif
#ifdef EVENER_READING_CHECK
#include "../trial/reading_check.h"
#include "books/zip.h"
#endif
#include "typefaces.h"
#include "plus_hal.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_ota_ops.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#ifdef EVENER_SOUND_TRIAL
#include "../trial/sound.h"
#endif
#if defined(EVENER_TRIAL) || defined(EVENER_HOME)
#include "esp_system.h"
#endif

namespace {
using namespace evener;
static_assert(Screen::width == plus_hal::kNativeHeight && Screen::height == plus_hal::kNativeWidth);

#ifdef EVENER_HOME
bool pendingHome;
bool selectedHome() {
    auto* app = esp_ota_get_running_partition();
    esp_ota_img_states_t state;
    if (!app || app->address != 0x650000 || app->subtype != ESP_PARTITION_SUBTYPE_APP_OTA_1 ||
        esp_ota_get_state_partition(app, &state) != ESP_OK) return false;
    pendingHome = state == ESP_OTA_IMG_PENDING_VERIFY;
    return pendingHome || state == ESP_OTA_IMG_VALID;
}
#endif

#ifdef EVENER_TRIAL
// Leave the trial pending. On the next normal boot the loader selects CrossPoint.
bool validTrialBoot() {
    const auto* app = esp_ota_get_running_partition();
    esp_ota_img_states_t state;
    return app && app->subtype == ESP_PARTITION_SUBTYPE_APP_OTA_1 && app->address == 0x650000 &&
           esp_ota_get_state_partition(app, &state) == ESP_OK && state == ESP_OTA_IMG_PENDING_VERIFY;
}
#else
void confirmDisplay() {
    esp_ota_img_states_t state;
    if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) != ESP_OK ||
        state != ESP_OTA_IMG_PENDING_VERIFY) return;
    if (!plus_hal::PauseForFlash(10000)) {
        ESP_LOGE("Evener", "Cannot confirm startup while display is busy");
        return;
    }
    const auto result = esp_ota_mark_app_valid_cancel_rollback();
    plus_hal::ResumeAfterFlash();
    if (result != ESP_OK) ESP_LOGE("Evener", "Startup confirmation failed");
#ifdef EVENER_HOME
    if (result == ESP_OK && selectedHome() && !pendingHome) ESP_LOGI("Evener", "home=confirmed");
#endif
}
#endif

#if defined(EVENER_READING_CHECK) && !defined(EVENER_TRANSFER_CHECK)
bool checkJapanese(uint8_t* native) {
    auto start = esp_timer_get_time();
    auto page = renderJapaneseCheck();
    if (!page || !Screen::rotate(page->ink.data(),native)) return false;
    const auto crc = mz_crc32(0,native,Screen::nativeBytes);
    const auto rendered = esp_timer_get_time();
    constexpr uint32_t revision = 9000;
    if (!plus_hal::QueueMono(native,plus_hal::kNativeWidth,plus_hal::kNativeHeight,true,revision)) return false;
    while (plus_hal::DisplayBusy() && esp_timer_get_time()-rendered < 5000000) vTaskDelay(1);
    if (!plus_hal::DisplayHealthy() || plus_hal::DisplayedRevision() != revision) return false;
    ESP_LOGI("Evener","japanese_crc=%08x render_ms=%u panel_ms=%u",unsigned(crc),
             unsigned((rendered-start)/1000),unsigned((esp_timer_get_time()-rendered)/1000));
    // Leave the fixed specimen on the panel for visual inspection.
    vTaskDelay(pdMS_TO_TICKS(20000));
    return true;
}
#endif

void run(const plus_font::Font& font, uint8_t* portrait, uint8_t* native) {
    std::vector<uint8_t> nativeEdges;
    Screen screen;
#ifdef EVENER_READING_CHECK
    ReadingCheck check;
#ifdef EVENER_TRANSFER_CHECK
    check.stop();
#endif
    int64_t turnStart = 0, displayed = 0;
#endif
    screen.settingsError = !loadSettings(screen.settings,screen.display,screen.appearance);
#ifdef EVENER_TURN_CHECK
    screen.display.interval = 0;
    screen.display.night = false;
#endif
    if (!loadEditionStyle(screen.editionStyle)) screen.settingsError = true;
    auto apply = [&] { return applySettings(screen.display.active(screen.settings),screen.display.interval); };
    if (!apply()) screen.settingsError = true;
    else if (!screen.settingsError && screen.display.interval==refreshOff) ESP_LOGI("Evener","refresh=off");
    Snapshot initial;
#ifdef EVENER_HOME
    auto opening = esp_timer_get_time();
#endif
    const bool prepared = prepareRadio(initial);
    if (initial.issue) screen.openEdition();
#ifdef EVENER_HOME
    const bool savedPaper = bool(initial.issue);
    auto leadMs = unsigned((esp_timer_get_time()-opening)/1000);
#endif
    IdleTimer idle;
    bool clean = false;
    Snapshot last;
    uint32_t revision = 0, newsRevision = 0;
    int64_t openingUntil = 0, newsAt = 0;
    bool queued = false, wasHome = false;
    bool dirty = true, started = false, loginVisible = false, passwordVisible = false, comparing = false;
    for (;;) {
        // The worker and the panel publish independently. Poll a reading
        // page at one scheduler tick so a cached turn need not wait 40 ms.
        vTaskDelay(screen.booksVisible() || screen.editionVisible() ? 1 : pdMS_TO_TICKS(40));
        if (plus_hal::PollPowerOff()) {
#ifdef EVENER_TRIAL
            // Deep sleep can bypass the bootloader's normal rollback check.
            esp_restart();
#else
            if (started) requestSleep();
            else plus_hal::PowerOff();
#endif
        }
        const bool blocked = plus_hal::IsStandby() || plus_hal::DisplayBusy();
        const bool visible = !blocked && revision && plus_hal::DisplayedRevision() == revision && plus_hal::DisplayHealthy();
        if (started) {
            const bool ready = visible && !dirty && screen.conversationVisible() &&
                               last.reading && last.reading->canDictate() &&
                               last.tailnet.stage == Stage::Online && last.sound == Sound::Idle &&
                               (!last.review || (!last.review->uncertain && !last.review->sending && !last.review->retryAudio));
            if (pollTalkKey(ready && !last.hasDraft(), screen.replacement(), last)) {
                screen.beginTake();
                plus_hal::InvalidateTouches();
                dirty = true;
            }
        }
        if (blocked) continue;
        if (!screen.editionVisible()) newsAt = 0;
        if (visible && newsAt && revision != newsRevision && last.issue && !last.issue->busy && !dirty && queued) {
            ESP_LOGI("Evener","news_ms=%u",unsigned((esp_timer_get_time()-newsAt)/1000));
            newsAt = 0;
        }
#ifdef EVENER_READING_CHECK
        if (visible && !displayed) {
            displayed = esp_timer_get_time();
            if (turnStart) ESP_LOGI("Evener","turn_us=%lld", (long long)(displayed-turnStart));
#ifdef EVENER_TURN_CHECK
            if (turnStart && check.atTurns()) {
                const bool control = turns.baseline();
                if (!turns.stopped()) {
                    ESP_LOGI("Evener","press_us=%u step=%u baseline=%d",
                             unsigned(uint32_t(displayed)-turns.pressTime()), turns.number(), int(control));
                }
                turns.displayed();
            }
#endif
            turnStart = 0;
        }
#endif
#if defined(EVENER_TRIAL) || defined(EVENER_HOME)
        static uint32_t inspected = 0;
        if (visible && inspected != revision && last.books && screen.booksVisible()) {
            inspected = revision;
            const auto& b = *last.books;
            auto phase = b.opening ? "opening" : !b.error.empty() ? "failed" : b.mode == books::Mode::Shelf ? "shelf" :
                b.mode == books::Mode::Contents ? "contents" : b.mode != books::Mode::Reading ? "menu" :
                b.sheet && b.sheet->pictures.size() ? "illustrated" : "page";
            ESP_LOGI("Evener", "books=%s",phase);
        }
        if (visible && inspected != revision && last.issue && (screen.editionVisible() || screen.homeVisible())) {
            inspected = revision;
            auto& issue = *last.issue;
            auto phase = screen.homeVisible() ? "home" : !issue.error.empty() ? "failed" :
                         !issue.code.empty() ? "approval" : !issue.paired ? "signin" :
                         issue.article ? "article" : issue.directory ? "feeds" : "inbox";
            if (screen.editionVisible() && issue.front && issue.paper && !issue.article && !issue.storage)
                ESP_LOGI("Evener","paper=visible sections=%u",unsigned(issue.paper->sections.size()));
            else if (!issue.busy)
                ESP_LOGI("Evener", "edition=%s rows=%u", phase, unsigned(issue.stories.size()));
        }
        if (visible && inspected != revision && last.reading) {
            inspected = revision;
            auto& page = *last.reading;
#ifdef EVENER_SOUND_TRIAL
            if (!page.comparison.empty())
                ESP_LOGI("Evener", "comparison_digest=%s", trialDigest(page.comparison).c_str());
#endif
            if (page.paired && !page.busy && !page.conversation)
                ESP_LOGI("Evener", "paired rows=%u error=%u", unsigned(page.sessions.size()), unsigned(!page.problem.empty()));
            if (page.conversation && !page.busy && last.sound == Sound::Idle) {
                if (!last.review) ESP_LOGI("Evener", "voice=conversation");
                else if (last.review->draft.empty()) ESP_LOGI("Evener", "voice=empty");
#ifdef EVENER_SOUND_TRIAL
                else ESP_LOGI("Evener", "draft_digest=%s", trialDigest(last.review->draft).c_str());
#else
                else ESP_LOGI("Evener", "voice=draft");
#endif
            }
        }
#endif
        if (visible) soundDisplayed(last.sound);
        if (visible && !started) {
#if !defined(EVENER_TRIAL) && !defined(EVENER_HOME)
            confirmDisplay();
#endif
#ifdef EVENER_HOME
            if (savedPaper)
                ESP_LOGI("Evener","lead_ms=%u first_frame_ms=%u",leadMs,unsigned(esp_timer_get_time()/1000));
#endif
            initial.issue.reset();
            if (prepared) startRadio();
            started = true;
            dirty = true;
        }
#ifdef EVENER_HOME
        // The initial splash alone says nothing about the library or Home.
        // Leave rollback armed if either app worker fails its startup check.
        if (visible && pendingHome && (screen.homeVisible() || savedPaper) && last.books && homeReady()) {
            confirmDisplay();
            if (pendingHome) {
                ESP_LOGE("Evener", "Home startup incomplete");
                return;
            }
        }
#endif
#ifdef EVENER_EDITION_CHECK
        static bool opened = false;
        if (!opened && visible && !dirty && last.issue && screen.homeVisible()) {
            for (auto button : screen.controls()) if (button.action == Action::Edition) {
                Profile request;
                opened = screen.touch(button.x+button.width/2,button.y+button.height/2,request) == Action::Edition;
                dirty = true;
                break;
            }
        }
#endif
        if (visible && !dirty) {
            int x, y;
            int steps = plus_hal::PollVolumeDelta();
            auto touch = [&] {
                bool input = plus_hal::PollTouch(&x, &y);
#ifdef EVENER_READING_CHECK
#ifdef EVENER_TURN_CHECK
                if (input) turns.stop();
                if (check.atTurns()) {
                    if (screen.booksVisible() && last.books && last.books->mode == books::Mode::Reading) {
                        const auto idle = esp_timer_get_time()-displayed;
                        turns.request(idle);
                        if (turns.reference(idle)) {
                            check.stop();
                            for (const auto& button : screen.controls()) {
                                if (button.action != Action::CleanScreen) continue;
                                x = button.x + button.width/2;
                                y = button.y + button.height/2;
                                return true;
                            }
                        }
                    }
                    if (turns.stopped()) ESP_LOGW("Evener","turn_check=interrupted");
                    else return false;
                }
                if (turns.stopped()) check.stop();
#endif
                if (input) check.stop();
                else if (esp_timer_get_time()-displayed >= check.pauseUs()) {
                    // Books keeps an immutable visible page while the radio connects.
                    input = check.tap(screen, last, snapshot().tailnet.stage, revision, x, y);
                }
#endif
                return input;
            };
#ifdef EVENER_READING_CHECK
            if (steps) {
#ifdef EVENER_TURN_CHECK
                if (check.atTurns() && turns.accept(steps)) turnStart = esp_timer_get_time();
                else
#endif
                check.stop();
            }
#endif
            auto turn = screen.scroll(steps);
            if (turn != Action::None) {
#ifdef EVENER_TRIAL
                ESP_LOGI("Evener", "scroll=%s", steps > 0 ? "up" : "down");
#endif
                plus_hal::InvalidateTouches();
                if (screen.editionVisible()) {
                    newsRevision = revision;
                    newsAt = esp_timer_get_time();
                }
                if (turn == Action::Reader) handleAction(turn, {}, screen.command());
                else if (turn == Action::Book) bookAction(turn, screen.book());
                else if (turn == Action::News) newsAction(turn, screen.news());
                else dirty = true;
            } else if (touch()) {
                Profile request;
                const auto previous = screen.settings;
                const auto display = screen.display;
                const auto appearance = screen.appearance;
                const auto style = screen.editionStyle;
                const Action action = screen.touch(x, y, request);
#ifdef EVENER_READING_CHECK
                if (action == Action::Book &&
                    (screen.book().op == books::Op::Previous || screen.book().op == books::Op::Next))
                    turnStart = esp_timer_get_time();
#endif
                if (action == Action::None) continue;
                if (screen.editionVisible()) {
                    newsRevision = revision;
                    newsAt = esp_timer_get_time();
                }
                if (action != Action::Key && action != Action::Erase) plus_hal::InvalidateTouches();
                if (action == Action::Typography) {
                    if (style != screen.editionStyle) saveEditionStyle(screen.editionStyle);
                } else if (appearance != screen.appearance) {
                    screen.settingsError = !requestSettingsSave(screen.appearance);
                    clean = true;
                } else if (display != screen.display) {
                    if (display.night != screen.display.night) clean = true;
                    screen.settingsError = !apply();
#ifndef EVENER_TURN_CHECK
                    // The benchmark overrides the display profile in RAM only.
                    if (!screen.settingsError) screen.settingsError = !requestSettingsSave(screen.display);
#endif
                } else if (previous != screen.settings) {
                    screen.settingsError = !apply() || !requestSettingsSave(screen.settings);
                } else if (action == Action::Standby) {
                    if (enterStandby(plus_hal::LastUserActivityUs())) continue;
                } else if (action == Action::CleanScreen) clean = true;
#ifdef EVENER_TRIAL
                // A normal reset rolls the unconfirmed trial back to app0.
                else if (action == Action::RestartCrossPoint && validTrialBoot()) esp_restart();
#endif
                else if (action == Action::Books || action == Action::Book) {
                    if (action == Action::Books) openingUntil = esp_timer_get_time()+150000;
                    bookAction(action, screen.book());
                } else if (action == Action::Edition || action == Action::News || action == Action::Home)
                    newsAction(action, screen.news());
                else if (action != Action::EditionMenu && action != Action::SessionMenu && action != Action::Reveal) handleAction(action, request, screen.command(), last.review, screen.takeRevision());
                // The worker publishes these results. Drawing the old page first wastes a frame.
                dirty = action != Action::Reader && action != Action::News && action != Action::Book &&
                        action != Action::CancelAudio && !editsDraft(action);
            }
        }
        Snapshot state = started ? snapshot() : initial;
        // The first PCM block triggers the single Listening frame.
        if (state.sound == Sound::Preparing) continue;
        const auto activity = plus_hal::LastUserActivityUs();
        const bool sleep = idle.expired(screen.settings.sleepMinutes, activity, esp_timer_get_time(), state.holdAwake() || screen.writing());
        // A fast card scan should cost one panel update. Let slower cards
        // show the opening screen without holding up Home or the radio.
        if (dirty && screen.booksVisible() && state.books == last.books &&
            esp_timer_get_time() < openingUntil) continue;
        const bool transferPage = screen.booksVisible() && state.books && state.books->mode == books::Mode::Receive;
        const bool transferChanged = (transferPage || screen.homeVisible()) && state.incoming != last.incoming;
        const bool same = !transferChanged && (screen.booksVisible() ? state.books == last.books : !state.needsRefresh(last));
        if (!dirty && visible && same) {
            if (sleep) enterStandby(activity);
            continue;
        }

#ifdef EVENER_READING_CHECK
        auto compose = esp_timer_get_time();
#endif
        screen.draw(font, portrait, state);
        sessionListVisible(screen.sessionListVisible());
#ifdef EVENER_READING_CHECK
        auto rotate = esp_timer_get_time();
#endif
#ifdef EVENER_TURN_CHECK
        const bool baseline = turns.baseline();
#else
        constexpr bool baseline = false;
#endif
        const auto rotation = baseline ? Screen::Rotation{Screen::rotate(portrait, native),false} :
            screen.rotateFrame(portrait, native, state);
        const bool edgesChanged = screen.rotateEdges(nativeEdges);
#ifdef EVENER_READING_CHECK
        // QueueMono can switch to the higher priority display task before it
        // returns. Stop the paint timer before that handoff.
        const auto painted = esp_timer_get_time();
#endif
        const bool login = screen.showsLogin(state);
        const bool comparison = state.reading && !state.reading->comparison.empty();
        // A partial refresh can leave the password legible on e-paper.
        // Solid black regions on Snow Crash Home need a clean base on entry.
        const bool full = clean || screen.needsHomeClear(wasHome) || comparing != comparison ||
                          !visible || login != loginVisible ||
                          (passwordVisible && !screen.showsPassword()) ||
                          (login && state.tailnet.detail != last.tailnet.detail);
        if (!rotation.changed && !edgesChanged && queued && !full) {
            if (state.issue != last.issue) newsAt = 0;
            last = std::move(state);
            dirty = false;
            continue;
        }
        uint8_t directions = 0;
        if (screen.booksVisible() && state.books && state.books->mode == books::Mode::Reading) {
            for (const auto& button : screen.controls()) {
                if (button.book.op == books::Op::Previous) directions |= PageKeys::previous;
                if (button.book.op == books::Op::Next) directions |= PageKeys::next;
            }
        }
        setPageKeys(directions);
        queued = nativeEdges.empty() ?
            plus_hal::QueueMono(native, plus_hal::kNativeWidth, plus_hal::kNativeHeight, full, revision + 1) :
            plus_hal::QueueDirectGray(native, nativeEdges.data(), screen.display.night, full, revision + 1);
        dirty = !queued;
        if (queued) {
#ifdef EVENER_READING_CHECK
            displayed = 0;
            if (turnStart) {
                ESP_LOGI("Evener","panel_reuse=%d",int(rotation.reused));
                ESP_LOGI("Evener","paint_us=%lld draw=%lld rotate=%lld",
                         (long long)(painted-turnStart),(long long)(rotate-compose),(long long)(painted-rotate));
            }
#endif
            clean = false;
            ++revision;
            wasHome = screen.homeVisible();
            loginVisible = login;
            passwordVisible = screen.showsPassword();
            comparing = comparison;
            last = std::move(state);
        }
    }
}
}

#ifdef EVENER_CARD_BENCH
extern "C" void edition_card_benchmark();
#endif

extern "C" void app_main() {
#ifdef EVENER_TRIAL
    if (!validTrialBoot()) {
        ESP_LOGE("Evener", "Expected a pending trial in app1");
        return;
    }
#else
#ifdef EVENER_HOME
    if (!selectedHome()) {
        ESP_LOGE("Evener", "Invalid Home slot");
        return;
    }
    if (!pendingHome) ESP_LOGI("Evener", "home=selected");
#endif
    plus_hal::EarlyWakeGate();
#endif
    const auto result = nvs_flash_init();
    if (result != ESP_OK) {
        ESP_LOGE("Evener", "Preserving unreadable NVS (%s)", esp_err_to_name(result));
        return;
    }
    std::string error;
    if (!plus_hal::Init(&error)) {
        ESP_LOGE("Evener", "Board init failed (%s)", error.c_str());
        return;
    }
#ifdef EVENER_CARD_BENCH
    if (!plus_hal::TfMounted()) {
        ESP_LOGE("Evener", "cardbench missing");
        return;
    }
    edition_card_benchmark();
    return;
#endif
#ifdef EVENER_READING_CHECK
    auto board = esp_timer_get_time();
#endif
    const auto& font = evener::BodyFont();
#ifdef EVENER_READING_CHECK
    ESP_LOGI("Evener","board_ms=%u font_ms=%u",unsigned(board/1000),
             unsigned((esp_timer_get_time()-board)/1000));
#endif
    if (!font.valid()) {
        ESP_LOGE("Evener", "Cannot open font");
        return;
    }
    const auto caps = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
    auto* portrait = static_cast<uint8_t*>(heap_caps_malloc(Screen::bytes, caps));
    auto* native = static_cast<uint8_t*>(heap_caps_calloc(1, Screen::nativeBytes, caps));
    if (!portrait || !native) {
        heap_caps_free(portrait);
        heap_caps_free(native);
        ESP_LOGE("Evener", "Cannot allocate display buffers");
        return;
    }
#if defined(EVENER_READING_CHECK) && !defined(EVENER_TRANSFER_CHECK)
    if (!checkJapanese(native)) {
        ESP_LOGE("Evener","Japanese panel check failed");
        return;
    }
#endif
    run(font, portrait, native);
}
