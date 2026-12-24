package relay

import (
	"context"
	"net"
	"tailscale.com/tstest/integration"
	"tailscale.com/tstest/integration/testcontrol"
	"tailscale.com/types/logger"
	"testing"
	"time"
)

func TestRelay(t *testing.T) {
	ctx, cancel := context.WithTimeout(t.Context(), 30*time.Second)
	defer cancel()
	control := &testcontrol.Server{RequireAuth: true, DERPMap: integration.RunDERPAndSTUN(t, logger.Discard, "127.0.0.1")}
	reader, hub := nodes(t, ctx, control, nil)
	ln, err := hub.Listen("tcp", ":9180")
	if err != nil {
		t.Fatal(err)
	}
	defer ln.Close()
	address, _ := hub.TailscaleIPs()
	conn, err := reader.Dial(ctx, "tcp", net.JoinHostPort(address.String(), "9180"))
	if err != nil {
		t.Fatal(err)
	}
	conn.Close()
	verifyRelay(t, ctx, reader, hub)
}
