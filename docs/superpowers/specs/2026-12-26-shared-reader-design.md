# Shared reading interface for Distraction

The two touch readers should work the same way. A reader switching devices should find the same apps, story actions, sessions and reading controls in predictable places. Only the available space and device capabilities should change the presentation.

## Approaches

Use shared controllers for navigation and tap targets as well as for the common screen layouts. Let the available pixels and font strikes determine the number of lines. Sharing only typography would leave two versions of every interaction. Jesse chose shared controllers. Move common behavior out of each frontend, retaining adapters for the platform-specific rendering, voice, keyboard, networking and power. Start with the common screens below, retaining device-specific setup, safety dialogs and specialized controls.

## Behavior

- Home shows Books, Edition and Evener in that order, with details drawn from current state. Never issue a network or disk request to decorate Home. Give settings and receiving files clear access. Keep CrossPoint behind Settings. Show hardware-only features honestly in the simulator.
- Use measured text and whole glyphs. Fit long labels with an ellipsis. Reserve a separate space for values, short state labels and navigation. Preserve a usable pager through errors.
- Live and Projects share tabs, filters, project and status labels, four full-width rows on A4 and six on Plus and paging. Always reserve a one-line preview on both. Use the extra height for more content. Disambiguate project names from available host and folder data. Read-only windows omit New and Reply. Open to the latest exchange in a new conversation. Latest returns to that end. Retain visual distinctions between speakers. Provide a direct way back to sessions.
- Edition keeps the complete section brief and one story-count link. Measure each headline, excerpt, outlet line and section heading. Fit complete rows before giving the lead any extra lines. Track the selected story by position in the publication. Each screen calculates page boundaries from its own type and space, so a return to the list includes that story. Preserve selection across full view and list. Keep citations tappable in the story, put the complete source list behind Sources, and let the next page turn at the end go directly to the next story.
- Keep brightness and warmth first in Settings. Share the Reading controls destination, light tracks, toggles, choices and tap areas. Device adapters apply supported settings and retain their own storage. Show only local controls and Mac connection in read-only windows.
- Place Unread and All directly over the articles in Inbox, Saved and individual feeds. Keep the parent and menu in the header, with no second set of destinations.
- Keep the Inbox fetch size independent of the number of articles that fit on the panel. Each touch reader measures a source line and up to three lines of headline, then uses the whole row as a tap target. Show the visible article range. The controller moves within the loaded batch immediately and requests a cursor change only at its boundaries. Returning from an article or a group locates the screen containing its row. Retain one preceding batch of headlines so a reverse turn can restore it even if the live feed has changed. The X4 retains its smaller fixed batch.
- Give Edition a stable menu with Paper, Sections, Stories, Inbox, Feeds, Saved, Sync and Home reachable without paging past citations. Separate transient loading from the menu. Keep opening a story free of read and save mutations.
- Put the parent destination at the left and type and menu controls at the right of normal reading headers. Keep paging controls in the footer. Use the same reveal gesture in full-page reading on both touch devices. Preserve independent side and vertical margins in Books and Edition. The vertical margin applies to immersive reading, and the side margin is shared between modes within an app. Keep both apps' saved formats independent. Keep book-specific controls, A4 touch gestures, Plus dictation and existing device settings available. Reuse shared type, selection and light controls where applicable.

## Controls and return paths

- Give each row one target. Chevrons open a destination. Filled bookmark icons indicate saved pages and articles. Checkboxes change independent settings. An underline selects one of several fixed choices. Use bold sans text for toolbar and paging actions, regular text for counts and status. A source name beneath a summary describes its story. Links within the text remain underlined.
- Preserve the place that led to a detail view. Returning from an inline citation restores the passage. Returning from the Sources list restores that list first. A feed remembers the directory page that opened it. The selection mark on a story list predicts what Full view will open.
- A slow request replaces navigation with a named action and Cancel at the upper right. Taps on the waiting screen belong to that request. Cancellation must leave the navigation cursor and previous page intact.
- The real-data windows use the subscription directory because the full sidebar computes unrelated paper counts. They show read-only service data and omit physical actions. Verify mutations separately against disposable services.

## Verification and boundaries

Review both sizes with the firmware fonts. Exercise navigation, boundaries, pagination, long text and read-only behavior with host tests, and repeat the live read-only walkthrough on the Mac. Use examples in public fixtures. Keep personal data out of the repository. No physical device interaction, display driver changes, server or credential changes, publication or deployment. Exact spacing, labels and adapter details are implementation choices.
