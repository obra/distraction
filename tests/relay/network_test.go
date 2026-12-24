package relay

import (
	"context"
	"encoding/json"
	"io"
	"net"
	"net/http"
	"net/http/httptest"
	"os"
	"strings"
	"testing"
	"time"

	"tailscale.com/envknob"
	"tailscale.com/net/netns"
	"tailscale.com/tailcfg"
	"tailscale.com/tsnet"
	"tailscale.com/tstest/integration"
	"tailscale.com/tstest/integration/testcontrol"
	"tailscale.com/types/logger"
)

// Use loopback listeners and give each in-process node its own temporary
// identity. No state or credentials come from the system Tailscale service.
func nodes(t *testing.T, ctx context.Context, control *testcontrol.Server, prompt func(string, string)) (*tsnet.Server, *tsnet.Server) {
	t.Helper()
	netns.SetEnabled(false)
	t.Cleanup(func() { netns.SetEnabled(true) })
	for _, k := range []string{"TS_AUTHKEY", "TS_AUTH_KEY", "TS_CLIENT_SECRET", "TS_CLIENT_ID"} {
		envknob.SetenvForTest(t, k, "")
	}
	envknob.SetenvForTest(t, "TS_NO_LOGS_NO_SUPPORT", "true")
	envknob.SetenvForTest(t, "TS_DEBUG_ALWAYS_USE_DERP", "true")
	control.Logf = logger.Discard
	mux := http.NewServeMux()
	mux.HandleFunc("/auth/", func(w http.ResponseWriter, r *http.Request) {
		if r.Method == "GET" {
			io.WriteString(w, `<form method="post"><button>Approve local Metalio simulator</button></form>`)
			return
		}
		if r.Method != "POST" || !control.CompleteAuth(r.URL.Path) {
			http.Error(w, "Invalid approval", 400)
			return
		}
		io.WriteString(w, "Local simulator approved.")
	})
	mux.Handle("/", control)
	control.HTTPTestServer = httptest.NewServer(mux)
	t.Cleanup(control.HTTPTestServer.Close)
	login := func(name string, approve func(string)) *tsnet.Server {
		s := &tsnet.Server{Dir: t.TempDir(), Hostname: name, ControlURL: control.BaseURL(), UserLogf: logger.Discard}
		lc, err := s.LocalClient()
		if err != nil {
			t.Fatal(err)
		}
		t.Cleanup(func() { s.Close() })
		for {
			status, err := lc.Status(ctx)
			if err != nil {
				t.Fatal(err)
			}
			if strings.HasPrefix(status.AuthURL, control.BaseURL()+"/auth/") {
				approve(status.AuthURL)
				break
			}
			time.Sleep(50 * time.Millisecond)
		}
		if _, err := s.Up(ctx); err != nil {
			t.Fatal(err)
		}
		return s
	}
	auto := func(url string) {
		if !control.CompleteAuth(url) {
			t.Fatal("local enrollment failed")
		}
	}
	hub := login("hub", auto)
	address, _ := hub.TailscaleIPs()
	reader := login("reader", func(url string) {
		if prompt == nil {
			auto(url)
		} else {
			prompt(url, address.String())
		}
	})
	return reader, hub
}

func verifyRelay(t *testing.T, ctx context.Context, reader, hub *tsnet.Server) {
	lc, err := reader.LocalClient()
	if err != nil {
		t.Fatal(err)
	}
	ip, _ := hub.TailscaleIPs()
	pong, err := lc.Ping(ctx, ip, tailcfg.PingDisco)
	if err != nil || pong.DERPRegionID != 1 || pong.Endpoint != "" {
		t.Fatalf("expected DERP ping: %v, %v", pong, err)
	}
}

func forward(t *testing.T, listener net.Listener, connect func() (net.Conn, error)) {
	t.Cleanup(func() { listener.Close() })
	go func() {
		for {
			local, err := listener.Accept()
			if err != nil {
				return
			}
			go func() {
				defer local.Close()
				remote, err := connect()
				if err != nil {
					return
				}
				defer remote.Close()
				go func() { io.Copy(remote, local); remote.Close() }()
				io.Copy(local, remote)
			}()
		}
	}()
}

// The SDL launcher owns stdin. Exiting tears down both nodes and all listeners.
func TestSimulator(t *testing.T) {
	if os.Getenv("METALIO_HUB") == "" {
		t.Skip()
	}
	control := &testcontrol.Server{RequireAuth: true, DERPMap: integration.RunDERPAndSTUN(t, logger.Discard, "127.0.0.1")}
	out := json.NewEncoder(os.Stdout)
	ctx, cancel := context.WithTimeout(t.Context(), 10*time.Minute)
	defer cancel()
	reader, hub := nodes(t, ctx, control, func(url, address string) {
		out.Encode(map[string]string{"url": url, "host": address})
	})
	ip, _ := hub.TailscaleIPs()
	bridge := func(port, target string) int {
		in, err := hub.Listen("tcp", ":"+port)
		if err != nil {
			t.Fatal(err)
		}
		forward(t, in, func() (net.Conn, error) { return net.Dial("tcp", "127.0.0.1:"+target) })
		out, err := net.Listen("tcp", "127.0.0.1:0")
		if err != nil {
			t.Fatal(err)
		}
		forward(t, out, func() (net.Conn, error) {
			ctx, cancel := context.WithTimeout(t.Context(), 6*time.Second)
			defer cancel()
			return reader.Dial(ctx, "tcp", net.JoinHostPort(ip.String(), port))
		})
		return out.Addr().(*net.TCPAddr).Port
	}
	hubPort := bridge("9180", os.Getenv("METALIO_HUB"))
	voicePort := bridge("9181", os.Getenv("METALIO_VOICE"))
	verifyRelay(t, ctx, reader, hub)
	self, _ := reader.TailscaleIPs()
	out.Encode(map[string]any{"ip": self.String(), "hub": hubPort, "voice": voicePort})
	io.Copy(io.Discard, os.Stdin)
}
