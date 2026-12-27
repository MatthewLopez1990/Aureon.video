package main

import (
	"bytes"
	"crypto/rand"
	"encoding/base64"
	"encoding/hex"
	"encoding/json"
	"image"
	"image/png"
	"io"
	"net/http"
	"net/http/httptest"
	"strings"
	"testing"
)

const operation = "5b633be0-e456-452b-aef2-92f9dbb15ad2"

type step struct {
	method, path string
	status       int
	body         string
}
type fakeAPI struct {
	t        *testing.T
	expected []step
	key      string
	received []string
}

func (a *fakeAPI) RoundTrip(r *http.Request) (*http.Response, error) {
	if len(a.expected) == 0 {
		a.t.Fatalf("Unexpected traffic %s", r.URL)
	}
	next := a.expected[0]
	a.expected = a.expected[1:]
	if r.URL.Path != next.path || r.Method != next.method {
		a.t.Fatalf("Unexpected operation %s %s", r.Method, r.URL.Path)
	}
	if r.Method == "PUT" {
		if r.Header.Get("Authorization") != "" || r.Host != "files.higgsfield.ai" || r.Header.Get("Content-Type") != "image/png" {
			a.t.Fatal("Unsafe upload")
		}
	} else if r.Header.Get("Authorization") != "Key "+a.key || r.Host != "api.higgsfield.ai" {
		a.t.Fatal("Wrong authentication boundary")
	}
	if strings.Contains(next.path, "/video") || strings.Contains(next.path, "-to-video") {
		if r.Header.Get("Idempotency-Key") != operation {
			a.t.Fatal("Operation id missing")
		}
	}
	if r.Body != nil {
		b, _ := io.ReadAll(r.Body)
		a.received = append(a.received, string(b))
	}
	return &http.Response{StatusCode: next.status, Body: io.NopCloser(strings.NewReader(next.body)), Header: http.Header{"Retry-After": {"13"}}}, nil
}
func randomText() string {
	data := make([]byte, 32)
	_, _ = rand.Read(data)
	return hex.EncodeToString(data)
}
func run(t *testing.T, method, path, body string, status int, allowed bool, script ...step) ([]string, string) {
	t.Helper()
	key, token := randomText(), randomText()
	upstream := &fakeAPI{t: t, expected: script, key: key}
	api := newAPI(key, token, upstream)
	req := httptest.NewRequest(method, path, strings.NewReader(body))
	if allowed {
		req.Header.Set("Authorization", "Bearer "+token)
	}
	out := httptest.NewRecorder()
	api.ServeHTTP(out, req)
	if len(upstream.expected) > 0 {
		t.Fatalf("Expected %d further calls", len(upstream.expected))
	}
	if out.Code != status {
		t.Fatalf("Got %d instead of %d, %q", out.Code, status, out.Body.String())
	}
	if strings.Contains(out.Body.String(), key) || strings.Contains(out.Body.String(), token) {
		t.Fatal("Secret in response")
	}
	if status == 429 && out.Header().Get("Retry-After") != "13" {
		t.Fatal("Retry-After lost")
	}
	return upstream.received, out.Body.String()
}
func submission(endpoint string, images ...string) string {
	body, _ := json.Marshal(map[string]any{"endpoint": endpoint, "operation": operation, "input": map[string]any{"prompt": "sunrise", "duration": 5, "resolution": "720p"}, "images": images})
	return string(body)
}
func TestRouting(t *testing.T) {
	for _, model := range []string{"pixverse/v6/text-to-video", "wan/v2.7/text-to-video", "higgsfield-ai/soul/v2/standard"} {
		payload := submission(model)
		got, reply := run(t, "POST", "/v1/submit", payload, 200, true, step{"POST", "/" + model, 200, `{"request_id":"q"}`})
		if reply != `{"request_id":"q"}` || !strings.Contains(got[0], "sunrise") {
			t.Fatal("Wrong response or input")
		}
	}
	run(t, "GET", "/v1/requests/test-1/status", "", 200, true, step{"GET", "/requests/test-1/status", 200, `{"status":"completed"}`})
	run(t, "POST", "/v1/requests/req-2/cancel", "", 202, true, step{"POST", "/requests/req-2/cancel", 202, ""})
	run(t, "GET", "/v1/requests/test/status", "", 429, true, step{"GET", "/requests/test/status", 429, ""})
}
func pngInput() string {
	var pic bytes.Buffer
	png.Encode(&pic, image.NewRGBA(image.Rect(0, 0, 32, 32)))
	return base64.StdEncoding.EncodeToString(pic.Bytes())
}
func TestApprovedImages(t *testing.T) {
	issue := step{"POST", "/files/generate-upload-url", 200, `{"upload_url":"https://files.higgsfield.ai/temporary","public_url":"https://files.higgsfield.ai/image.png","upload_headers":{"Content-Type":"image/png"}}`}
	put := step{"PUT", "/temporary", 200, ""}
	start := step{"POST", "/pixverse/v6/image-to-video", 202, `{"request_id":"q"}`}
	png := pngInput()
	output, _ := run(t, "POST", "/v1/submit", submission("pixverse/v6/image-to-video", png, png), 202, true, issue, put, issue, put, start)
	if !strings.Contains(output[len(output)-1], "end_image_url") || !strings.Contains(output[len(output)-1], "image.png") {
		t.Fatal("Last view lost")
	}
	output, _ = run(t, "POST", "/v1/submit", submission("pixverse/v6/image-to-video", png), 202, true, issue, put, start)
	if strings.Contains(output[len(output)-1], "end_image_url") {
		t.Fatal("Invented extra reference")
	}
	start.path = "/wan/v2.7/reference-to-video"
	output, _ = run(t, "POST", "/v1/submit", submission("wan/v2.7/reference-to-video", png), 202, true, issue, put, start)
	if !strings.Contains(output[len(output)-1], "image_urls") {
		t.Fatal("Required reference list missing")
	}
	run(t, "POST", "/v1/submit", submission("wan/v2.7/reference-to-video", png), 502, true, issue, step{"PUT", "/temporary", 403, ""})
	run(t, "POST", "/v1/submit", submission("wan/v2.7/reference-to-video", png), 502, true, step{"POST", issue.path, 403, ""})
	for _, data := range []string{`{`, `{"upload_url":"http://example.com/bad"}`, `{"upload_url":"https://files.higgsfield.ai/temporary","public_url":"https://untrusted.invalid/example.png"}`, `{"upload_url":"https://127.0.0.1/a","public_url":"https://files.higgsfield.ai/image.png"}`} {
		run(t, "POST", "/v1/submit", submission("wan/v2.7/reference-to-video", png), 502, true, step{"POST", issue.path, 200, data})
	}
}
func TestLocalDenials(t *testing.T) {
	run(t, "POST", "/v1/submit", "", 401, false)
	run(t, "GET", "/v1/keys", "", 404, true)
	run(t, "GET", "/v1/requests/invalid.id/status", "", 400, true)
	base := submission("wan/v2.7/text-to-video")
	for _, invalid := range []string{"", base + "{}", submission("malicious/endpoint"), submission("pixverse/v6/image-to-video"),
		submission("wan/v2.7/text-to-video", pngInput()), submission("wan/v2.7/reference-to-video", "invalid"),
		submission("wan/v2.7/reference-to-video", "aGVsbG8="), strings.Replace(base, operation, "bad", 1),
		strings.Replace(base, "sunrise", "", 1), strings.Replace(base, "prompt", "image_url", 1),
		strings.Replace(base, "prompt", `"url":"injected"`, 1),
		strings.Replace(base, "duration", "webhook_url", 1)} {
		run(t, "POST", "/v1/submit", invalid, 400, true)
	}
}

func TestConfiguration(t *testing.T) {
	get := func(key string) string { return strings.Repeat("A", 32) }
	value, err := server(get)
	if err != nil || value.Addr != "127.0.0.1:8799" || value.ReadHeaderTimeout.Seconds() != 8 || value.ReadTimeout.Seconds() != 90 || value.WriteTimeout.Seconds() != 180 || value.IdleTimeout.Seconds() != 30 {
		t.Fatal("Unexpected server settings")
	}
	for _, missing := range []string{"HF_API_KEY_ID", "HF_API_KEY_SECRET", "AUREON_BROKER_TOKEN"} {
		_, err := server(func(name string) string {
			if name != missing {
				return get(name)
			}
			if name == "AUREON_BROKER_TOKEN" {
				return strings.Repeat("A", 31)
			}
			return ""
		})
		if err == nil {
			t.Fatal("Server must reject missing credentials", missing)
		}
	}
	if refuseRedirect(nil, nil) != http.ErrUseLastResponse {
		t.Fatal("Redirects must be explicit")
	}
}
func TestInputs(t *testing.T) {
	for _, key := range []string{"duration", "seed", "resolution", "aspect_ratio", "generate_audio", "prompt_extend"} {
		if permitted(key, "bogus") {
			t.Fatal("Bad option", key)
		}
	}
	if !permitted("generate_audio", true) || !permitted("prompt_extend", false) {
		t.Fatal("Supported options")
	}
	for _, ratio := range []string{"16:9", "9:16", "1:1", "4:3", "21:9"} {
		if !permitted("aspect_ratio", ratio) {
			t.Fatal("Supported aspect ratio", ratio)
		}
	}
	for _, ratio := range []string{"3:2", "auto"} {
		if permitted("aspect_ratio", ratio) {
			t.Fatal("Rejected aspect ratio", ratio)
		}
	}
	for _, n := range []float64{1, 15} {
		if !permitted("duration", n) {
			t.Fatal(n)
		}
	}
	for _, n := range []float64{0, 16, 2.4} {
		if permitted("duration", n) {
			t.Fatal(n)
		}
	}
	for _, n := range []float64{0, 2147483647} {
		if !permitted("seed", n) {
			t.Fatal(n)
		}
	}
	if permitted("seed", float64(-1)) || permitted("seed", float64(2147483648)) {
		t.Fatal("Invalid seed")
	}
	if !validPrompt(map[string]any{"prompt": strings.Repeat("a", 3500)}) || validPrompt(map[string]any{"prompt": strings.Repeat("a", 3501)}) {
		t.Fatal("Prompt limits")
	}
	for _, s := range []string{"https://higgsfield.ai/foo", "https://files.higgsfield.ai/path", "https://a.amazonaws.com/x"} {
		if !secureStorage(s) {
			t.Fatal(s)
		}
	}
	for _, s := range []string{"http://higgsfield.ai", "https://a@higgsfield.ai/x", "https://higgsfield.ai:444/", "https://nothiggsfield.ai/", "%"} {
		if secureStorage(s) {
			t.Fatal(s)
		}
	}
}
func TestReplyLimits(t *testing.T) {
	if maxBody != 35651584 || maxReply != 2097152 {
		t.Fatal("Limits must match the transport")
	}
	for _, size := range []int{maxReply, maxReply + 1} {
		w := httptest.NewRecorder()
		copyResponse(w, &http.Response{StatusCode: 200, Body: io.NopCloser(strings.NewReader(strings.Repeat("x", size)))})
		if (size == maxReply) != (w.Code == 200) {
			t.Fatal("Wrong response limit")
		}
	}
	for _, status := range []int{199, 200, 202, 299, 300, 400, 401, 429, 500} {
		w := httptest.NewRecorder()
		copyResponse(w, &http.Response{StatusCode: status, Body: io.NopCloser(strings.NewReader("test"))})
		if (status >= 200 && status < 300) != (w.Body.String() == "test") {
			t.Fatal("Don't disclose upstream errors")
		}
	}
}

func TestStandalone(t *testing.T) {
	if vendorClient(nil).Timeout.Seconds() != 80 {
		t.Fatal("Vendor timeout")
	}
	reject := func(*http.Server) error { t.Fatal("No server without credentials"); return nil }
	if err := start(func(string) string { return "" }, reject); err == nil {
		t.Fatal("Missing credentials")
	}
	entered := false
	err := start(func(string) string { return randomText() }, func(s *http.Server) error { entered = true; return http.ErrServerClosed })
	if !entered || err != http.ErrServerClosed {
		t.Fatal("Return the server result")
	}
}
func TestUploadSizeAndEdges(t *testing.T) {
	for _, size := range [][2]int{{2048, 1}, {1, 2048}, {2049, 1}, {1, 2049}} {
		var pic bytes.Buffer
		png.Encode(&pic, image.NewRGBA(image.Rect(0, 0, size[0], size[1])))
		_, err := approvedImage(base64.StdEncoding.EncodeToString(pic.Bytes()))
		if (size[0] <= 2048 && size[1] <= 2048) != (err == nil) {
			t.Fatalf("Dimension check %v", size)
		}
	}
	raw, _ := base64.StdEncoding.DecodeString(pngInput())
	for _, size := range []int{8 << 20, (8 << 20) + 1} {
		data := make([]byte, size)
		copy(data, raw)
		_, err := approvedImage(base64.StdEncoding.EncodeToString(data))
		if (size == 8<<20) != (err == nil) {
			t.Fatal("Size check")
		}
	}
	a := step{"POST", "/files/generate-upload-url", 200, `{"upload_url":"https://files.higgsfield.ai/one","public_url":"https://files.higgsfield.ai/first"}`}
	b := step{"POST", a.path, 200, `{"upload_url":"https://files.higgsfield.ai/two","public_url":"https://files.higgsfield.ai/last"}`}
	model := "pixverse/v6/image-to-video"
	rows, _ := run(t, "POST", "/v1/submit", submission(model, pngInput(), pngInput()), 202, true,
		a, step{"PUT", "/one", 200, ""}, b, step{"PUT", "/two", 200, ""}, step{"POST", "/" + model, 202, "{}"})
	if !strings.Contains(rows[len(rows)-1], `"end_image_url":"https://files.higgsfield.ai/last"`) {
		t.Fatal("Preserve second frame independently")
	}
	run(t, "POST", "/v1/submit", submission(model, pngInput()), 502, true, a, step{"PUT", "/one", 300, ""})
}
