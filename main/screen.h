#pragma once

#include "device_settings.h"
#include "navigation.h"
#include "reading_drawer.h"
#include "stations.h"
#include "patchbay.h"
#include "manuscript.h"
#include "transcript.h"
#include "thumb_index.h"
#include "edition_reader.h"
#include "books/library.h"
#include "plus_font.h"
#include "markdown.h"
#include <algorithm>
#include <map>
#include <optional>

namespace evener {
enum class Action { None, Home, Evener, SessionMenu, Edition, EditionMenu, News, Books, Book, Typography, Settings, Themes, Compare, ChooseTheme, ReadingControls, MacConnection, Sky, Scales, SampleBack, SampleNext, Brightness, Warmth, NightMode, Immersive, Reveal, Peek, RefreshEvery, Timeout, Feedback, Taildrop, Standby, CleanScreen, Hubs, HubPreview, Socket, Reel, Live, Line, RemoveHub,
                    Survey, Tune, TuneRow, Scan, Select, Back, Next, Previous, Practice, Pick, Flip, Insert, End, Key, Shift, Symbols, Erase, Join, Retry, Reader, Network, Sessions, PageBack, PageNext,
                    Approve, Chirp, Listen, Play, Compose, CloseDraft, Talk, Send, Arrange, Remix, Revise, CancelAudio, UndoWord, DraftEarlier, DraftLater,
                    SelectWord, KeepDraft, ResumeDraft, RetryAudio, DropAudio, SwitchHub, ForgetHub, CrossPoint, RestartCrossPoint };

inline bool editsDraft(Action action) {
    return action == Action::Revise || action == Action::Send || action == Action::UndoWord || action == Action::CloseDraft ||
           action == Action::KeepDraft || action == Action::ResumeDraft ||
           action == Action::RetryAudio || action == Action::DropAudio;
}

struct DraftView {
    bool recording = false, finishing = false, sending = false, uncertain = false, cloud = false;
    bool retryAudio = false;
    std::string message, draft, caption;
    size_t cursor = 0;
};

struct Desktop : DraftView {
    bool composing = false, listening = false;
    std::string liveHub;
};

struct Revision {
    std::shared_ptr<const Conversation> chat;
    std::shared_ptr<const DraftView> source;
    std::string text;

    bool apply(const std::shared_ptr<const Conversation>& current,
               const std::shared_ptr<const DraftView>& review,auto& draft) const {
        if (!current || !chat || current->session.ref!=chat->session.ref || current->instance!=chat->instance ||
            current->instance.empty() || current->previewOnly || source!=review || !draft.mutation.empty() ||
            (source && (source->sending || source->retryAudio || source->uncertain || source->draft!=draft.text)) ||
            (!source && !draft.text.empty()) || (!draft.ref.empty() &&
                (draft.instance!=chat->instance || draft.ref!=chat->session.ref))) return false;
        draft.ref=chat->session.ref;
        draft.instance=chat->instance;
        draft.target=chat->target;
        draft.text=text;
        draft.cursor=text.size();
        return true;
    }
};

struct Button {
    int x, y, width, height;
    Action action;
    std::string value;
    bool secured = false;
    Operation op = Operation::None;
    size_t word = std::string::npos;
    NewsRequest news{};
    books::Request book{};
};

enum class Sound { Idle, Starting, Listening, Unavailable, Interrupted, Timeout, Preparing, Recording, Transcribing };

using DraftLocations = std::map<std::string, std::string>;

struct Snapshot {
    pocket::WifiConnectionView wifi;
    Status tailnet;
    int battery = -1;
    bool readOnly = false;
    bool immersive = false;
    bool storageError = false;
    bool taildrop = true;
    std::shared_ptr<const books::Transfer> incoming;
    Sound sound = Sound::Idle;
    std::shared_ptr<const Reading> reading;
    std::shared_ptr<const Issue> issue;
    std::shared_ptr<const books::View> books;
    const Desktop* desktop = nullptr;
    std::shared_ptr<const DraftView> review;
    std::shared_ptr<const DraftLocations> kept;
    std::vector<std::string> hubs;
    bool hasDraft() const {
        if (!kept || !reading || !reading->conversation) return false;
        auto found = kept->find(reading->conversation->session.ref);
        return found != kept->end() && found->second == reading->conversation->instance;
    }
    bool holdAwake() const {
        return (incoming && incoming->active) || (issue && !issue->code.empty()) ||
               sound == Sound::Starting || sound == Sound::Listening || sound == Sound::Preparing ||
               sound == Sound::Recording || sound == Sound::Transcribing || (review && review->sending);
    }
    bool matchesReading(const std::shared_ptr<const Reading>& candidate) const {
        return reading == candidate || (reading && candidate && *reading == *candidate);
    }
    bool needsRefresh(const Snapshot& displayed) const;
};

struct SectionIndex {
    std::weak_ptr<const Paper> paper;
    edition_ui::BriefPages pages;
    edition_ui::StoryPages stories;
};

struct ArticlePosition {
    std::string key;
    size_t offset = 0;
};

struct EditionLayout {
    struct Position {
        uint32_t offset;
        uint16_t x, top, extra, length;
        Position(size_t at, int left, int gap, int stretch, size_t bytes = 0)
            : offset(at), x(left), top(gap), extra(stretch), length(bytes) {}
    };
    std::string key;
    books::Format format;
    std::vector<Line> lines;
    // Plain articles retain just byte ranges into the current issue. This
    // avoids allocating a string, marks and citations for each short line.
    std::string bodyMarks;
    size_t bodyStart = 0;
    NewsRequest previous{}, forward{};
    int imageHeight = 0;
    bool immersive = false;
    std::vector<Position> positions;
    std::vector<size_t> starts;
    size_t anchor = 0, shown = 0;

    // Show up to two lines of context above the saved byte. A change of
    // face can move that byte across a page boundary.
    size_t sampleStart() const {
        auto after = std::upper_bound(positions.begin(), positions.end(), anchor,
            [](size_t byte, const Position& pos) { return byte < pos.offset; });
        size_t count = after-positions.begin();
        size_t start=count>3 ? count-3 : 0;
        size_t prose=start;
        while (prose<lines.size() && lines[prose].style==Style::Heading) ++prose;
        return prose<positions.size() ? prose : start;
    }
};

class Screen {
public:
    static constexpr int width = 684, height = 1216, stride = (width + 7) / 8;
    static constexpr size_t bytes = stride * height;
    static constexpr size_t nativeBytes = width * height / 8;
    DeviceSettings settings;
    DisplaySettings display;
    Appearance appearance;
    books::Format editionStyle = books::editionDefaults();
    bool settingsError = false;
    static bool rotate(const uint8_t* pixels, uint8_t* native);
    const std::vector<uint8_t>& grayEdges() const { return edges; }
    bool rotateEdges(std::vector<uint8_t>& native) const;
    struct Rotation { bool changed, reused; };
    Rotation rotateFrame(const uint8_t* pixels, uint8_t* native, const Snapshot& state) const;
    void draw(const plus_font::Font& font, uint8_t* pixels, const Snapshot& state);
    void waiting(const plus_font::Font& font, uint8_t* pixels, const char* message, bool keepPassage,
                 const Session* opening = nullptr);
    bool showsPassword() const { return page == Page::Password && !password.empty(); }
    bool showsLogin(const Snapshot& state) const {
        if (editionVisible()) return state.issue && !state.issue->url.empty();
        return (page == Page::Network || (page == Page::Status &&
                (!state.reading || (!state.reading->paired && state.reading->comparison.empty())))) &&
               state.wifi.connected && state.tailnet.stage == Stage::Login;
    }
    Action touch(int x, int y, Profile& request);
    Action scroll(int steps);
    Action drag(int x,int y,int dx,int dy,Profile& request);
    Action pull(books::Pull direction);
    bool earlierPage() const { return paging && transcript.page > 0; }
    bool laterPage() const { return paging && transcript.page+1 < transcript.count; }
    const Manuscript* writing() const { return editing ? &*editing : nullptr; }
    std::shared_ptr<const Revision> takeRevision() { return std::move(revision); }
    size_t replacement() const { return selectedWord; }
    NewsRequest news() const { return newsRequest; }
    books::Request book() const { return bookRequest; }
    bool booksVisible() const { return page == Page::Books; }
    void openEdition() { hasHome = true; page = Page::Edition; }
    void openHome() { editionMenu = false; page = Page::Home; }
    bool sessionListVisible() const { return page==Page::Status && browsing && !switcher; }
    bool followsLive() const { return switcher && thumb.followsLive(appearance.theme()); }
    bool switcherVisible() const { return switcher; }
    bool homeVisible() const { return page == Page::Home; }
    bool needsHomeClear(bool wasHome) const {
        return !wasHome && homeVisible() && appearance.theme()==Theme::SnowCrash;
    }
    bool controlsHidden() const { return fullPage && revealed.hidden(); }
    bool sessionMenuVisible() const { return sessionMenu; }
    bool editionMenuVisible() const { return editionMenu; }
    bool editionVisible() const { return page == Page::Edition; }
    Request command() const { return selected; }
    bool conversationVisible() const { return page == Page::Status && showingConversation; }
    void beginTake() {
        // A queued touch belongs to the previous draft, never the next result.
        buttons.clear();
        browsing = paging = showingConversation = false;
    }
    const std::vector<Button>& controls() const { return buttons; }

private:
    std::vector<uint8_t> edges;
    void compose(const plus_font::Font& font, uint8_t* pixels, const Snapshot& state);
    std::shared_ptr<const Conversation> writingTo;
    std::optional<Manuscript> editing;
    std::shared_ptr<const Revision> revision;
    Action write(Manuscript::Result result);
    ThumbIndex thumb;
    Action previewItem();
    bool switcher = false, canSwitch = false, switcherTab = false;
    bool preciseLight = false;
    int samplePage=0, themeSplit=0;
    bool sessionMenu = false;
    books::Drawer drawer = books::Drawer::Type;
    books::Format previewStyle;
    bool editingEdition = false, editionMenu = false;
    bool readingPage = false, viewingIllustration = false, adjustingType = false;
    NewsRequest newsRequest;
    books::Request bookRequest;
    bool hasHome = false, receiveFromHome = false;
    bool fullPage = false;
    nav::Bars revealed;
    EditionLayout article;
    SectionIndex sections;
    size_t articlePage = 0, articlePages = 0;
    ArticlePosition sourceOrigin;
    Request selected;
    std::string bookmarkHub;
    std::shared_ptr<const Conversation> displayed;
    std::vector<Line> lines;
    std::map<std::string, size_t> bookmarks;
    TranscriptPages transcript;
    bool browsing = false, paging = false, showingConversation = false;
    bool localPaging = false;
    size_t draftPage = 0, selectedWord = std::string::npos;
    std::weak_ptr<const DraftView> edited;
    enum class Page { Home, Edition, Books, Status, Networks, Password, Network, Settings, Themes, ReadingControls, MacConnection, Hubs, CrossPoint };
    Patchbay hubPanel;
    Page settingsReturn = Page::Status;
    Page networkReturn = Page::Status;
    Page page = Page::Status;
    Stations dial;
    Typewriter typewriter;
    std::string ssid, password;
    bool secured = false;
    std::vector<Button> buttons;
};
}
