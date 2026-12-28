# Shared reading interface for Distraction

The two touch readers should work the same way. A reader switching devices should find the same apps, story actions, sessions and reading controls in predictable places. Only the available space and device capabilities should change the presentation.

## Approaches

Use shared controllers for navigation and tap targets as well as for the common screen layouts. Let the available pixels and font strikes determine the number of lines. Sharing only typography would leave two versions of every interaction. Jesse chose shared controllers. Move common behavior out of each frontend, retaining adapters for the platform-specific rendering, voice, keyboard, networking and power. Start with the common screens below, retaining device-specific setup, safety dialogs and specialized controls.

## Themes

Snow Crash and Diamond Age share destinations and page gestures. Each layout registers its own active areas while drawing. Keep a shortcut separate from the title or preview that resumes an app. Snow Crash separates the preview from its shortcut with a bright key. Diamond Age follows a dotted leader to the shortcut. The canvas carries the theme so each picker card can render the actual controls with its own style in a single frame. Shared widgets draw the outlines, depth, dividers and selection marks. Home uses one-bit illustrations packed from the original artwork in `art/`. No screen needs a second framebuffer for theme selection.

The quick drawer displays the actual built-in type strikes in increasing size order. Every theme separates size from leading so readers can compare the same passage at different line spacings. Snow Crash uses three diagrams in the quick drawer and the Type pane. The immersive margin editor treats the actual passage as the control. The initial contact chooses a side, top, bottom or the text. On release, apply a single change to both horizontal margins, both vertical margins or leading. The nine miniature pages and three leading samples provide the same choices to tap-only drivers.

The library uses the same six entry indices for List and Covers. Visible books share their one-bit jacket between views. A large baseline JPEG streams from the ZIP member into thumbnail-sized bins, with a bounded decoder for other supported formats. Changing views never rescans the card.

Live presents work by status. A pending decision leads with the Hub’s question. Grouping by project moves named sessions on the same host together and preserves the reference used to open each transcript. The Hub reports roots and agent counts. A shared project does not imply that one session launched another. Counts cover the loaded batch. A filtered response only establishes its own count.

Home, app lists and passages share a pull-down switcher. Home, the library and reading headers expose a top tab so a tap can also open the switcher. Hiding the header removes its touch target. The switcher temporarily owns touches and paging. Dismissal leaves the visible passage in place. The A4 clips both image planes to keep gray text out of the controls. The two lighting scales also appear in Settings and use the same positions, step buttons and values.

A deeper pull uses its remaining travel to select a loaded item. The same preview opens by tapping Peek on the switcher. One shared index draws both themes, binds each target to its visible item and leaves the underlying app alone until an explicit open. A moving window on long lists keeps individual targets usable. Peeking reads only loaded previews and section text. The live desktop builds accept a Hub subscription snapshot between gestures on the first Live batch, with its pagination cursor. An inspected session follows its reference through reordering. Losing it dismisses the preview. Firmware uses the current session list from the device client. No background session is opened for a preview.

The display layer in Settings exchanges a two-axis light surface for the individual tracks. The sun corresponds to the two existing saved values. This choice of control is temporary. A diagonal release belongs only to the sky. Edge-light gestures keep their usual precedence on the A4.

Diamond Age reserves the masthead in the lead’s first-page inset alongside any cached photograph. The section shortcuts below a short lead consume unused space only. Immersive mode leaves out the masthead and shortcuts, so the printed area follows the reader’s margins.

Each reader stores one theme independently of night mode and the two apps’ reading preferences. Evener measures list headings with the same face it draws. In Books and Edition, themed controls stay outside the visible passage. The simulator tests check the first rows below the book header and compare the same Edition passage across themes.

## Behavior

- Home shows Books, Edition and Evener in that order, with details drawn from current state. Never issue a network or disk request to decorate Home. Give settings and receiving files clear access. Keep CrossPoint behind Settings. Show hardware-only features honestly in the simulator.
- Use measured text and whole glyphs. Fit long labels with an ellipsis. Reserve a separate space for values, short state labels and navigation. Preserve a usable pager through errors.
- Live and Projects share tabs, filters, labels and paging. Fit complete rows with the Inbox headline measurements, up to three lines of title and a one-line preview when available. Use the session or project identity to locate the selected screen within a batch. Only crossing a batch boundary during paging requires the Hub. Disambiguate project names from available host and folder data. Read-only windows omit New and Reply. Open to the latest exchange in a new conversation. Latest returns to that end. Retain visual distinctions between speakers. Provide a direct way back to sessions.
- Edition keeps the complete section brief and one story-count link. Measure each headline, excerpt, outlet line and section heading. Fit complete rows before giving the lead any extra lines. Track the selected story by position in the publication. Each screen calculates page boundaries from its own type and space, so a return to the list includes that story. Preserve selection across full view and list. Keep citations tappable in the story, put the complete source list behind Sources, and let the next page turn at the end go directly to the next story.
- Keep brightness and warmth first in Settings. Share the Reading controls destination, light tracks, toggles, choices and tap areas. Device adapters apply supported settings and retain their own storage. Show only local controls and Mac connection in read-only windows.
- Place Unread and All directly over the articles in Inbox, Saved and individual feeds. Keep the parent and menu in the header, with no second set of destinations.
- Keep the Inbox fetch size independent of the number of articles that fit on the panel. Each touch reader measures a source line and up to three lines of headline, then uses the whole row as a tap target. Show the visible article range. The controller moves within the loaded batch immediately and requests a cursor change only at its boundaries. Returning from an article or a group locates the screen containing its row. Retain one preceding batch of headlines so a reverse turn can restore it even if the live feed has changed. The X4 retains its smaller fixed batch.
- Give Edition a stable menu with Paper, Sections, Stories, Inbox, Feeds, Saved, Sync and Home reachable without paging past citations. Separate transient loading from the menu. Keep opening a story free of read and save mutations.
- Put the parent destination at the left and type and menu controls at the right of normal reading headers. Keep paging controls in the footer. In full-page reading, reserve the middle third for revealing controls on both touch readers. The outer thirds turn pages across the full height, with visible links and illustrations taking priority. Preserve independent side and vertical margins in Books and Edition. The vertical margin applies to immersive reading, and the side margin is shared between modes within an app. Keep both apps' saved formats independent. Keep book-specific controls, A4 touch gestures, Plus dictation and existing device settings available. Reuse shared type, selection and light controls where applicable.

## Controls and return paths

- Give each list row one target. On Home, the illustration belongs to the app row. Only the labelled shortcut beneath it opens another destination. Chevrons open a destination. Filled bookmark icons indicate saved pages and articles. Rocker switches change independent settings. A filled inset marks the current choice in a group. Use bold sans text for toolbar and paging actions, regular text for counts and status. A source name beneath a summary describes its story. Links within the text remain underlined.
- Preserve the place that led to a detail view. Returning from an inline citation restores the passage. Returning from the Sources list restores that list first. A feed remembers the directory page that opened it. The selection mark on a story list predicts what Full view will open.
- A slow request replaces navigation with a named action and Cancel at the upper right. Taps on the waiting screen belong to that request. Cancellation must leave the navigation cursor and previous page intact.
- The real-data windows use the subscription directory because the full sidebar computes unrelated paper counts. They show read-only service data and omit physical actions. Verify mutations separately against disposable services.

## Drawing and gestures

The shared controls in `main/widgets.h` draw into the existing one-bit surface. A raised edge identifies an action, solid ink identifies a selection and a narrow stippled shadow separates the reading drawer from the passage. The illustrations and symbols use the same ink. After editing `art/home.svg` or `art/symbols.svg`, run `python3 art/pack.py` with Pillow and rsvg-convert installed. The firmware only needs the packed pixels.

`main/reading_drawer.h` resolves a pull once on release so a moving finger causes no intermediate reflows or refreshes. Reserve the edges for light gestures and the lower center for quick adjustments. Keep Aa and the handle as direct tap paths on both readers. Tapping the preview returns to the passage. In Books, `main/books/navigator.h` maps the ruler to known chapter pages and uses the same return history as links. A drag on a ruler or light slider commits once on release. Each control also accepts a direct tap.

The renderer owns page boundaries because they depend on type and screen dimensions. It sends the first visible index row when opening Index. For reverse turns between stories the Edition controller requests the end of the previous story, leaving each renderer to resolve the last page after layout. In both live simulators, a forward and reverse turn restored identical page pixels with the controls both visible and hidden.

## Verification and boundaries

Review both sizes with the firmware fonts. Exercise navigation, boundaries, pagination, long text and read-only behavior with host tests, and repeat the live read-only walkthrough on the Mac. Use examples in public fixtures. Keep personal data out of the repository. No physical device interaction, display driver changes, server or credential changes, publication or deployment. Exact spacing, labels and adapter details are implementation choices.
