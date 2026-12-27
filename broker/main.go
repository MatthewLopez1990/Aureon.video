// The optional single-owner broker holds Higgsfield credentials outside the desktop app.
// Bind only to loopback. Terminate HTTPS in the owner's reverse proxy.
package main

import (
	"context"
	"crypto/subtle"
	"encoding/json"
	"errors"
	"io"
	"log"
	"net/http"
	"os"
	"regexp"
	"time"
)

const serviceBase = "https://api.higgsfield.ai"
const maxReply = 2 << 20
const maxBody = 34 << 20

var requestID = regexp.MustCompile(`^[A-Za-z0-9_-]{1,128}$`)

type broker struct {
	vendor string
	client *http.Client
}

func vendorClient(transport http.RoundTripper) *http.Client {
	return &http.Client{Transport: transport, Timeout: 80 * time.Second, CheckRedirect: refuseRedirect}
}
func newAPI(pair, token string, transport http.RoundTripper) http.Handler {
	client := vendorClient(transport)
	b := &broker{vendor: "Key " + pair, client: client}
	routes := http.NewServeMux()
	routes.HandleFunc("POST /v1/submit", b.submit)
	routes.HandleFunc("GET /v1/requests/{id}/status", b.inspect)
	routes.HandleFunc("POST /v1/requests/{id}/cancel", b.inspect)
	return restrict(token, routes)
}
func refuseRedirect(*http.Request, []*http.Request) error { return http.ErrUseLastResponse }
func restrict(token string, next http.Handler) http.Handler {
	return http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		w.Header().Set("Cache-Control", "no-store")
		if subtle.ConstantTimeCompare([]byte(r.Header.Get("Authorization")), []byte("Bearer "+token)) != 1 {
			http.Error(w, "Access denied", http.StatusUnauthorized)
			return
		}
		next.ServeHTTP(w, r)
	})
}
func (b *broker) inspect(w http.ResponseWriter, r *http.Request) {
	if !requestID.MatchString(r.PathValue("id")) {
		http.Error(w, "Invalid receipt", http.StatusBadRequest)
		return
	}
	b.forward(w, r.Context(), r.Method, r.URL.Path[len("/v1/"):], nil, "")
}
func (b *broker) submit(w http.ResponseWriter, r *http.Request) {
	defer r.Body.Close()
	order, err := decode(http.MaxBytesReader(w, r.Body, maxBody))
	if err != nil {
		http.Error(w, "Invalid generation request", http.StatusBadRequest)
		return
	}
	if err = b.attach(r.Context(), order); err != nil {
		http.Error(w, "Reference preparation failed", http.StatusBadGateway)
		return
	}
	b.forward(w, r.Context(), http.MethodPost, order.Endpoint, order.Input, order.Operation)
}

func (b *broker) forward(w http.ResponseWriter, ctx context.Context, method, path string, input map[string]any, operation string) {
	response, err := b.vendorRequest(ctx, method, path, input, operation)
	if err != nil {
		http.Error(w, "Provider unavailable", http.StatusBadGateway)
		return
	}
	defer response.Body.Close()
	copyResponse(w, response)
}
func copyResponse(w http.ResponseWriter, response *http.Response) {
	data, err := io.ReadAll(io.LimitReader(response.Body, maxReply+1))
	if err != nil || len(data) > maxReply {
		http.Error(w, "Invalid response", http.StatusBadGateway)
		return
	}
	if header := response.Header.Get("Retry-After"); header != "" {
		w.Header().Set("Retry-After", header)
	}
	w.Header().Set("Content-Type", "application/json")
	w.WriteHeader(response.StatusCode)
	if response.StatusCode >= 200 && response.StatusCode < 300 {
		_, _ = w.Write(data)
	}
}

func credentials(get func(string) string) (string, string, error) {
	id, secret, token := get("HF_API_KEY_ID"), get("HF_API_KEY_SECRET"), get("AUREON_BROKER_TOKEN")
	if id == "" || secret == "" || len(token) < 32 {
		return "", "", errors.New("set HF_API_KEY_ID, HF_API_KEY_SECRET and a private AUREON_BROKER_TOKEN of at least 32 characters")
	}
	return id + ":" + secret, token, nil
}
func server(get func(string) string) (*http.Server, error) {
	pair, token, err := credentials(get)
	if err != nil {
		return nil, err
	}
	return &http.Server{Addr: "127.0.0.1:8799", Handler: newAPI(pair, token, nil),
		ReadHeaderTimeout: 8 * time.Second, ReadTimeout: 90 * time.Second, WriteTimeout: 180 * time.Second,
		IdleTimeout: 30 * time.Second}, nil
}
func start(get func(string) string, serve func(*http.Server) error) error {
	daemon, err := server(get)
	if err != nil {
		return err
	}
	return serve(daemon)
}
func main() { log.Fatal(start(os.Getenv, (*http.Server).ListenAndServe)) }

func readOne(reader io.Reader, destination any) error {
	d := json.NewDecoder(reader)
	d.DisallowUnknownFields()
	if err := d.Decode(destination); err != nil {
		return err
	}
	if d.Decode(new(any)) != io.EOF {
		return errors.New("expected one JSON object")
	}
	return nil
}
