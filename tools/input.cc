#include "input.h"
#include <algorithm>

namespace evener {
namespace {
constexpr size_t bytesPerSecond = 32000;
constexpr size_t maxBytes = 30*bytesPerSecond;
bool ready(auto& task) {
    return task.valid() && task.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
}
}

bool Input::openMic(int rate) {
    SDL_AudioSpec spec{};
    spec.freq = rate;
    spec.format = AUDIO_S16LSB;
    spec.channels = 1;
    spec.samples = 1024;
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) == 0)
        mic = SDL_OpenAudioDevice(nullptr, SDL_TRUE, &spec, nullptr, 0);
    if (!mic) {
        ui.message = "Check Mac microphone access.";
        return false;
    }
    SDL_PauseAudioDevice(mic, 0);
    return true;
}

void Input::stopAudio() {
    if (mic) SDL_CloseAudioDevice(mic);
    if (speaker) SDL_CloseAudioDevice(speaker);
    speaker = mic = 0;
    ui.listening = ui.recording = false;
}

void Input::setup(Action action) {
    if (ui.listening) return;
    chirp_reset(&decoder);
    if (action == Action::Chirp) {
        chirp_feed(&decoder, chirp.data(), chirp.size());
        ui.message = chirp_complete(&decoder) ? "Chirp received" : "Chirp incomplete.";
        return;
    }
    if (!openMic(44100)) return;
    if (action == Action::Play) {
        SDL_AudioSpec spec{};
        spec.freq = 44100;
        spec.format = AUDIO_S16LSB;
        spec.channels = 1;
        spec.samples = 1024;
        speaker = SDL_OpenAudioDevice(nullptr, SDL_FALSE, &spec, nullptr, 0);
        if (!speaker || SDL_QueueAudio(speaker, chirp.data(), chirp.size()*2)) {
            stopAudio();
            ui.message = "Cannot play test chirp.";
            return;
        }
        SDL_PauseAudioDevice(speaker, 0);
    }
    began = SDL_GetTicks64();
    ui.listening = true;
    ui.message = "Listening for Hub chirp...";
}

std::string Input::invitation() {
    auto text = takeInvitation(decoder);
    if (!text.empty()) ui.message.clear();
    return text;
}

void Input::syncText() {
    ui.draft = draft.text;
    ui.cursor = draft.cursor;
    ui.uncertain = !draft.mutation.empty();
}

void Input::save() {
    syncText();
    ui.message = draft.save() ? "" : "Could not save draft.";
}

void Input::compose(const Conversation& chat) {
    if (ui.composing) return;
    draft = Draft::load(chat.session.ref, chat.instance);
    draft.target = chat.target;
    syncText();
    ui.message = ui.uncertain ? "Retry checks the Hub receipt." : "Type or hold F5 to dictate.";
    ui.composing = true;
    SDL_StartTextInput();
}

void Input::closeDraft() {
    if (ui.recording || ui.finishing || ui.sending) return;
    if (!draft.save()) {
        ui.message = "Could not save draft.";
        return;
    }
    ui.composing = false;
    SDL_StopTextInput();
}

void Input::key(const SDL_Event& event) {
    if (!ui.composing || ui.uncertain || ui.recording || ui.finishing || ui.sending) return;
    std::string value;
    if (event.type == SDL_TEXTINPUT) value = event.text.text;
    else if (event.type == SDL_KEYDOWN) {
        switch (event.key.keysym.sym) {
            case SDLK_LEFT: draft.move(-1); syncText(); return;
            case SDLK_RIGHT: draft.move(1); syncText(); return;
            case SDLK_BACKSPACE: draft.erase(); break;
            case SDLK_RETURN: value = "\n"; break;
            case SDLK_v:
                if (event.key.keysym.mod & KMOD_GUI) {
                    char* paste = SDL_GetClipboardText();
                    if (paste) value = paste;
                    SDL_free(paste);
                }
                break;
            default: return;
        }
    }
    if (draft.insert(value)) save();
    else ui.message = "Draft is full.";
}

void Input::send(Wire wire, Hub hub) {
    if (ui.sending || ui.recording || ui.finishing || !ui.composing) return;
    ui.sending = true;
    ui.message = "Checking Hub...";
    receipt = std::async(std::launch::async, [wire, hub, copy=draft]() mutable {
        Delivery result = Delivery::Refused;
        if (!copy.mutation.empty() || copy.prepare(wire, hub)) result = copy.deliver(wire, hub);
        return std::make_pair(std::move(copy), result);
    });
}

void Input::talk() {
    if (!ui.composing || ui.uncertain || ui.recording || ui.finishing || ui.sending || caption.valid()) return;
    if (phrase.empty() && !openMic(16000)) return;
    pcm.clear();
    previewed = 0;
    began = SDL_GetTicks64();
    cancelled = false;
    ui.recording = true;
    ui.message = "Release to review.";
}

void Input::release() {
    if (!ui.recording) return;
    stopAudio();
    ui.finishing = true;
    ui.message = "Waiting for final text...";
}

void Input::focusLost() {
    // Playing a setup sound requires switching to the Hub window. Only a
    // held talk control depends on the window receiving its release event.
    if (ui.recording) cancel();
}

void Input::cancel() {
    stopAudio();
    ui.finishing = false;
    cancelled = true;
    ui.caption.clear();
    pcm.clear();
    ui.message = "Cancelled.";
}

bool Input::update(const Hub& hub) {
    bool dirty = false;
    if (ready(receipt)) {
        auto [saved, outcome] = receipt.get();
        draft = std::move(saved);
        syncText();
        ui.sending = false;
        if (!draft.startedRef.empty() && (outcome == Delivery::Sent || outcome == Delivery::Confirmed)) {
            started = std::move(draft.startedRef);
            ui.composing = false;
            SDL_StopTextInput();
        }
        switch (outcome) {
            case Delivery::Sent: ui.message = "Sent."; break;
            case Delivery::Queued: ui.message = "Queued."; break;
            case Delivery::Confirmed: ui.message = "Delivery confirmed."; break;
            case Delivery::Storage: ui.message = "Could not save receipt."; break;
            case Delivery::Refused: ui.message = "Cannot send. Draft kept."; break;
            case Delivery::Unknown: ui.message = "Retry checks the Hub receipt."; break;
        }
        dirty = true;
    }
    if (ui.listening || ui.recording) {
        auto elapsed = SDL_GetTicks64() - began;
        int16_t samples[4096];
        if (mic) {
            while (auto size = SDL_DequeueAudio(mic, samples, sizeof(samples))) {
                if (ui.listening) chirp_feed(&decoder, samples, size/2);
                else pcm.append(reinterpret_cast<char*>(samples), std::min<size_t>(size, maxBytes-pcm.size()));
            }
        } else {
            // Replay known speech at capture speed during unattended tests.
            pcm.assign(reinterpret_cast<const char*>(phrase.data()), std::min<size_t>(phrase.size()*2, elapsed*32));
        }
        if (ui.listening) {
            if (chirp_complete(&decoder) || elapsed > 20000) {
                stopAudio();
                ui.message = chirp_complete(&decoder) ? "Chirp received" : "No complete chirp. Try again.";
                return true;
            }
            return false;
        }
        if (pcm.size() >= maxBytes || elapsed >= 30000) {
            release();
            dirty = true;
        }
    }
    if (ready(caption)) {
        auto result = caption.get();
        if (cancelled) return true;
        auto text = field(result.get(), "text");
        if (!text.empty() && draft.cursor && draft.text[draft.cursor-1] != ' ') text = " " + text;
        if (!final) ui.caption = text;
        else {
            ui.caption.clear();
            ui.finishing = false;
            if (!result) ui.message = "Transcription unavailable.";
            else if (text.empty()) ui.message = "No speech detected.";
            else if (!draft.insert(text)) ui.message = "Draft is full.";
            else {
                save();
                if (ui.message.empty()) ui.message = "Review before sending.";
            }
            pcm.clear();
        }
        dirty = true;
    }
    if (!caption.valid() && (ui.finishing || (ui.recording && pcm.size() >= previewed+bytesPerSecond*2))) {
        if (pcm.empty()) {
            ui.message = "No audio captured.";
            ui.finishing = false;
            return true;
        }
        previewed = pcm.size();
        final = ui.finishing;
        caption = std::async(std::launch::async, &Wire::dictate, speech, hub, pcm, final);
    }
    return dirty;
}
}
