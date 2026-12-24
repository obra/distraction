#pragma once

#include "screen.h"

namespace evener {
bool prepareRadio(Snapshot& initial);
void startRadio();
bool loadEditionStyle(books::Format& format);
void saveEditionStyle(const books::Format& format);
#ifdef EVENER_HOME
bool homeReady();
#endif
void soundDisplayed(Sound prompt);
bool pollTalkKey(bool enabled, size_t word, const Snapshot& displayed);
Snapshot snapshot();
void handleAction(Action action, const Profile& request, Request command,
                  const std::shared_ptr<const DraftView>& displayed = {});
void newsAction(Action action, NewsRequest request);
void bookAction(Action action, books::Request request);
void requestSleep();
}
