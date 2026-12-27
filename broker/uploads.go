package main

import (
	"bytes"
	"context"
	"encoding/json"
	"io"
	"net/http"
	"net/url"
	"strings"
)

type ticket struct {
	Upload  string            `json:"upload_url"`
	Public  string            `json:"public_url"`
	Headers map[string]string `json:"upload_headers"`
}

func (b *broker) vendorRequest(ctx context.Context, method, path string, input map[string]any, id string) (*http.Response, error) {
	var body io.Reader
	if input != nil {
		data, err := json.Marshal(input)
		if err != nil {
			return nil, err
		}
		body = bytes.NewReader(data)
	}
	req, err := http.NewRequestWithContext(ctx, method, serviceBase+"/"+path, body)
	if err != nil {
		return nil, err
	}
	req.Header.Set("Authorization", b.vendor)
	req.Header.Set("Content-Type", "application/json")
	if id != "" {
		req.Header.Set("Idempotency-Key", id)
	}
	return b.client.Do(req)
}
func storageHost(host string) bool {
	for _, suffix := range []string{"higgsfield.ai", "higgsfield.net", "amazonaws.com", "r2.cloudflarestorage.com", "storage.googleapis.com", "cloudfront.net"} {
		if host == suffix || strings.HasSuffix(host, "."+suffix) {
			return true
		}
	}
	return false
}
func secureStorage(raw string) bool {
	u, err := url.Parse(raw)
	if err != nil || u.Scheme != "https" || u.User != nil || u.Port() != "" {
		return false
	}
	return storageHost(u.Hostname())
}
func (b *broker) ticket(ctx context.Context) (ticket, error) {
	var upload ticket
	res, err := b.vendorRequest(ctx, "POST", "files/generate-upload-url", map[string]any{"content_type": "image/png"}, "")
	if err != nil {
		return upload, err
	}
	defer res.Body.Close()
	if res.StatusCode != 200 {
		return upload, invalid
	}
	err = json.NewDecoder(io.LimitReader(res.Body, 64<<10)).Decode(&upload)
	if err != nil || !secureStorage(upload.Upload) || !secureStorage(upload.Public) {
		return ticket{}, invalid
	}
	return upload, nil
}
func (b *broker) upload(ctx context.Context, picture []byte) (string, error) {
	task, err := b.ticket(ctx)
	if err != nil {
		return "", err
	}
	req, err := http.NewRequestWithContext(ctx, "PUT", task.Upload, bytes.NewReader(picture))
	if err != nil {
		return "", err
	}
	req.Header.Set("Content-Type", "image/png")
	for k, v := range task.Headers {
		if strings.HasPrefix(strings.ToLower(k), "x-amz-") {
			req.Header.Set(k, v)
		}
	}
	response, err := b.client.Do(req)
	if err != nil {
		return "", err
	}
	defer response.Body.Close()
	if response.StatusCode < 200 || response.StatusCode >= 300 {
		return "", invalid
	}
	return task.Public, nil
}
func (b *broker) attach(ctx context.Context, order *submissionBody) error {
	var urls []string
	for _, data := range order.blobs {
		path, err := b.upload(ctx, data)
		if err != nil {
			return err
		}
		urls = append(urls, path)
	}
	switch order.Endpoint {
	case "wan/v2.7/reference-to-video":
		order.Input["image_urls"] = urls
	case "pixverse/v6/image-to-video":
		order.Input["image_url"] = urls[0]
		if len(urls) == 2 {
			order.Input["end_image_url"] = urls[1]
		}
	}
	return nil
}
