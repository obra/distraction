// Run as an overlay in Edition's API test package. The Plus client only sees
// an ephemeral loopback server. No real device codes or subscriptions are used.
package api_test

import (
	"archive/zip"
	"bufio"
	"bytes"
	"context"
	"encoding/json"
	"fmt"
	"io"
	"io/fs"
	"net/http"
	"net/http/httptest"
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"sync/atomic"
	"testing"
	"time"

	"github.com/obra/edition/internal/api"
	"github.com/obra/edition/internal/service"
)

func TestMetalioEdition(t *testing.T) {
	s := newAuthTestServer(t, false)
	ctx := context.Background()
	user, err := s.authService.SetupOwner(ctx, "reader", "a disposable local reader password")
	if err != nil {
		t.Fatal(err)
	}
	app := apiTestApp{db: s.db}
	feed := app.seedFeed(t, ctx, "https://example.org/feed", "Field Notes")
	other := app.seedFeed(t, ctx, "https://example.net/feed", "The Dispatch")
	for i := 0; i < 8; i++ {
		app.seedFeed(t, ctx, fmt.Sprintf("https://example.org/empty-%d", i), fmt.Sprintf("Village %d", i))
	}
	now := time.Now().UTC()
	a := app.seedArticle(t, ctx, feed, "first", now, false)
	b := app.seedArticle(t, ctx, other, "second", now.Add(-time.Minute), false)
	for i := 0; i < 28; i++ {
		app.seedArticle(t, ctx, feed, fmt.Sprintf("day-%d", i), now.Add(-time.Duration(i+2)*time.Hour), false)
	}
	app.seedCluster(t, ctx, "Two views of the harbor", a, b)
	if _, err = s.db.Exec(ctx, "UPDATE articles SET content_text = ?, extracted_text = ? WHERE id = ?", "A short preview", strings.Repeat("From the harbor, the island looks close enough to touch.\n\n", 80), a); err != nil {
		t.Fatal(err)
	}
	cmd := exec.Command(os.Getenv("METALIO_TEST"), strings.TrimPrefix(s.server.URL, "http://127.0.0.1:"))
	output, err := cmd.StdoutPipe()
	if err != nil {
		t.Fatal(err)
	}
	input, err := cmd.StdinPipe()
	if err != nil {
		t.Fatal(err)
	}
	cmd.Stderr = os.Stderr
	if err = cmd.Start(); err != nil {
		t.Fatal(err)
	}
	defer cmd.Process.Kill()
	reader := bufio.NewScanner(output)
	if !reader.Scan() {
		t.Fatal("expected a pairing code")
	}
	if _, _, err = s.deviceAuth.Approve(ctx, reader.Text(), &user.ID, true); err != nil {
		t.Fatal(err)
	}
	fmt.Fprintln(input, "approved")
	input.Close()
	if err = cmd.Wait(); err != nil {
		t.Fatal(err)
	}
	if !app.articleReadState(t, ctx, a) || app.articleReadState(t, ctx, b) {
		t.Fatal("only the chosen source should be read")
	}
}

func TestMetalioOffline(t *testing.T)  { exerciseNewspaper(t, false) }
func TestMetalioPortable(t *testing.T) { exerciseNewspaper(t, true) }

// Use the same picture in a cluster and a standalone item. Edition must
// convert the PNG, and the reader can reuse one copy for both stories.
type railwayPublisher struct {
	picture  []byte
	requests atomic.Int32
}

func (p *railwayPublisher) RoundTrip(req *http.Request) (*http.Response, error) {
	if req.URL.Host != "images.example" || req.URL.Path != "/railway.png" {
		return nil, fmt.Errorf("unexpected image request")
	}
	p.requests.Add(1)
	return &http.Response{StatusCode: http.StatusOK, Header: http.Header{"Content-Type": {"image/png"}}, Body: io.NopCloser(bytes.NewReader(p.picture))}, nil
}

func exerciseNewspaper(t *testing.T, portable bool) {
	s := newAuthTestServer(t, false)
	ctx := context.Background()
	user, err := s.authService.SetupOwner(ctx, "reader", "local-only disposable account")
	if err != nil {
		t.Fatal(err)
	}
	token, raw, err := s.tokens.CreateToken(ctx, "test reader", &user.ID)
	if err != nil {
		t.Fatal(err)
	}
	app := apiTestApp{db: s.db}
	f := app.seedFeed(t, ctx, "https://field.invalid/rss", "Field Notes")
	g := app.seedFeed(t, ctx, "https://mail.invalid/rss", "The Dispatch")
	now := time.Now().UTC()
	execSQL := func(query string, args ...any) {
		t.Helper()
		if _, err := s.db.Exec(ctx, query, args...); err != nil {
			t.Fatal(err)
		}
	}
	first := app.seedArticle(t, ctx, f, "harbor", now, false)
	second := app.seedArticle(t, ctx, g, "fog", now.Add(-time.Minute), false)
	app.seedCluster(t, ctx, "Offshore weather", first, second)
	var articles []int64
	for i := 0; i < 130; i++ {
		articles = append(articles, app.seedArticle(t, ctx, f, fmt.Sprintf("story-%03d", i), now.Add(-time.Duration(i+2)*time.Hour), false))
	}
	execSQL("UPDATE articles SET url='https://example.org/harbor' WHERE id=?", first)
	execSQL("UPDATE story_clusters SET overview_md='The [harbor master](https://example.org/harbor) reopened the channel at dawn. The island ferry crew reported clear water on the first run, while the coast guard still saw patches of fog near the outer buoy. Both crews expect regular sailings by noon.'")
	execSQL("INSERT INTO editions(title,period_start,period_end,summary_md,summary_html,source_article_count) VALUES ('The morning edition','2026-12-23','2026-12-24',?,'',132)", `**Harbor traffic resumes** after a night of dense fog. [Two crews](https://example.org) saw the lighthouse beam just before dawn. By seven the first ferry had crossed the channel, carrying a full deck of bicycles.

**Across the bay**

The harbor master expects a busy afternoon. Fishing boats have the early tide, leaving the water clear for the school regatta. The best view is from the steps below the old customs house.

**On the islands**

Three boats are bringing books to the little libraries along the coast. The last one is due at the north pier before sunset. Volunteers will be there with carts to carry the boxes up the hill.`)
	execSQL("INSERT INTO edition_topic_briefs(edition_id,topic_name,topic_slug,summary_md,summary_html,cited_article_ids,story_count) SELECT id,'World','world','The fog has lifted across the coast. Fishing boats from three countries have arrived for the opening of the winter market.','',json_array(?),1 FROM editions", first)
	for i, name := range []string{"Science and the sea", "Transport", "Arts and letters", "Sport", "Fishing", "Local government"} {
		execSQL("INSERT INTO edition_topic_briefs(edition_id,topic_name,topic_slug,sort_order,summary_md,summary_html,cited_article_ids,story_count) SELECT id,?,?,?,'A dispatch from the harbor.','',json_array(?),? FROM editions", name, fmt.Sprintf("topic-%d", i), i+1, second, 2+i)
	}
	coast := app.seedTopic(t, ctx, "transport", "Transport")
	app.assignTopic(t, ctx, first, coast)
	execSQL("UPDATE edition_topic_briefs SET topic_id=? WHERE topic_name='Transport'", coast)
	execSQL("UPDATE edition_topic_briefs SET summary_md='**Ferry services resume.** The first train will wait for passengers crossing the bay, and night services will follow a new timetable.' WHERE topic_id=?", coast)
	app.assignTopic(t, ctx, articles[2], coast)
	execSQL("UPDATE edition_topic_briefs SET summary_md='Scientists are mapping a network of tidal channels. Their instruments trace how salt water moves through the marshes.' WHERE topic_name='Science and the sea'")
	science := app.seedTopic(t, ctx, "science", "Science and the sea")
	execSQL("UPDATE edition_topic_briefs SET topic_id=? WHERE topic_name='Science and the sea'", science)
	for _, id := range articles[55:120] {
		app.assignTopic(t, ctx, id, science)
	}
	arts := app.seedTopic(t, ctx, "arts", "Arts and letters")
	app.assignTopic(t, ctx, second, arts)
	execSQL("UPDATE edition_topic_briefs SET topic_id=? WHERE topic_name='Arts and letters'", arts)
	for i, item := range []struct {
		title, body string
		topic       int64
	}{
		{"The last train to the ferry", "The new timetable gives passengers ten minutes to change at the pier. The last evening train will now wait for the ferry on stormy nights.", coast},
		{"A bookshop for the outer islands", "A restored pilot boat will carry a thousand titles to the islands this spring. Its owner has spent two years collecting orders by post.", arts},
		{"Notes from the salt marsh", strings.Repeat("A field guide follows the changing seasons across the wide tidal flats. ", 14), arts},
	} {
		member := articles[40+i]
		app.assignTopic(t, ctx, member, item.topic)
		group := app.seedCluster(t, ctx, item.title, member, articles[50+i])
		execSQL("UPDATE story_clusters SET overview_md=?,last_published_at=? WHERE id=?", item.body, now.Add(-time.Duration(i+2)*time.Hour).Format(time.RFC3339Nano), group)
	}
	execSQL("UPDATE articles SET title='A dispatch from the island ferry' WHERE id=?", second)
	execSQL("UPDATE articles SET content_text='A short dispatch.'")
	body := "At first light, the fog rolled back far enough to see the end of the pier. Beyond it, a narrow band of clear water separated the fishing boats from the gray sky.\n\nBy seven, the tide had turned. Three boats left the harbor in single file, following the outer edge of the sandbar.\n\n"
	body += strings.Repeat("海 wind\n", (22500-len(body))/9)
	body += strings.Repeat(" ", 22500-len(body))
	execSQL("UPDATE articles SET extracted_text=?, is_saved=1, title='Morning on the breakwater' WHERE id=?", body, first)
	for i, title := range []string{
		"The lighthouse keeper’s winter log",
		"Mapping the shallow channels that cut the outer islands off from the mainland at low tide",
		"When the ferry stopped at every island",
		"A new home for the boatyard",
		"How a washed-out railway became the coast’s most popular walking trail",
		"The lost maps of Gull Island",
		"Notes from the salt marsh",
		"First snow on the breakwater",
	} {
		execSQL("UPDATE articles SET title=? WHERE guid=?", title, fmt.Sprintf("story-%03d", i))
	}
	site := s.server
	publisher := &railwayPublisher{}
	var recentContinuations, batches, warmBatches atomic.Int32
	var slow atomic.Bool
	var sections, sources, papers atomic.Int32
	stalled := make(chan struct{}, 2)
	if !portable || os.Getenv("BOARD") != "x4" {
		path := filepath.Join(filepath.Dir(os.Getenv("METALIO_TEST")), "..", "main", "generated", "railway.epub")
		book, err := zip.OpenReader(path)
		if err != nil {
			t.Fatal(err)
		}
		defer book.Close()
		publisher.picture, err = fs.ReadFile(&book.Reader, "Book/railway.png")
		if err != nil {
			t.Fatal(err)
		}
		execSQL("UPDATE articles SET content_html=? WHERE id IN (?,?)", "<img src='https://images.example/railway.png'>", first, articles[2])
		for i, id := range articles[55:59] {
			execSQL("UPDATE articles SET content_html=? WHERE id=?", fmt.Sprintf("<img src='https://images.example/railway.png?plate=%d'>", i), id)
		}
		stream := service.NewStreamService(s.db).WithOfflineImageTransport(publisher)
		router := api.NewRouter(api.RouterDeps{
			Auth: s.auth, Stream: stream, Mutations: service.NewMutationService(s.db, nil),
			Feeds: service.NewFeedService(s.db, nil, nil, nil), Tokens: s.tokens,
		})
		site = httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
			if portable {
				hold := strings.HasPrefix(r.URL.Path, "/api/articles/") && sources.Add(1) == 1
				if r.URL.Path == "/api/stream" {
					hold = true
				}
				if strings.HasPrefix(r.URL.Path, "/api/offline/topics/") {
					switch sections.Add(1) {
					case 1, 4:
						hold = true
					case 2:
						w.WriteHeader(http.StatusServiceUnavailable)
						return
					}
				}
				if r.URL.Path == "/api/offline/paper" && papers.Add(1) == 3 {
					// A background recheck on the warm card must yield to a
					// local request even when the server sends no headers.
					hold = true
				}
				if hold {
					stalled <- struct{}{}
					select {
					case <-r.Context().Done():
					case <-time.After(3 * time.Second):
						t.Error("Edition request was not cancelled")
					}
					return
				}
			}
			if slow.Load() && r.URL.Path == "/api/offline/paper" {
				time.Sleep(5100 * time.Millisecond)
			}
			if r.URL.Path == "/api/offline/topics" && r.Method == "POST" {
				attempt := batches.Add(1)
				body, err := io.ReadAll(r.Body)
				var input struct {
					IDs      []int64  `json:"topic_ids"`
					MaxBytes int      `json:"max_bytes"`
					Versions []string `json:"known_versions"`
				}
				if err != nil || json.Unmarshal(body, &input) != nil {
					t.Error("invalid section request")
				}
				if slow.Load() {
					if attempt == 1 {
						if input.MaxBytes != 128*1024 {
							t.Errorf("slow paper requested %d bytes", input.MaxBytes)
						}
						w.Header().Set("Content-Length", "512")
						io.WriteString(w, "{")
						return
					}
					if input.MaxBytes != 64*1024 {
						t.Errorf("short read did not reduce reply size, got %d bytes", input.MaxBytes)
					}
				}
				r.Body = io.NopCloser(bytes.NewReader(body))
				if len(input.IDs) == 3 && len(input.Versions) == 3 && input.Versions[0] != "" && input.Versions[1] != "" && input.Versions[2] != "" {
					warmBatches.Add(1)
				}
			}
			query := r.URL.Query()
			if query.Get("s") == statePrefix+"reading-list" && !query.Has("xt") && query.Has("c") {
				recentContinuations.Add(1)
			}
			router.ServeHTTP(w, r)
		}))
		defer site.Close()
	}
	cmd := exec.Command(os.Getenv("METALIO_TEST"), strings.TrimPrefix(site.URL, "http://127.0.0.1:"), t.TempDir())
	input, err := cmd.StdinPipe()
	if err != nil {
		t.Fatal(err)
	}
	output, err := cmd.StdoutPipe()
	if err != nil {
		t.Fatal(err)
	}
	cmd.Stderr = os.Stderr
	if err = cmd.Start(); err != nil {
		t.Fatal(err)
	}
	defer cmd.Process.Kill()
	if portable {
		fmt.Fprintln(input, raw)
		if os.Getenv("BOARD") != "x4" {
			for range 5 {
				select {
				case <-stalled:
					fmt.Fprintln(input, "stalled")
				case <-time.After(10 * time.Second):
					t.Fatal("expected a stalled Edition request")
				}
			}
		}
		input.Close()
		if err = cmd.Wait(); err != nil {
			t.Fatal(err)
		}
		if app.articleReadState(t, ctx, first) || !app.articleReadState(t, ctx, second) {
			t.Fatal("expected a read on just the source selected in the article menu")
		}
		return
	}
	fmt.Fprintln(input, raw, first, second)
	reader := bufio.NewScanner(output)
	expect := func(name string) {
		t.Helper()
		if !reader.Scan() || reader.Text() != name {
			t.Fatalf("reader did not reach %s", name)
		}
	}
	expect("offline")
	if batches.Load() != 3 || warmBatches.Load() != 2 {
		t.Fatalf("three passes should have one section batch each and two with all versions after remount, got %d and %d", batches.Load(), warmBatches.Load())
	}
	if n := publisher.requests.Load(); n != 5 {
		t.Fatalf("first card made %d image requests, want 5", n)
	}
	// An explicit later unread must survive even when the old value was false.
	execSQL("UPDATE articles SET is_read=0 WHERE id=?", first)
	execSQL("UPDATE articles SET is_read=1 WHERE guid='story-024'")
	execSQL("DELETE FROM articles WHERE guid='story-025'")
	execSQL("UPDATE articles SET content_text='Second edition' WHERE guid='story-026'")
	fmt.Fprintln(input, "reconnect")
	expect("updated")
	// A warm card should gain hundreds of complete posts in tens of
	// transfers even when the oldest pages have to be revisited as well.
	for i := 0; i < 550; i++ {
		app.seedArticle(t, ctx, f, fmt.Sprintf("batch-%03d", i), now.Add(time.Duration(i+1)*time.Minute), false)
	}
	execSQL("UPDATE articles SET content_text=? WHERE guid LIKE 'batch-%'", strings.Repeat("Delivery ✓ ", 153))
	fmt.Fprintln(input, "arrivals")
	expect("downloaded")
	if app.articleReadState(t, ctx, first) || !app.articleReadState(t, ctx, second) {
		t.Fatal("failed to reconcile independent reads")
	}
	// Nothing in this edition fits inline in the revalidation response.
	execSQL("UPDATE articles SET extracted_text=?", strings.Repeat("Storm warning. ", 1000))
	// Transport also has its own illustration beyond the shared paper lead.
	execSQL("UPDATE articles SET content_html=? WHERE id=?", "<img src='https://images.example/railway.png?ferry'>", articles[2])
	fmt.Fprintln(input, "long")
	expect("lead")
	// The newest read item heads the recent stream. Older unread items
	// should reach the card before that stream fills in the archive.
	const dispatches = 3600
	var oldest int64
	for i := 0; i < dispatches; i++ {
		id := app.seedArticle(t, ctx, f, fmt.Sprintf("dispatch-%04d", i), now.Add(time.Duration(i+1)*time.Minute), false)
		if i == 0 {
			oldest = id
		}
	}
	read := app.seedArticle(t, ctx, g, "evening-roundup", now.Add((dispatches+1)*time.Minute), true)
	execSQL("UPDATE articles SET extracted_text=guid")
	fmt.Fprintln(input, "archive", oldest, read, dispatches+1)
	expect("archived")
	// Both full overviews should fit together even though they exceed 64 KiB.
	execSQL("UPDATE story_clusters SET overview_md=? WHERE headline IN ('The last train to the ferry','A bookshop for the outer islands')", strings.Repeat("harbor. ", 5000))
	batches.Store(0)
	fmt.Fprintln(input, "sections")
	expect("expanded")
	if n := batches.Load(); n != 1 {
		t.Fatalf("expected both changed pages in one request, got %d", n)
	}
	batches.Store(0)
	fmt.Fprintln(input, "warm")
	expect("reused")
	if n := batches.Load(); n != 1 {
		t.Fatalf("expected one warm request, got %d", n)
	}
	// A slow paper followed by a truncated reply must not restart the paper or lose the saved versions.
	batches.Store(0)
	slow.Store(true)
	fmt.Fprintln(input, "slow")
	expect("recovered")
	slow.Store(false)
	if n := batches.Load(); n != 2 {
		t.Fatalf("expected a short read and a smaller complete reply, got %d requests", n)
	}
	// A single unread body will not fit. The last saved item is on a
	// second page, well beyond the newest items in the recent stream.
	execSQL("DELETE FROM edition_topic_briefs")
	execSQL("UPDATE story_clusters SET overview_md=''")
	execSQL("UPDATE articles SET is_read=1, is_saved=guid BETWEEN 'dispatch-0000' AND 'dispatch-0128'")
	execSQL("UPDATE articles SET is_read=0, extracted_text=? WHERE id=?", strings.Repeat("x", 384*1024), read)
	recentContinuations.Store(0)
	fmt.Fprintln(input, "limited")
	expect("saved")
	if extra := recentContinuations.Load(); extra != 0 {
		t.Fatalf("requested %d more recent pages after running out of space on the first", extra)
	}
	if err = s.tokens.DeleteToken(ctx, token.ID, user.ID); err != nil {
		t.Fatal(err)
	}
	fmt.Fprintln(input, "revoked")
	input.Close()
	if err = cmd.Wait(); err != nil {
		t.Fatal(err)
	}
}
