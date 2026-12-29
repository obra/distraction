#include "radio.h"
#if defined(EVENER_READING_CHECK) && !defined(EVENER_TRANSFER_CHECK)
#include "../trial/japanese.h"
#endif
#include "microlink/taildrop.h"
#include "microphone.h"
#include "setup_sound.h"
#include "wire.h"
#include "voice.h"
#include "../tools/draft.h"
#include "driver/gpio.h"
#include "metalio-e-ink4-plus/config.h"
#include "esp_timer.h"
#include <sodium.h>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>
#include "plus_hal.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_netif_sntp.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"
#include <atomic>
#include <mutex>
#ifdef EVENER_EDITION_CHECK
#include "../trial/edition_check.h"
#endif
#ifdef EVENER_TRANSFER_CHECK
#include "../trial/transfer_check.h"
#endif
#ifdef EVENER_SOUND_TRIAL
#include "../trial/sound.h"
#include "hal/usb_serial_jtag_ll.h"
#endif

namespace {
using namespace evener;
std::mutex guard;
Profile profile;
uint32_t attemptedOn = 0, reportedOn = 0;
bool pending = false, storageError = false;
SettingsUpdates<DeviceSettings> settingsUpdates;
SettingsUpdates<DisplaySettings> displayUpdates;
SettingsUpdates<Appearance> appearanceUpdates;
std::atomic<books::ReadingSettings> pendingStyle{books::ReadingSettings{}};
Status status;
std::atomic<bool> synced{false}, retry{false}, sleepRequested{false};
std::atomic<Sound> sound{Sound::Idle};
std::atomic<Sound> displayedSound{Sound::Idle};
std::atomic<bool> cancelAudio{false};
std::atomic<uint32_t> listeningStandbyRevision{0};
bool workerStarted = false;
TaskHandle_t radioTask = nullptr;
TaskHandle_t libraryTask = nullptr;
books::Request bookRequest;
std::shared_ptr<const books::View> bookView;
std::string progress;
int64_t saveAt = 0;
bool loadingBook = false;
std::atomic<bool> immersive{false}, saveImmersive{false};
std::atomic<bool> dropEnabled{false}, dropRunning{false}, saveDrop{false};
bool dropAvailable = false;
std::atomic<uint32_t> dropConnection{0};
std::shared_ptr<const books::Transfer> dropState;
std::vector<std::string> delivered;
#ifdef EVENER_HOME
std::atomic<bool> libraryReady{false};
#endif
std::atomic<uint32_t> pressedAt{0};
std::atomic<bool> held{false};
std::atomic<Action> edit{Action::None};
std::shared_ptr<const DraftView> review;
std::shared_ptr<const Revision> revision;
Draft draft;
Hubs hubs;
std::vector<std::string> hubAddresses;
std::map<std::string, DraftShelf> drafts;
DraftShelf& shelf() {
    return drafts[hubs.current().authority()];
}
std::shared_ptr<const DraftLocations> kept;
std::atomic<size_t> replacement{std::string::npos};

#ifdef EVENER_SOUND_TRIAL
std::atomic<bool> probe{false};
int64_t testRelease = 0;

void pollSoundTrial(Reader& reader, bool online) {
    static TrialInput input;
    if (esp_timer_get_time() > 1800000000LL) return;
    // The driverless USB console has no RX ring buffer. Nonblocking VFS
    // reads only check that buffer, so poll the hardware FIFO directly.
    uint8_t bytes[32];
    int count = usb_serial_jtag_ll_read_rxfifo(bytes, sizeof(bytes));
    for (int i = 0; i < count; ++i) {
        auto action = input.feed(bytes[i]);
        if (action == TrialAction::Up) testRelease = 0;
        if (action == TrialAction::None || !online || plus_hal::IsStandby() || sleepRequested ||
            sound == Sound::Starting || sound == Sound::Listening) continue;
        auto view = reader.view();
        if (!view || view->busy || !view->comparison.empty()) continue;
        if (view->paired) {
            if (action == TrialAction::Open && !view->conversation && !view->sessions.empty())
                reader.submit({Operation::Open, view->sessions.front().ref});
            if (action == TrialAction::Down && view->conversation && sound == Sound::Idle)
                testRelease = esp_timer_get_time() + 10000000;
            continue;
        }
        if (action != TrialAction::Probe && action != TrialAction::Pair) continue;
        probe = action == TrialAction::Probe;
        handleAction(Action::Listen, {}, {});
    }
}
#endif

bool loadProfile() {
    nvs_handle_t handle;
    auto result = nvs_open("evener", NVS_READONLY, &handle);
    if (result == ESP_ERR_NVS_NOT_FOUND) return true;
    if (result != ESP_OK) return false;
    Profile saved;
    size_t size = sizeof(saved);
    result = nvs_get_blob(handle, "wifi", &saved, &size);
    nvs_close(handle);
    if (result == ESP_ERR_NVS_NOT_FOUND) return true;
    if (result != ESP_OK || size != sizeof(saved) || !saved.valid()) return false;
    profile = saved;
    return true;
}

bool writeSettings(const char* key, const void* data, size_t size) {
    if (!plus_hal::PauseForFlash(10000)) return false;
    nvs_handle_t handle;
    auto result = nvs_open("evener", NVS_READWRITE, &handle);
    if (result == ESP_OK) {
        result = nvs_set_blob(handle, key, data, size);
        if (result == ESP_OK) result = nvs_commit(handle);
        nvs_close(handle);
    }
    plus_hal::ResumeAfterFlash();
    return result == ESP_OK;
}

std::string readSettings(const char* key) {
    nvs_handle_t handle;
    auto result = nvs_open("evener", NVS_READONLY, &handle);
    if (result == ESP_ERR_NVS_NOT_FOUND) return {};
    if (result != ESP_OK) {
        storageError = true;
        return {};
    }
    std::string bytes(Hubs::limit * 536, 0);
    size_t length = bytes.size();
    result = nvs_get_blob(handle, key, bytes.data(), &length);
    nvs_close(handle);
    if (result == ESP_ERR_NVS_NOT_FOUND) return {};
    if (result != ESP_OK) {
        storageError = true;
        return {};
    }
    return bytes.substr(0, length);
}

Hub loadHub() {
    auto bytes = readSettings("hub");
    if (!bytes.empty() && !hubs.restore(bytes)) storageError = true;
    hubAddresses = hubs.addresses();
    return hubs.current();
}

std::string readInvitation() {
    if (!plus_hal::TfMounted()) return {};
    auto file = fopen("/sdcard/evener.invite", "rb");
    if (!file) return {};
    std::string text(2324, 0);
    size_t length = fread(text.data(), 1, text.size(), file);
    const bool complete = feof(file) && !ferror(file);
    fclose(file);
    if (!complete) return {};
    text.resize(length);
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) text.pop_back();
    return text;
}

bool commitHubs(Hubs updated, bool pairing) {
    auto record = updated.stored();
    if (record.empty() || !writeSettings("hub", record.data(), record.size())) return false;
    const auto selected = updated.current();
    bool changed = selected.authority() != hubs.current().authority();
    hubs = std::move(updated);
    if (pairing) drafts.erase(selected.authority());
    if (changed || pairing) draft = {};
    std::lock_guard lock(guard);
    hubAddresses = hubs.addresses();
    if (changed || pairing) {
        review.reset();
        kept = std::make_shared<DraftLocations>(shelf().locations());
    }
    return true;
}

bool saveHub(const Hub& hub) {
    Hubs updated = hubs;
    return updated.pair(hub) && commitHubs(std::move(updated), true);
}

Hub selectHub(Operation op, const std::string& address) {
    Hubs updated = hubs;
    const bool forget = op == Operation::ForgetHub;
    if (!(forget ? updated.forget(address) : updated.select(address))) return {};
    if (!commitHubs(std::move(updated), false)) return {};
    if (forget) drafts.erase(address);
    return hubs.current();
}

Wire wire;
Reader reader(wire, readInvitation, saveHub, Follow::Conversation, selectHub);

std::unique_ptr<Edition> edition;
std::atomic<bool> readingNews = false, openingCatalog = false, browsingSessions = false;

#ifdef EDITION_HOST
bool saveEdition(const Hub& access) {
    auto record = access.stored();
    return !record.empty() && writeSettings("edition", record.data(), record.size());
}

bool saveBudget(unsigned mib) {
    auto value = std::to_string(mib);
    return writeSettings("editionMiB",value.data(),value.size());
}
#endif

uint32_t currentConnection(Profile& joined) {
    std::lock_guard lock(guard);
    const auto wifi = pocket::WifiConnectionSnapshot();
    if (!wifi.connected || wifi.connecting || wifi.ip.empty()) return 0;
    if (pending && wifi.connection_id != attemptedOn && profile.joined(wifi)) {
        joined = profile;
        pending = false;
    }
    return wifi.connection_id;
}

void publish(uint32_t connection, const Status& next) {
    std::lock_guard lock(guard);
    if (status.stage != next.stage) {
        ESP_LOGI("Evener", "stage=%d internal_min=%u largest_dma=%u psram=%u worker_stack=%u",
                 int(next.stage), unsigned(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL)),
                 unsigned(heap_caps_get_largest_free_block(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL)),
                 unsigned(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)),
                 unsigned(uxTaskGetStackHighWaterMark(nullptr)));
    }
    dropConnection = next.stage == Stage::Online ? connection : 0;
    status = next;
    reportedOn = connection;
}

bool stillOnline(uint32_t connection) {
    const auto wifi = pocket::WifiConnectionSnapshot();
    return wifi.connected && !wifi.connecting && connection == wifi.connection_id &&
           tunnelConnected();
}

bool stoppedListening() {
    return cancelAudio || sleepRequested || plus_hal::IsStandby() ||
           listeningStandbyRevision != plus_hal::StandbyRevision();
}

bool waitForPrompt(Sound prompt) {
    const auto deadline = esp_timer_get_time() + 10000000;
    while (displayedSound != prompt) {
        if (stoppedListening() || esp_timer_get_time() >= deadline) return false;
        vTaskDelay(1);
    }
    return !stoppedListening();
}

Sound beginCapture(uint32_t connection, Microphone& mic, Microphone::Block& slots, Sound prompt) {
    if (!waitForPrompt(sound.load())) return Sound::Interrupted;
    if (!mic.open(cancelAudio)) return Sound::Unavailable;
    if (stoppedListening()) return Sound::Idle;
    // Prove the external clock is running, then stop RX for the e-ink refresh.
    if (!mic.read(slots) || !mic.pause()) return Sound::Unavailable;
    if (stoppedListening()) return Sound::Idle;
    sound = prompt;
    if (!waitForPrompt(prompt)) return Sound::Interrupted;
    if (!stillOnline(connection)) return Sound::Idle;
    if (!mic.start() || !mic.read(slots)) return Sound::Unavailable;
    return prompt;
}

// Keep the microphone on the worker and release its DMA buffers before a Hub claim.
Sound listenForHub(uint32_t connection, std::string& invitation) {
    Microphone mic;
    Microphone::Block slots;
    std::unique_ptr<SetupSound> receiver(new (std::nothrow) SetupSound);
    if (!receiver) return Sound::Unavailable;
    auto result = beginCapture(connection, mic, slots, Sound::Listening);
    if (result != Sound::Listening) return result;
    ESP_LOGI("Evener", "setup_sound=listening");
    auto now = esp_timer_get_time();
    const auto deadline = now + 20000000;
    auto nextCheck = now + 200000;
#ifdef EVENER_SOUND_TRIAL
    SoundLevels levels;
    unsigned tones = 0;
#endif
    while (now < deadline) {
        if (stoppedListening()) return Sound::Idle;
        if (now >= nextCheck) {
            if (!stillOnline(connection)) return Sound::Idle;
            nextCheck = now + 200000;
        }
        invitation = receiver->feed(slots, Microphone::frames);
#ifdef EVENER_SOUND_TRIAL
        levels.add(slots, Microphone::frames);
        const auto& decoder = receiver->progress();
        if (decoder.hops && decoder.history[(decoder.hops-1) % CHIRP_HISTORY] >= 0) ++tones;
#endif
        if (!invitation.empty()) return Sound::Idle;
        if (!mic.read(slots)) return Sound::Interrupted;
        now = esp_timer_get_time();
    }
#ifdef EVENER_SOUND_TRIAL
    const auto& decoder = receiver->progress();
    ESP_LOGI("Evener", "audio frames=%u left=%d right=%d clipped=%u tones=%u valid=%u rejected=%u progress=%u",
             levels.frames, levels.left, levels.right, levels.clipped, tones,
             decoder.valid_frames, decoder.rejected_frames, chirp_progress(&decoder));
#endif
    return Sound::Timeout;
}

void pairBySound(uint32_t connection) {
    std::string invitation;
    auto result = connection ? listenForHub(connection, invitation) : Sound::Idle;
#ifdef EVENER_SOUND_TRIAL
    if (probe) {
        probe = false;
        if (!invitation.empty()) {
            ESP_LOGI("Evener", "probe_digest=%s", trialDigest(invitation).c_str());
            sodium_memzero(invitation.data(), invitation.size());
            sound = Sound::Idle;
            return;
        }
    }
#endif
    // The full route check waits on the TCP/IP thread. Keep it outside capture.
    const bool received = !invitation.empty() && stillOnline(connection) && tunnelStatus().stage == Stage::Online;
    const char* event = "cancelled";
    if (stoppedListening()) result = Sound::Idle;
    else if (received) {
        reader.submit({.op = Operation::Pair, .invitation = std::move(invitation)});
        event = "received";
    } else if (result == Sound::Unavailable) event = "unavailable";
    else if (result == Sound::Interrupted) event = "interrupted";
    else if (result == Sound::Timeout) event = "timeout";
    ESP_LOGI("Evener", "setup_sound=%s", event);
    sound = result;
}

using Samples = std::unique_ptr<int16_t, decltype(&heap_caps_free)>;
// Only an explicit busy response offers a retry, with one take kept in PSRAM.
Samples busyTake{nullptr, heap_caps_free};
size_t busySamples = 0;

void showDraft(const char* message, bool sending = false) {
    auto page = std::make_shared<DraftView>();
    page->cloud = true;
    page->draft = draft.text;
    page->cursor = draft.cursor;
    page->message = message;
    page->uncertain = !draft.mutation.empty();
    page->sending = sending;
    page->retryAudio = bool(busyTake);
    std::lock_guard lock(guard);
    review = std::move(page);
}

bool matches(const Conversation& chat) {
    return draft.ref == chat.session.ref && draft.instance == chat.instance && !chat.instance.empty();
}

void editDraft(Action action, bool online) {
    if (action==Action::Revise) {
        std::shared_ptr<const Revision> change;
        std::shared_ptr<const DraftView> source;
        {
            std::lock_guard lock(guard);
            change=std::move(revision);
            source=review;
        }
        auto chat=reader.view()->conversation;
        if (change && change->apply(chat,source,draft))
            showDraft("Review before sending.");
        else if (chat && matches(*chat))
            showDraft("Draft changed. Check the text.");
        return;
    }
    if (action == Action::DropAudio) {
        busyTake.reset();
        if (!draft.text.empty()) {
            showDraft("Take discarded. Draft kept.");
            return;
        }
        action = Action::CloseDraft;
    }
    if (action == Action::KeepDraft) {
        if (!shelf().keep(draft)) {
            showDraft("Could not keep another draft.");
            return;
        }
        std::lock_guard lock(guard);
        kept = std::make_shared<DraftLocations>(shelf().locations());
        review.reset();
        return;
    }
    if (action == Action::ResumeDraft) {
        auto chat = reader.view()->conversation;
        if (chat && shelf().resume(draft, chat->session.ref, chat->instance)) {
            {
                std::lock_guard lock(guard);
                kept = std::make_shared<DraftLocations>(shelf().locations());
            }
            showDraft(draft.mutation.empty() ? "Tap a word to correct it. Hold AI to append." :
                                               "Retry checks the receipt.");
        }
        return;
    }
    if (action == Action::CloseDraft) {
        draft = {};
        std::lock_guard lock(guard);
        review.reset();
        return;
    }
    if (action == Action::UndoWord) {
        draft.undoWord();
        showDraft("Hold AI to append.");
        return;
    }
    if (action != Action::Send || draft.text.empty()) return;
    auto chat = reader.view()->conversation;
    if (!online || !chat || !matches(*chat)) {
        showDraft("Check connection and session.");
        return;
    }
    showDraft("Checking with Hub...", true);
    const auto& hub = reader.pairedHub();
    if (draft.mutation.empty() && !draft.prepare(wire, hub)) {
        showDraft("Cannot send. Draft kept.");
        return;
    }
    auto result = draft.deliver(wire, hub);
    if (result == Delivery::Unknown) showDraft("Retry checks the receipt.");
    else if (result == Delivery::Refused)
        showDraft(chat->starting() ? "Check Hub launch settings. Draft kept." : "Cannot send. Draft kept.");
    else {
        auto started = std::move(draft.startedRef);
        editDraft(Action::CloseDraft, online);
        reader.submit(started.empty() ? Request{Operation::Refresh} : Request{Operation::Started, started});
    }
}

constexpr size_t maxSamples = 30 * 16000;

const char* captureVoice(uint32_t connection, int16_t* pcm, size_t& count) {
    if (!stillOnline(connection)) return "Connection lost. Take discarded.";
    VoiceTake take(pcm, maxSamples);
    Microphone mic;
    if (!mic.open(cancelAudio, &take)) return "Microphone unavailable.";
    static_assert(maxSamples % Microphone::frames == 0);
    auto progress = esp_timer_get_time();
    auto nextCheck = progress + 200000;
    while (held && !stoppedListening() && count < maxSamples) {
        auto received = take.count();
        auto now = esp_timer_get_time();
        if (received != count) {
            if (!count) {
                sound = Sound::Recording;
                ESP_LOGI("Evener", "capture_ms=%u", unsigned(uint32_t(now/1000)-pressedAt.load()));
                ESP_LOGI("Evener", "voice=recording");
            }
            count = received;
            progress = now;
        }
        if (take.failed() || now-progress > 100000) return "Audio interrupted. Try again.";
        if (now >= nextCheck) {
            if (!stillOnline(connection)) return "Connection lost. Take discarded.";
            nextCheck = now + 200000;
        }
        vTaskDelay(1);
    }
    if (!mic.pause() || take.failed()) return "Audio interrupted. Try again.";
    count = take.count();
    return count < 3200 ? "Hold AI until Listening." : nullptr;
}

void dictate(uint32_t connection, bool resend = false) {
    auto reading = reader.view();
    if (!reading->canDictate() || reading->address != reader.pairedHub().authority()) return;
    auto chat = reading->conversation;
    if (!chat || chat->instance.empty() || !draft.mutation.empty()) return;
    if (draft.ref.empty()) {
        draft.ref = chat->session.ref;
        draft.instance = chat->instance;
        draft.target = chat->target;
    }
    if (!matches(*chat)) return;
    Samples pcm = std::move(busyTake);
    size_t count = 0;
    if (resend) {
        if (!pcm) return;
        if (!connection || !stillOnline(connection)) {
            busyTake = std::move(pcm);
            showDraft("Offline. Take kept until you retry.");
            return;
        }
        count = busySamples;
    } else {
        pcm.reset(static_cast<int16_t*>(heap_caps_malloc(maxSamples*sizeof(int16_t),
                  MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)));
        const char* error = pcm && connection ? captureVoice(connection, pcm.get(), count) :
                            connection ? "No recording memory." : "Connect Tailscale to dictate.";
        if (stoppedListening()) {
            if (!review) draft = {};
            return;
        }
        if (error || !stillOnline(connection)) {
            showDraft(error ? error : "Connection lost. Take discarded.");
            return;
        }
    }
    sound = Sound::Transcribing;
    if (!waitForPrompt(Sound::Transcribing) || stoppedListening()) {
        if (resend) showDraft("Retry cancelled.");
        else if (!review) draft = {};
        return;
    }
    ESP_LOGI("Evener", "voice=transcribing samples=%u", unsigned(count));
    int status = 0;
    auto result = wire.transcribe(reader.pairedHub(), {reinterpret_cast<const char*>(pcm.get()), count*2},
                                  &status, &cancelAudio);
    if (stoppedListening()) {
        if (resend) showDraft("Retry cancelled.");
        else if (!review) draft = {};
        return;
    }
    if (!result) {
        switch (speechFailure(status)) {
            case SpeechFailure::Busy:
                busyTake = std::move(pcm);
                busySamples = count;
                showDraft("Busy. Take kept in memory.");
                break;
            case SpeechFailure::Pairing: showDraft("Access refused. Check Hub pairing."); break;
            case SpeechFailure::Unavailable: showDraft("Check dictation in Hub settings."); break;
            case SpeechFailure::Rejected: showDraft("Audio rejected. Record a new take."); break;
            case SpeechFailure::Unknown: showDraft("No result. Audio may have arrived."); break;
        }
        return;
    }
    auto text = field(result.get(), "text");
    if (text.empty()) showDraft("No speech. Hold AI to retry.");
    else if (replacement != std::string::npos) {
        showDraft(draft.replaceWord(replacement, text) ? "Word replaced. Check your draft." :
                                                         "Cannot replace. Draft unchanged.");
    } else if (!draft.appendTake(text)) showDraft("Draft full. Take not added.");
    else showDraft(count == maxSamples ? "30 s limit. Check the ending." :
                                        "Tap a word to correct it. Hold AI to append.");
}

void taildropWorker(void*) {
    for (;;) {
        const auto connection = dropConnection.load();
        const auto standby = plus_hal::StandbyRevision();
        auto cancelled = [] {
            return !dropEnabled || sleepRequested || plus_hal::IsStandby() || !dropConnection;
        };
        if (cancelled()) {
            vTaskDelay(pdMS_TO_TICKS(500));
            continue;
        }
        dropRunning = true;
        if (!cancelled()) {
            std::string directory = "/sdcard";
#ifdef EVENER_TRANSFER_CHECK
            directory += "/.check-" + std::to_string(randombytes_random());
            if (mkdir(directory.c_str(),0700)) {
                ESP_LOGE("Evener","transfer=failed");
                dropRunning = false;
                vTaskDeleteWithCaps(nullptr);
                return;
            }
            if (ml_taildrop_authorized()) ESP_LOGI("Evener","transfer=authorized");
#endif
            static uint32_t activeConnection, activeStandby;
            activeConnection = connection;
            activeStandby = standby;
            books::taildrop(directory, [](const books::Transfer& next) {
#ifdef EVENER_TRANSFER_CHECK
                if (next.saved == 0 && !next.active) ESP_LOGI("Evener","transfer=listening");
                if (next.saved == 2) dropEnabled = false;
#endif
                std::lock_guard lock(guard);
                if (next.saved && (!dropState || next.saved > dropState->saved)) {
                    delivered.push_back(next.file);
                    if (delivered.size() > 3) delivered.erase(delivered.begin());
                }
                dropState = std::make_shared<books::Transfer>(next);
            }, [] {
                return !dropEnabled || sleepRequested || plus_hal::IsStandby() ||
                       dropConnection != activeConnection || plus_hal::StandbyRevision() != activeStandby;
            });
#ifdef EVENER_TRANSFER_CHECK
            if (!dropEnabled) books::fixture::verify(directory);
            else rmdir(directory.c_str());
#endif
            std::lock_guard lock(guard);
            dropState.reset();
        }
        dropRunning = false;
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

#if defined(EVENER_READING_CHECK) && !defined(EVENER_TRANSFER_CHECK)
struct Specimen {
    TaskHandle_t caller = xTaskGetCurrentTaskHandle();
    std::shared_ptr<books::Sheet> page;
};
#endif

// Keep archive, card and raster work off the panel and networking tasks.
// Only immutable pages cross to the display. The network task owns NVS.
void libraryWorker([[maybe_unused]] void* input) {
#if defined(EVENER_READING_CHECK) && !defined(EVENER_TRANSFER_CHECK)
    if (input) {
        auto& sample = *static_cast<Specimen*>(input);
        sample.page = japanesePage();
        ESP_LOGI("Evener","japanese_stack=%u",unsigned(uxTaskGetStackHighWaterMark(nullptr)));
        xTaskNotifyGive(sample.caller);
    }
#endif
#ifdef EVENER_HOME
    {
        // Check the on-board EPUB and page renderer without needing a card or Wi-Fi.
        books::Library check;
        auto shelf = check.catalog("", progress);
        auto page = check.act({books::Op::Sample});
        libraryReady = page.sheet && page.error.empty() && page.pages > 0;
        if (libraryReady && !shelf.rows.empty() && shelf.rows.front().recent && check.progress() == progress)
            ESP_LOGI("Evener", "books=restored");
    }
#endif
    books::Library library;
    bool initialized = false;
    TickType_t wait=portMAX_DELAY;
    size_t ahead=0;
    for (;;) {
        if (!ulTaskNotifyTake(pdTRUE,wait)) {
            auto stop=[] {
                std::lock_guard lock(guard);
                return loadingBook || sleepRequested || plus_hal::IsStandby() || (dropState && dropState->active);
            };
            if (stop()) {
                wait=pdMS_TO_TICKS(160);
                continue;
            }
            if (ahead) {
                if (!library.prepareAhead(ahead,stop) || ++ahead>books::Library::lookahead) ahead=0;
                wait=1;
            } else if (library.flushPicture()) wait=1;
            else if (library.warmCover(stop)) wait=1;
            else if (!library.warmOpening(stop)) wait=portMAX_DELAY;
            continue;
        }
        wait=portMAX_DELAY;
        auto start = esp_timer_get_time();
        books::Request request;
        std::string saved;
        {
            std::lock_guard lock(guard);
            for (const auto& file : delivered) library.received(file);
            delivered.clear();
            request = bookRequest;
            saved = progress;
        }
        if (request.op == books::Op::Receive) {
            auto page = std::make_shared<books::View>();
            page->mode = books::Mode::Receive;
            std::lock_guard lock(guard);
            bookView = page;
            loadingBook = false;
            continue;
        }
        if (initialized) library.immersive(immersive);
        auto page = initialized ? library.act(request) :
            library.catalog(plus_hal::TfMounted() ? "/sdcard" : "", saved,{},immersive);
        page.canReceive = page.card;
        auto record = library.progress();
        auto result = std::make_shared<const books::View>(std::move(page));
        {
            std::lock_guard lock(guard);
            bookView = result;
            if (initialized && progress != record && !result->title.empty()) {
                progress = std::move(record);
                // Coalesce rapid turns. Bookmarks and setting changes save promptly.
                bool turn = request.op == books::Op::Next || request.op == books::Op::Previous;
                saveAt = esp_timer_get_time() + (turn ? 2000000 : 0);
            }
            loadingBook = false;
            initialized = true;
        }
#if defined(EVENER_TRIAL) || defined(EVENER_HOME)
        ESP_LOGI("Evener", "book_ms=%u hit=%u card=%u stack=%u",
            unsigned((esp_timer_get_time()-start)/1000),unsigned(library.cached()),
            unsigned(result->card),unsigned(uxTaskGetStackHighWaterMark(nullptr)));
#else
        (void)start;
#endif
        while (result->index.scanning) {
            {
                std::lock_guard lock(guard);
                if (loadingBook || sleepRequested) break;
            }
            auto next=library.act({books::Op::ScanMore});
            if (next.index.progress(result->total,next.total)) {
                next.canReceive=next.card;
                result=std::make_shared<const books::View>(std::move(next));
                std::lock_guard lock(guard);
                if (!loadingBook) bookView=result;
            }
            vTaskDelay(1);
        }
        // Publish the foreground result before preparing interruptible image work.
        const bool reading=result->mode==books::Mode::Reading;
        library.prepare(reading);
        ahead=reading ? 1 : 0;
        wait=reading ? 1 : pdMS_TO_TICKS(result->mode==books::Mode::Shelf ? 160 : 750);
    }
}

void saveProgress(bool shuttingDown) {
    std::string bytes;
    {
        std::lock_guard lock(guard);
        if (!saveAt || (!shuttingDown && esp_timer_get_time() < saveAt)) return;
        saveAt = 0;
        bytes = progress;
    }
#ifdef EVENER_READING_CHECK
    // Scripted page turns have a private, transient reading position.
    return;
#endif
    if (!writeSettings("books",bytes.data(),bytes.size())) {
        std::lock_guard lock(guard);
        storageError = true;
        auto failed = std::make_shared<books::View>(*bookView);
        failed->error = "Could not save reading progress";
        bookView = failed;
    }
}

// MicroLink teardown can wait on network tasks. Keep it off the display thread.
void networkWorker(void*) {
    Tailnet session;
#ifdef EVENER_EDITION_CHECK
    EditionCheck check;
#endif
    auto peer = reader.peerHost();
    prioritizeHub(peer);
    // Set the chip mode alongside Wi-Fi startup. I2S remains closed until a
    // physical press or an explicit setup listen.
    Microphone::prepare(cancelAudio);
    bool sntp = false;
    uint32_t previous = 0;
    for (;;) {
        const bool shuttingDown = sleepRequested.load();
        const bool restart = retry.exchange(false);
        Profile joined;
        bool disconnect = shuttingDown;
#ifdef EVENER_EDITION_CHECK
        disconnect |= check.disconnect();
#endif
        const uint32_t connection = disconnect ? 0 : currentConnection(joined);
        if (joined.valid()) {
            const bool saved = writeSettings("wifi", &joined, sizeof(joined));
            std::lock_guard lock(guard);
            storageError = !saved;
        }
        // Wi-Fi, pairing, Tailscale startup and preferences share the same
        // non-recursive hardware lease. Acquire it only from this worker.
        saveProgress(shuttingDown);
        if (saveImmersive.exchange(false)) {
            char value = immersive ? '1' : '0';
            if (!writeSettings("immersive",&value,1)) {
                std::lock_guard lock(guard);
                storageError = true;
            }
        }
        if (saveDrop.exchange(false)) {
            char value = dropEnabled ? '1' : '0';
            if (!writeSettings("taildrop",&value,1)) {
                std::lock_guard lock(guard);
                storageError = true;
            }
        }
        auto style = pendingStyle.exchange(books::ReadingSettings{});
        if (style.size != 255 && !writeSettings("editionType",&style,sizeof(style))) {
            std::lock_guard lock(guard);
            storageError = true;
        }
        settingsUpdates.flush([](const DeviceSettings& settings) {
            return writeSettings("device", &settings, sizeof(settings));
        });
        appearanceUpdates.flush([](const Appearance& appearance) {
            return writeSettings("theme", &appearance, sizeof(appearance));
        });
        displayUpdates.flush([](const DisplaySettings& display) {
            return writeSettings("display", &display, sizeof(display));
        });
        if (previous != connection || restart) {
            if (sntp) esp_netif_sntp_deinit();
            synced = sntp = false;
            if (connection) {
                esp_sntp_config_t config = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
                config.sync_cb = [](timeval*) { synced = true; };
                sntp = esp_netif_sntp_init(&config) == ESP_OK;
            }
            previous = connection;
        }
        // MicroLink reserves a slot for the preferred peer at tunnel startup.
        // Restore the paired Hub on cancellation, expiry or rejected approval.
        const bool changePeer = peer != reader.peerHost();
        if (changePeer) {
            peer = reader.peerHost();
            prioritizeHub(peer);
        }
        const Status next = session.update(connection, synced.load(), restart || changePeer);
        publish(connection, next);
        if (sound == Sound::Preparing) {
            dictate(next.stage == Stage::Online ? connection : 0);
            sound = Sound::Idle;
            continue;
        }
        if (auto action = edit.load(); action != Action::None) {
            if (action == Action::RetryAudio) {
                dictate(next.stage == Stage::Online ? connection : 0, true);
                sound = Sound::Idle;
            } else editDraft(action, next.stage == Stage::Online);
            edit = Action::None;
        }
        if (sound == Sound::Starting) {
            pairBySound(next.stage == Stage::Online ? connection : 0);
            continue;
        }
        if (!shuttingDown) {
            auto now = esp_timer_get_time() / 1000;
#ifdef EVENER_EDITION_CHECK
            if (edition && (next.stage != Stage::Offline || !dropRunning)) check.step(*edition,next.stage,now,saveBudget);
#else
            const bool foreground = readingNews.load();
            if (!foreground) reader.work(next.stage == Stage::Online, now);
            reader.prefetch(now,!foreground && browsingSessions && next.stage==Stage::Online && !plus_hal::IsStandby());
            bool cardBusy;
            {
                std::lock_guard lock(guard);
                cardBusy = loadingBook || (dropState && dropState->active);
            }
            if (edition && !openingCatalog && !plus_hal::IsStandby() && !sleepRequested && sound == Sound::Idle &&
                (foreground || !cardBusy))
                edition->work(next.stage == Stage::Online,now,foreground);
#endif
        }
        if (shuttingDown && next.stage == Stage::Offline && !dropRunning && !openingCatalog) {
            if (pocket::SuspendWifiConnection(5000)) plus_hal::PowerOff();
            // A successful deep sleep never returns.
            ESP_LOGE("Evener", "Sleep refused, resuming Wi-Fi");
            pocket::ResumeWifiConnection();
            sleepRequested = false;
        }
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(200));
    }
}
}

bool pocket::ReadApplicationWifi(std::vector<WifiNetwork>* networks, std::string*) {
    std::lock_guard lock(guard);
    networks->clear();
    if (profile.valid()) networks->push_back({profile.ssid, profile.password});
    return true;
}

namespace evener {
void soundDisplayed(Sound prompt) {
    displayedSound = prompt;
}

template<class Settings>
bool loadPreference(const char* key, Settings& stored) {
    nvs_handle_t handle;
    auto result = nvs_open("evener", NVS_READONLY, &handle);
    if (result == ESP_ERR_NVS_NOT_FOUND) return true;
    if (result != ESP_OK) return false;
    size_t length = sizeof(stored);
    result = nvs_get_blob(handle,key,&stored,&length);
    nvs_close(handle);
    return result == ESP_ERR_NVS_NOT_FOUND || (result == ESP_OK && length == sizeof(stored));
}

bool loadEditionStyle(books::Format& format) {
    books::ReadingSettings stored(format);
    return loadPreference("editionType",stored) && stored.restore(format);
}

void saveEditionStyle(const books::Format& format) {
    pendingStyle.store(books::ReadingSettings(format));
}

bool loadSettings(DeviceSettings& settings, DisplaySettings& display, Appearance& appearance) {
    auto load = [](const char* key, auto& preference) {
        auto stored = preference;
        if (!loadPreference(key,stored) || !stored.valid()) return false;
        preference = stored;
        return true;
    };
    bool device = load("device",settings);
    bool theme = load("theme",appearance);
    return load("display",display) && device && theme;
}

bool requestSettingsSave(const Appearance& appearance) {
    return workerStarted && !sleepRequested && appearanceUpdates.request(appearance);
}

bool requestSettingsSave(const DisplaySettings& display) {
    return workerStarted && !sleepRequested && displayUpdates.request(display);
}

bool requestSettingsSave(const DeviceSettings& settings) {
    return workerStarted && !sleepRequested && settingsUpdates.request(settings);
}

#ifdef EVENER_HOME
bool homeReady() {
    return workerStarted && libraryReady.load() && !openingCatalog;
}
#endif

bool prepareRadio([[maybe_unused]] Snapshot& initial) {
    storageError = !loadProfile();
    initial.immersive = immersive = readSettings("immersive")=="1";
    if (sodium_init() < 0) {
        ESP_LOGE("Evener", "Cannot initialize pairing library");
        return false;
    }
#ifdef EDITION_HOST
    Hub server{EDITION_HOST, 8080, {}};
    auto saved = Hub::restore(readSettings("edition"));
    if (server.authority() == saved.authority()) server.token = saved.token;
    if (tailnetAddress(server.host)) {
        edition = std::make_unique<Edition>(wire,server,EDITION_SITE,saveEdition);
        auto choice = readSettings("editionMiB");
        unsigned budget = 0;
        for (auto mib : {16u,32u,64u,128u,256u}) if (choice == std::to_string(mib)) budget = mib;
        edition->configure(plus_hal::TfMounted() ? "/sdcard" : "",budget,saveBudget);
#ifdef EVENER_HOME
        if (edition->restorePaper()) {
            initial.issue = edition->view();
            readingNews = true;
        }
#endif
    }
#endif
    return true;
}

static bool startLibrary(void* input = nullptr) {
    return libraryTask || xTaskCreateWithCaps(libraryWorker, "books", 65536, input, 2, &libraryTask,
                                              MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) == pdPASS;
}

#if defined(EVENER_READING_CHECK) && !defined(EVENER_TRANSFER_CHECK)
std::shared_ptr<books::Sheet> renderJapaneseCheck() {
    // FreeType's raster pool alone occupies 16 KiB. All glyph rendering
    // belongs on the Books task, including the one-boot specimen.
    Specimen sample;
    if (libraryTask || !startLibrary(&sample)) return {};
    ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
    return sample.page;
}
#endif

void startRadio() {
#ifndef EVENER_READING_CHECK
    progress = readSettings("books");
#endif
    auto initial = std::make_shared<books::View>();
    if (!startLibrary()) initial->error = "Unable to start Books";
    else initial->opening = true;
    bookView = initial;
    auto preference = readSettings("taildrop");
    dropEnabled = preference == "1" || (preference.empty() && !storageError);
    if (plus_hal::TfMounted()) {
        TaskHandle_t task = nullptr;
        if (xTaskCreateWithCaps(taildropWorker, "taildrop", 32768, nullptr, 2, &task,
                                MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) == pdPASS) {
            dropAvailable = true;
            ml_taildrop_enable(dropEnabled);
        } else ESP_LOGE("Evener","Cannot start Taildrop");
    }
    reader.start(loadHub());
#ifdef EVENER_HOME
    // Only the catalog task touches the archive until it hands ownership
    // to the network worker. Display input uses the immutable issue.
    if (readingNews) {
        openingCatalog = true;
        auto open = [](void*) {
            edition->readAhead();
            edition->openCatalog();
            openingCatalog = false;
            vTaskDeleteWithCaps(nullptr);
        };
        TaskHandle_t task = nullptr;
        if (xTaskCreateWithCaps(open,"catalog",16384,nullptr,2,&task,
                                MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS)
            openingCatalog = false; // Edition::work will mount it on the network worker.
    }
#endif
    workerStarted = xTaskCreateWithCaps(networkWorker, "tailnet", 12288, nullptr, 3, &radioTask,
                                      MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) == pdPASS;
    if (!workerStarted) ESP_LOGE("Evener", "Cannot allocate network worker");
#ifndef EVENER_TURN_CHECK
    // Tailscale startup takes the flash lease, which disarms the physical
    // buttons. Measure from an idle reader without changing that interlock.
    else pocket::StartWifiConnection();
#endif
}

Snapshot snapshot() {
    Snapshot state;
    state.wifi = pocket::WifiConnectionSnapshot();
    state.battery = plus_hal::BatteryPercent();
    state.reading = reader.view();
    if (edition) state.issue = edition->view();
    state.sound = sound;
    if (!workerStarted) {
        state.wifi.startup_complete = true;
        state.wifi.failure = pocket::WifiFailure::Start;
    }
    std::lock_guard lock(guard);
    state.books = bookView;
    state.taildrop = dropEnabled;
    state.immersive = immersive;
    state.incoming = dropState;
    state.review = review;
    state.kept = kept;
    state.hubs = hubAddresses;
    if (state.wifi.connected && state.wifi.connection_id == reportedOn) state.tailnet = status;
    if (sleepRequested) state.tailnet = {Stage::Stopping, {}};
    state.storageError = storageError || settingsUpdates.failed() || displayUpdates.failed() || appearanceUpdates.failed();
    return state;
}

bool pollTalkKey(bool enabled, size_t word, const Snapshot& displayed) {
    static TalkKey key;
    bool down = gpio_get_level(BOOT_BUTTON_GPIO) == 0;
#ifdef EVENER_SOUND_TRIAL
    bool online;
    {
        std::lock_guard lock(guard);
        online = status.stage == Stage::Online;
    }
    pollSoundTrial(reader, online);
    down = down || testRelease > esp_timer_get_time();
#endif
    if (!down && held.exchange(false) && sound == Sound::Preparing) cancelAudio = true;
    if (key.press(down, enabled && sound == Sound::Idle && edit == Action::None)) {
        auto reading = reader.view();
        if (!reading || !reading->canDictate() || !displayed.matchesReading(reading)) return false;
        std::lock_guard lock(guard);
        if (displayed.review != review) return false;
        replacement = word;
        held = true;
        cancelAudio = false;
        listeningStandbyRevision = plus_hal::StandbyRevision();
        pressedAt = uint32_t(esp_timer_get_time()/1000);
        sound = Sound::Preparing;
        if (edition) edition->interrupt();
        xTaskNotifyGive(radioTask);
        return true;
    }
    return false;
}

void handleAction(Action action, const Profile& request, Request command,
                  const std::shared_ptr<const DraftView>& displayed, std::shared_ptr<const Revision> change) {
    if (sleepRequested) return;
    if (edition) edition->interrupt();
    if (action == Action::Immersive) {
        immersive = !immersive;
        saveImmersive = true;
        return;
    }
    if (action == Action::Taildrop) {
        dropEnabled = !dropEnabled;
        ml_taildrop_enable(dropEnabled && dropAvailable);
        saveDrop = true;
        return;
    }
    if (action == Action::CancelAudio) {
        cancelAudio = true;
        if (sound == Sound::Listening || sound == Sound::Starting) reader.submit({Operation::Cancel});
        return;
    }
    if (sound == Sound::Preparing || sound == Sound::Recording || sound == Sound::Transcribing) return;
    if (editsDraft(action)) {
        std::lock_guard lock(guard);
        if (displayed != review || edit!=Action::None) return;
        if (action==Action::Revise) {
            if (!change || change->source!=review) return;
            revision=std::move(change);
        }
        if (action == Action::RetryAudio) {
            cancelAudio = false;
            listeningStandbyRevision = plus_hal::StandbyRevision();
        }
        auto idle = Action::None;
        edit.compare_exchange_strong(idle, action);
        return;
    }
    if (action == Action::Listen) {
        listeningStandbyRevision = plus_hal::StandbyRevision();
        cancelAudio = false;
        sound = Sound::Starting;
        return;
    }
    sound = Sound::Idle;
    if (action == Action::Reader || action == Action::SwitchHub || action == Action::ForgetHub) {
        reader.submit(std::move(command));
        if (workerStarted) xTaskNotifyGive(radioTask);
    }
    if (action == Action::Scan) pocket::RequestWifiScan();
    if (action == Action::Retry) {
        auto wifi = pocket::WifiConnectionSnapshot();
        if (wifi.connected) retry = true;
        else if (canRejoin(wifi)) pocket::RequestWifiConnect(wifi.ssid);
    }
    if (action == Action::Join && request.valid()) {
        std::lock_guard lock(guard);
        const auto id = pocket::WifiConnectionSnapshot().connection_id;
        if (pocket::RequestWifiConnect(request.ssid)) {
            profile = request;
            attemptedOn = id;
            pending = true;
        }
    }
}

void bookAction(Action action, books::Request request) {
    if (edition) edition->interrupt();
    std::lock_guard lock(guard);
    if (!libraryTask || loadingBook || sleepRequested) return;
    if (action == Action::Books) {
        if (bookView->sheet && bookView->mode != books::Mode::Shelf) request = {books::Op::Read};
        else if (bookView->index.active && delivered.empty()) request = {books::Op::None};
        else request = {books::Op::Refresh};
    }
    bookRequest = request;
    loadingBook = true;
    xTaskNotifyGive(libraryTask);
}

void newsAction(Action action, NewsRequest request) {
    if (!edition) return;
    if (action == Action::Edition) {
        auto page = edition->view();
        if (page->paired && !page->article && !page->storage && !page->front)
            edition->submit({News::Paper});
        readingNews = true;
    } else if (action == Action::Home) {
        edition->interrupt();
        readingNews = false;
    }
    else if (action == Action::News) {
        readingNews = true;
        edition->submit(request);
    }
    if (workerStarted) xTaskNotifyGive(radioTask);
}

void sessionListVisible(bool visible) {
    browsingSessions=visible;
}

void requestSleep() {
    reader.cancelRead();
    cancelAudio = true;
    if (edition) edition->interrupt();
    if (workerStarted) sleepRequested = true;
    else plus_hal::PowerOff();
}
}
