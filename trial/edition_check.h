#pragma once
#if !defined(EVENER_TRIAL) || defined(EVENER_HOME) || !defined(EVENER_EDITION_CHECK)
#error "Offline reading check requires a dedicated one-boot trial"
#endif
#include "esp_log.h"
#include "hal/usb_serial_jtag_ll.h"

namespace evener {
// The host must check the exact article on the server before sending its
// matching read command. Never replay decisions already waiting on the card.
class EditionCheck {
    enum Phase { Start, Download, Stop, Authorize, Reconnect, Finished };
    Phase phase = Start;
    std::string input, target, network;
    int64_t deadline = 0;

    void fail(const char* reason) {
        ESP_LOGE("Evener","probe=failed reason=%s",reason);
        if (disconnect()) pocket::ResumeWifiConnection();
        phase = Finished;
    }

    bool authorized() {
        uint8_t bytes[32];
        int count = usb_serial_jtag_ll_read_rxfifo(bytes,sizeof(bytes));
        for (int i=0; i<count; ++i) {
            if (bytes[i] == '\n') {
                if (input == "read "+target) return true;
                input.clear();
            } else if (input.size() < 32) input += char(bytes[i]);
        }
        return false;
    }

public:
    bool disconnect() const { return phase == Stop || phase == Authorize; }

    void step(Edition& app, Stage stage, int64_t now, bool (*save)(unsigned)) {
        bool online = stage == Stage::Online;
        auto request = [&](News action, size_t row = 0) {
            app.submit({action,row});
            app.work(online,now);
            return app.view();
        };
        if (phase == Start && online) {
            auto setup = request(News::Storage);
            if (!setup->paired || !setup->offline.card || setup->offline.waiting ||
                !setup->offline.message.empty()) return fail("setup");
            if (setup->offline.budget == 0) setup = request(News::Budget,64);
            if (setup->offline.budget != 64 || !setup->error.empty() || setup->offline.waiting)
                return fail("budget");
            phase = Download;
            ESP_LOGI("Evener","probe=enabled");
        } else if (phase == Download && online) {
            auto page = app.view();
            if (!page->storage || !page->offline.message.empty() || page->offline.waiting)
                return fail("sync");
            // The step after the last body checkpoints the complete page.
            app.work(true,now);
            if (page->offline.available < Issue::pageSize) return;
            // Suspending the driver clears its reconnect target.
            network = pocket::WifiConnectionSnapshot().ssid;
            if (network.empty()) return fail("network");
            phase = Stop;
            ESP_LOGI("Evener","probe=downloaded");
        } else if (phase == Stop && stage == Stage::Offline) {
            if (!pocket::SuspendWifiConnection(5000) || pocket::WifiConnectionSnapshot().connected)
                return fail("wifi");
            ESP_LOGI("Evener","probe=radio_off");
            app.configure("/sdcard",64,save);
            auto page = request(News::Inbox);
            if (!page->local || page->storage || page->stories.empty()) return fail("remount");
            for (size_t i=0; i<page->stories.size(); ++i) {
                auto& row = page->stories[i];
                if (row.read || row.saved || row.revision != 0 || !row.sources.empty()) continue;
                auto opened = request(News::Open,i);
                auto story = opened->article;
                if (!story || story->id != row.id || !opened->local || !opened->error.empty())
                    return fail("open");
                if (story->text.size() < 100) {
                    request(News::Back);
                    continue;
                }
                target = story->id;
                ESP_LOGI("Evener","probe_target=%s",target.c_str());
                ESP_LOGI("Evener","probe=opened bytes=%u",unsigned(story->text.size()));
                deadline = now+120000;
                phase = Authorize;
                return;
            }
            fail("candidate");
        } else if (phase == Authorize) {
            auto page = app.view();
            if (now > deadline || stage != Stage::Offline || pocket::WifiConnectionSnapshot().connected ||
                !page->local || page->storage || !page->article || page->article->id != target ||
                page->article->read || page->article->revision) return fail("selection");
            if (!authorized()) return;
            if (!request(News::ReadNext)->error.empty()) return fail("mark");
            app.configure("/sdcard",64,save);
            auto restored = request(News::Storage);
            if (!restored->offline.message.empty() || restored->offline.waiting != 1)
                return fail("journal");
            ESP_LOGI("Evener","probe=journal_restored");
            pocket::ResumeWifiConnection();
            if (!pocket::RequestWifiConnect(network)) return fail("rejoin");
            phase = Reconnect;
        } else if (phase == Reconnect && online) {
            app.work(true,now);
            auto result = request(News::Storage);
            if (!result->paired || !result->offline.message.empty()) return fail("ack");
            if (result->offline.waiting) return;
            app.configure("/sdcard",64,save);
            auto flushed = request(News::Storage);
            if (flushed->offline.waiting || !flushed->offline.message.empty()) return fail("flush");
            ESP_LOGI("Evener","probe=acknowledged");
            phase = Finished;
        }
    }
};
}
